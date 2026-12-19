#include "HAClient.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <cmath>

void HAClient::setCallbacks(StatusCallback onStatus,
                            StatesLoadedCallback onStatesLoaded,
                            EntityChangedCallback onEntityChanged) {
    _onStatus = onStatus;
    _onStatesLoaded = onStatesLoaded;
    _onEntityChanged = onEntityChanged;
}

void HAClient::setStatus(bool connected, const char *msg) {
    _authenticated = connected;
    _statusMsg = msg ? msg : "";
    if (_onStatus) {
        _onStatus(connected, _statusMsg.c_str());
    }
}

void HAClient::clearFragments() {
    if (_fragBuf) {
        free(_fragBuf);
        _fragBuf = nullptr;
    }
    _fragLen = 0;
    _fragCap = 0;
}

bool HAClient::appendFragment(const uint8_t *data, size_t len) {
    // Hard safety cap at 3 MB in PSRAM
    if (_fragLen + len + 1 > 3 * 1024 * 1024) {
        Serial.println("[ha] Fragment buffer exceeded 3MB cap, dropping");
        clearFragments();
        return false;
    }
    if (_fragLen + len + 1 > _fragCap) {
        size_t newCap = max(_fragCap * 2, _fragLen + len + 16384);
        char *nb = (char *)(_fragBuf ? ps_realloc(_fragBuf, newCap) : ps_malloc(newCap));
        if (!nb) {
            Serial.println("[ha] PSRAM alloc failed for WS fragment");
            clearFragments();
            return false;
        }
        _fragBuf = nb;
        _fragCap = newCap;
    }
    memcpy(_fragBuf + _fragLen, data, len);
    _fragLen += len;
    _fragBuf[_fragLen] = '\0';
    return true;
}

static bool parseUrl(const String &rawUrl, bool &isSsl, String &host, uint16_t &port, String &basePath) {
    String u = rawUrl;
    u.trim();
    if (u.isEmpty()) return false;

    isSsl = false;
    if (u.startsWith("https://") || u.startsWith("wss://")) {
        isSsl = true;
        u = u.substring(u.indexOf("://") + 3);
    } else if (u.startsWith("http://") || u.startsWith("ws://")) {
        u = u.substring(u.indexOf("://") + 3);
    }

    int slash = u.indexOf('/');
    String hostPort = (slash >= 0) ? u.substring(0, slash) : u;
    basePath = (slash >= 0) ? u.substring(slash) : "";
    while (basePath.endsWith("/")) {
        basePath.remove(basePath.length() - 1);
    }

    int colon = hostPort.indexOf(':');
    if (colon >= 0) {
        host = hostPort.substring(0, colon);
        port = (uint16_t)hostPort.substring(colon + 1).toInt();
    } else {
        host = hostPort;
        port = isSsl ? 443 : 80;
    }
    return !host.isEmpty() && port > 0;
}

void HAClient::connect(const String &haUrl, const String &haToken) {
    disconnect();

    _haUrl = haUrl;
    _haToken = haToken;
    _haUrl.trim();
    _haToken.trim();

    if (_haToken.isEmpty()) {
        setStatus(false, "Waiting for HA token");
        return;
    }

    bool isSsl = false;
    String host, basePath;
    uint16_t port = 80;
    if (!parseUrl(_haUrl, isSsl, host, port, basePath)) {
        setStatus(false, "Invalid HA URL");
        return;
    }

    String wsPath = basePath + "/api/websocket";
    Serial.printf("[ha] Connecting to %s://%s:%u%s\n",
                  isSsl ? "wss" : "ws", host.c_str(), port, wsPath.c_str());

    _active = true;
    setStatus(false, "Connecting...");

    _ws.onEvent([this](WStype_t type, uint8_t *payload, size_t length) {
        this->handleWsEvent(type, payload, length);
    });
    _ws.setReconnectInterval(5000);
    _ws.enableHeartbeat(20000, 6000, 2);

    if (isSsl) {
        _ws.beginSSL(host.c_str(), port, wsPath.c_str());
    } else {
        _ws.begin(host.c_str(), port, wsPath.c_str());
    }
}

void HAClient::disconnect() {
    if (_active) {
        _ws.disconnect();
        _active = false;
    }
    clearFragments();
    _authenticated = false;
    _pendingStatesFetch = false;
}

void HAClient::loop() {
    if (_active) {
        _ws.loop();
        if (_pendingStatesFetch && _authenticated) {
            _pendingStatesFetch = false;
            if (fetchStatesHttp() && _onStatesLoaded) {
                _onStatesLoaded();
            }
        }
    }
}

bool HAClient::fetchStatesHttp() {
    String url = _haUrl;
    while (url.endsWith("/")) url.remove(url.length() - 1);
    url += "/api/states";

    Serial.printf("[ha] Streaming states from %s ...\n", url.c_str());

    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure tlsClient;

    bool isHttps = url.startsWith("https://");
    bool began = false;
    if (isHttps) {
        tlsClient.setInsecure();
        began = http.begin(tlsClient, url);
    } else {
        began = http.begin(plainClient, url);
    }
    if (!began) {
        Serial.println("[ha] HTTP begin failed");
        return false;
    }

    // HTTP/1.0 avoids Transfer-Encoding: chunked so ArduinoJson can stream cleanly
    http.useHTTP10(true);
    http.setTimeout(15000);
    http.addHeader("Authorization", "Bearer " + _haToken);
    http.addHeader("Accept", "application/json");

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        Serial.printf("[ha] GET /api/states failed: HTTP %d\n", code);
        http.end();
        return false;
    }

    WiFiClient *stream = http.getStreamPtr();
    if (!stream || !stream->find("[")) {
        Serial.println("[ha] Unexpected /api/states response format");
        http.end();
        return false;
    }

    JsonDocument filter;
    filter["entity_id"] = true;
    filter["state"] = true;
    filter["attributes"]["friendly_name"] = true;
    filter["attributes"]["unit_of_measurement"] = true;
    filter["attributes"]["device_class"] = true;
    filter["attributes"]["brightness"] = true;
    filter["attributes"]["current_temperature"] = true;
    filter["attributes"]["temperature"] = true;
    filter["attributes"]["current_position"] = true;

    _states.clear();
    SpiRamAllocator alloc;
    JsonDocument itemDoc(&alloc);

    size_t count = 0;
    do {
        itemDoc.clear();
        DeserializationError err = deserializeJson(itemDoc, *stream, DeserializationOption::Filter(filter));
        if (err) {
            if (err != DeserializationError::EmptyInput) {
                Serial.printf("[ha] Stream parse ended at #%u: %s\n", (unsigned)count, err.c_str());
            }
            break;
        }
        HAEntityState st;
        parseEntityObject(itemDoc.as<JsonObjectConst>(), st);
        if (!st.entityId.isEmpty()) {
            _states[st.entityId] = std::move(st);
            count++;
        }
        if ((count & 31) == 0) {
            yield();
        }
    } while (stream->findUntil(",", "]"));

    http.end();
    Serial.printf("[ha] Streamed %u entities via HTTP\n", (unsigned)_states.size());
    return true;
}

void HAClient::sendJson(const JsonDocument &doc) {
    String out;
    serializeJson(doc, out);
    _ws.sendTXT(out);
}

void HAClient::handleWsEvent(WStype_t type, uint8_t *payload, size_t length) {
    switch (type) {
        case WStype_DISCONNECTED:
            clearFragments();
            if (_active) {
                Serial.println("[ha] WebSocket disconnected");
                setStatus(false, "Disconnected (retrying)");
            }
            break;

        case WStype_CONNECTED:
            clearFragments();
            Serial.println("[ha] WebSocket connected, awaiting auth...");
            setStatus(false, "Authenticating...");
            break;

        case WStype_TEXT:
            handleMessage((const char *)payload, length);
            break;

        case WStype_FRAGMENT_TEXT_START:
            clearFragments();
            appendFragment(payload, length);
            break;

        case WStype_FRAGMENT:
            if (_fragBuf) {
                appendFragment(payload, length);
            }
            break;

        case WStype_FRAGMENT_FIN:
            if (_fragBuf) {
                if (appendFragment(payload, length) && _fragBuf) {
                    handleMessage(_fragBuf, _fragLen);
                }
                clearFragments();
            }
            break;

        case WStype_ERROR:
            Serial.println("[ha] WebSocket error");
            break;

        default:
            break;
    }
}

void HAClient::parseEntityObject(JsonObjectConst obj, HAEntityState &st) const {
    st.entityId = obj["entity_id"] | "";
    st.state    = obj["state"]     | "unknown";

    JsonObjectConst attrs = obj["attributes"].as<JsonObjectConst>();
    if (!attrs.isNull()) {
        st.friendlyName = attrs["friendly_name"] | "";
        st.unit         = attrs["unit_of_measurement"] | "";
        st.deviceClass  = attrs["device_class"] | "";

        if (attrs["brightness"].is<int>() || attrs["brightness"].is<float>()) {
            st.hasBrightness = true;
            st.brightness = (int)roundf(attrs["brightness"].as<float>());
        }
        if (attrs["current_temperature"].is<float>() || attrs["current_temperature"].is<int>()) {
            st.hasCurrentTemp = true;
            st.currentTemp = attrs["current_temperature"].as<float>();
        }
        if (attrs["temperature"].is<float>() || attrs["temperature"].is<int>()) {
            st.hasTargetTemp = true;
            st.targetTemp = attrs["temperature"].as<float>();
        }
        if (attrs["current_position"].is<int>() || attrs["current_position"].is<float>()) {
            st.hasCurrentPos = true;
            st.currentPos = (int)roundf(attrs["current_position"].as<float>());
        }
    }
}

void HAClient::handleMessage(const char *jsonText, size_t length) {
    // Use ArduinoJson filter so huge get_states responses only retain fields we use!
    SpiRamAllocator alloc;
    JsonDocument filter(&alloc);
    filter["type"] = true;
    filter["id"] = true;
    filter["success"] = true;

    // Filter for get_states result array
    JsonObject resItem = filter["result"].add<JsonObject>();
    resItem["entity_id"] = true;
    resItem["state"] = true;
    resItem["attributes"]["friendly_name"] = true;
    resItem["attributes"]["unit_of_measurement"] = true;
    resItem["attributes"]["device_class"] = true;
    resItem["attributes"]["brightness"] = true;
    resItem["attributes"]["current_temperature"] = true;
    resItem["attributes"]["temperature"] = true;
    resItem["attributes"]["current_position"] = true;

    // Filter for state_changed events
    filter["event"]["event_type"] = true;
    JsonObject ns = filter["event"]["data"]["new_state"].to<JsonObject>();
    ns["entity_id"] = true;
    ns["state"] = true;
    ns["attributes"]["friendly_name"] = true;
    ns["attributes"]["unit_of_measurement"] = true;
    ns["attributes"]["device_class"] = true;
    ns["attributes"]["brightness"] = true;
    ns["attributes"]["current_temperature"] = true;
    ns["attributes"]["temperature"] = true;
    ns["attributes"]["current_position"] = true;

    JsonDocument doc(&alloc);
    DeserializationError err = deserializeJson(doc, jsonText, length,
                                               DeserializationOption::Filter(filter));
    if (err) {
        Serial.printf("[ha] JSON parse failed (%u bytes): %s\n", (unsigned)length, err.c_str());
        return;
    }

    const char *mtype = doc["type"] | "";

    if (strcmp(mtype, "auth_required") == 0) {
        JsonDocument auth;
        auth["type"] = "auth";
        auth["access_token"] = _haToken;
        sendJson(auth);
        return;
    }

    if (strcmp(mtype, "auth_ok") == 0) {
        Serial.println("[ha] Authenticated OK!");
        setStatus(true, "Connected");

        // Subscribe to real-time state changes over WebSocket (small per-event frames)
        JsonDocument sub;
        sub["id"] = 2;
        sub["type"] = "subscribe_events";
        sub["event_type"] = "state_changed";
        sendJson(sub);

        // Fetch full initial entity list via streaming HTTP /api/states (handles any HA size!)
        _pendingStatesFetch = true;
        return;
    }

    if (strcmp(mtype, "auth_invalid") == 0) {
        Serial.println("[ha] Auth invalid! Check Long-Lived Access Token.");
        setStatus(false, "Invalid HA token");
        return;
    }

    if (strcmp(mtype, "result") == 0 && doc["id"].as<int>() == 1 && doc["success"].as<bool>()) {
        _states.clear();
        JsonArrayConst arr = doc["result"].as<JsonArrayConst>();
        for (JsonObjectConst obj : arr) {
            HAEntityState st;
            parseEntityObject(obj, st);
            if (!st.entityId.isEmpty()) {
                _states[st.entityId] = std::move(st);
            }
        }
        Serial.printf("[ha] Loaded %u entities\n", (unsigned)_states.size());
        if (_onStatesLoaded) {
            _onStatesLoaded();
        }
        return;
    }

    if (strcmp(mtype, "event") == 0) {
        const char *evType = doc["event"]["event_type"] | "";
        if (strcmp(evType, "state_changed") == 0) {
            JsonObjectConst newSt = doc["event"]["data"]["new_state"].as<JsonObjectConst>();
            if (!newSt.isNull()) {
                HAEntityState st;
                parseEntityObject(newSt, st);
                if (!st.entityId.isEmpty()) {
                    String eid = st.entityId;
                    _states[eid] = std::move(st);
                    if (_onEntityChanged) {
                        _onEntityChanged(eid);
                    }
                }
            }
        }
    }
}

void HAClient::formatTile(const TileConfig &tc, TileView &out) const {
    out = TileView{};
    if (tc.entityId.isEmpty()) {
        out.defined = false;
        return;
    }
    out.defined = true;

    int dot = tc.entityId.indexOf('.');
    String domain = (dot > 0) ? tc.entityId.substring(0, dot) : "home";
    String tail = (dot > 0) ? tc.entityId.substring(dot + 1) : tc.entityId;
    tail.replace("_", " ");

    String defIcon, defCol;
    ConfigStore::domainDefaults(domain, defIcon, defCol);
    String icon = tc.icon.isEmpty() ? defIcon : tc.icon;
    String colHex = ConfigStore::colorNameToHex(tc.color.isEmpty() ? defCol : tc.color);
    out.color = DashboardUI::parseHex16(colHex.c_str(), DashboardUI::COL_WARN);

    strncpy(out.icon, icon.c_str(), sizeof(out.icon) - 1);

    auto it = _states.find(tc.entityId);
    if (it == _states.end()) {
        String lbl = ConfigStore::sanitizeAscii(tc.label.isEmpty() ? tail : tc.label, 22);
        strncpy(out.label, lbl.c_str(), sizeof(out.label) - 1);
        strncpy(out.value, "N/A", sizeof(out.value) - 1);
        out.active = false;
        return;
    }

    const HAEntityState &st = it->second;
    String friendly = st.friendlyName.isEmpty() ? tail : st.friendlyName;
    String lbl = ConfigStore::sanitizeAscii(tc.label.isEmpty() ? friendly : tc.label, 22);
    strncpy(out.label, lbl.c_str(), sizeof(out.label) - 1);

    bool active = false;
    String value = st.state;
    value.toUpperCase();

    if (domain == "light") {
        active = (st.state == "on");
        if (active && st.hasBrightness) {
            int pct = (int)roundf((st.brightness / 255.0f) * 100.0f);
            value = String(pct) + "%";
        } else {
            value = active ? "ON" : "OFF";
        }
    } else if (domain == "switch" || domain == "input_boolean" || domain == "fan") {
        active = (st.state == "on");
        value = active ? "ON" : "OFF";
    } else if (domain == "climate") {
        active = (st.state != "off" && st.state != "unavailable" && st.state != "unknown");
        if (st.hasCurrentTemp) {
            char b[16];
            snprintf(b, sizeof(b), "%.1fC", st.currentTemp);
            value = b;
        } else if (st.hasTargetTemp) {
            char b[16];
            snprintf(b, sizeof(b), "%.1fC", st.targetTemp);
            value = b;
        } else {
            value = value.substring(0, 9);
        }
    } else if (domain == "weather") {
        if (st.hasTargetTemp) {
            char b[16];
            snprintf(b, sizeof(b), "%.1fC", st.targetTemp);
            value = b;
        } else {
            value = st.state.substring(0, 10);
        }
        active = false;
    } else if (domain == "sensor") {
        char *end = nullptr;
        float num = strtof(st.state.c_str(), &end);
        if (end && end != st.state.c_str() && *end == '\0') {
            char b[20];
            if (fabsf(num) < 100.0f && fabsf(num - roundf(num)) > 0.05f) {
                snprintf(b, sizeof(b), "%.1f", num);
            } else {
                snprintf(b, sizeof(b), "%d", (int)roundf(num));
            }
            value = String(b) + st.unit;
        } else {
            value = st.state.substring(0, 10);
        }
        active = false;
    } else if (domain == "binary_sensor") {
        active = (st.state == "on");
        if (active && (st.deviceClass == "door" || st.deviceClass == "window" || st.deviceClass == "opening")) {
            value = "OPEN";
        } else {
            value = active ? "YES" : "OK";
        }
    } else if (domain == "media_player") {
        active = (st.state == "playing");
        value = active ? "PLAY" : value.substring(0, 8);
    } else if (domain == "lock") {
        active = (st.state == "unlocked");
        value = active ? "OPEN" : "LOCKED";
    } else if (domain == "cover") {
        active = (st.state == "open");
        if (st.hasCurrentPos) {
            value = String(st.currentPos) + "%";
        } else {
            value = value.substring(0, 8);
        }
    } else if (domain == "scene" || domain == "script" || domain == "button" || domain == "input_button") {
        active = false;
        value = "RUN";
    }

    out.active = active;
    String cleanVal = ConfigStore::sanitizeAscii(value, 12);
    strncpy(out.value, cleanVal.c_str(), sizeof(out.value) - 1);
}

void HAClient::autoPopulatePages(std::vector<PageConfig> &outPages) const {
    outPages.clear();

    std::vector<const HAEntityState *> controls, scenes, sensors, fallback;
    for (const auto &kv : _states) {
        const HAEntityState &st = kv.second;
        if (st.state == "unavailable" || st.state == "unknown") continue;

        int dot = st.entityId.indexOf('.');
        if (dot <= 0) continue;
        String dom = st.entityId.substring(0, dot);

        if (dom == "light" || dom == "switch" || dom == "input_boolean" ||
            dom == "fan" || dom == "cover" || dom == "lock" || dom == "media_player") {
            controls.push_back(&st);
        } else if (dom == "scene" || dom == "script") {
            scenes.push_back(&st);
        } else if (dom == "climate" || dom == "weather" || dom == "binary_sensor" ||
                   (dom == "sensor" && (st.deviceClass == "temperature" || st.deviceClass == "humidity" ||
                                        st.deviceClass == "power" || st.deviceClass == "energy" ||
                                        st.deviceClass == "battery"))) {
            sensors.push_back(&st);
        } else {
            fallback.push_back(&st);
        }
    }

    auto makeTile = [](const HAEntityState *st) {
        TileConfig tc;
        tc.entityId = st->entityId;
        int dot = st->entityId.indexOf('.');
        String dom = (dot > 0) ? st->entityId.substring(0, dot) : "home";
        String tail = (dot > 0) ? st->entityId.substring(dot + 1) : st->entityId;
        tail.replace("_", " ");
        ConfigStore::domainDefaults(dom, tc.icon, tc.color);
        tc.label = ConfigStore::sanitizeAscii(st->friendlyName.isEmpty() ? tail : st->friendlyName, 18);
        return tc;
    };

    auto appendPages = [&](const char *baseTitle, const std::vector<const HAEntityState *> &list, size_t maxPages) {
        for (size_t p = 0; p < maxPages && p * 8 < list.size(); p++) {
            PageConfig pc;
            pc.title = (p == 0) ? String(baseTitle) : (String(baseTitle) + " " + String(p + 1));
            for (size_t i = p * 8; i < list.size() && i < (p + 1) * 8; i++) {
                pc.tiles.push_back(makeTile(list[i]));
            }
            outPages.push_back(std::move(pc));
        }
    };

    appendPages("Controls", controls, 2);
    appendPages("Scenes", scenes, 1);
    appendPages("Sensors", sensors, 1);

    if (outPages.empty()) {
        PageConfig pc;
        pc.title = "Home";
        for (size_t i = 0; i < fallback.size() && i < 8; i++) {
            pc.tiles.push_back(makeTile(fallback[i]));
        }
        outPages.push_back(std::move(pc));
    }
}

bool HAClient::triggerTileTap(const TileConfig &tc, String &toastMsg, uint16_t &toastCol) {
    if (tc.entityId.isEmpty()) return false;

    int dot = tc.entityId.indexOf('.');
    String domain = (dot > 0) ? tc.entityId.substring(0, dot) : "";
    String label = ConfigStore::sanitizeAscii(tc.label.isEmpty() ? tc.entityId : tc.label, 22);

    auto it = _states.find(tc.entityId);
    String rawState = (it != _states.end()) ? it->second.state : "unknown";
    String unit     = (it != _states.end()) ? it->second.unit  : "";

    String service;
    if (domain == "light" || domain == "switch" || domain == "input_boolean" ||
        domain == "fan" || domain == "cover") {
        service = "toggle";
    } else if (domain == "scene" || domain == "script") {
        service = "turn_on";
    } else if (domain == "button" || domain == "input_button") {
        service = "press";
    } else if (domain == "media_player") {
        service = "media_play_pause";
    } else if (domain == "lock") {
        service = (rawState == "unlocked") ? "lock" : "unlock";
    } else if (domain == "climate") {
        service = (rawState != "off") ? "turn_off" : "turn_on";
    } else {
        toastMsg = label + ": " + rawState + (unit.isEmpty() ? "" : (" " + unit));
        toastCol = DashboardUI::COL_CYAN;
        return false;
    }

    if (!_authenticated) {
        toastMsg = "Home Assistant not connected!";
        toastCol = DashboardUI::COL_ERR;
        return false;
    }

    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = domain;
    msg["service"] = service;
    msg["service_data"]["entity_id"] = tc.entityId;
    sendJson(msg);

    toastMsg = service + ": " + label;
    toastCol = DashboardUI::COL_WARN;
    return true;
}
