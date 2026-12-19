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

const HAEntityState *HAClient::findEntity(const String &entityId) const {
    auto it = _states.find(entityId);
    return (it != _states.end()) ? &it->second : nullptr;
}

String HAClient::resolveCardType(const TileConfig &tc) {
    if (!tc.cardType.isEmpty() && tc.cardType != "auto") {
        return tc.cardType;
    }
    int dot = tc.entityId.indexOf('.');
    String domain = (dot > 0) ? tc.entityId.substring(0, dot) : "";
    if (domain == "cover") return "cover";
    if (domain == "climate") return "climate";
    if (domain == "number" || domain == "input_number") return "slider";
    if (domain == "sensor" || domain == "binary_sensor" || domain == "weather") return "sensor";
    return "toggle";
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

void HAClient::addEntityFilter(JsonObject obj) const {
    obj["entity_id"] = true;
    obj["state"] = true;
    JsonObject a = obj["attributes"].to<JsonObject>();
    a["friendly_name"] = true;
    a["unit_of_measurement"] = true;
    a["device_class"] = true;
    // Light
    a["brightness"] = true;
    a["color_temp_kelvin"] = true;
    a["min_color_temp_kelvin"] = true;
    a["max_color_temp_kelvin"] = true;
    // Climate (airco/thermostat)
    a["current_temperature"] = true;
    a["temperature"] = true;
    a["min_temp"] = true;
    a["max_temp"] = true;
    a["target_temp_step"] = true;
    a["current_humidity"] = true;
    a["hvac_modes"] = true;
    a["fan_mode"] = true;
    a["fan_modes"] = true;
    a["swing_mode"] = true;
    a["swing_modes"] = true;
    // Cover (MotionBlinds)
    a["current_position"] = true;
    a["current_tilt_position"] = true;
    // Fan / Media / Number
    a["percentage"] = true;
    a["volume_level"] = true;
    a["min"] = true;
    a["max"] = true;
    a["step"] = true;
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
    addEntityFilter(filter.to<JsonObject>());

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
            if (_fragBuf) appendFragment(payload, length);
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

static void parseStringList(JsonArrayConst arr, std::vector<String> &out, size_t maxItems = 8) {
    out.clear();
    if (arr.isNull()) return;
    for (JsonVariantConst v : arr) {
        if (out.size() >= maxItems) break;
        const char *s = v.as<const char *>();
        if (s && *s) out.push_back(String(s));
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

        // Light
        if (attrs["brightness"].is<int>() || attrs["brightness"].is<float>()) {
            st.hasBrightness = true;
            st.brightness = (int)roundf(attrs["brightness"].as<float>());
        }
        if (attrs["color_temp_kelvin"].is<int>() || attrs["color_temp_kelvin"].is<float>()) {
            st.hasColorTemp = true;
            st.colorTempKelvin = (int)roundf(attrs["color_temp_kelvin"].as<float>());
        }
        if (attrs["min_color_temp_kelvin"].is<int>()) {
            st.minColorTempKelvin = attrs["min_color_temp_kelvin"].as<int>();
        }
        if (attrs["max_color_temp_kelvin"].is<int>()) {
            st.maxColorTempKelvin = attrs["max_color_temp_kelvin"].as<int>();
        }

        // Climate (Airco / Thermostat)
        if (attrs["current_temperature"].is<float>() || attrs["current_temperature"].is<int>()) {
            st.hasCurrentTemp = true;
            st.currentTemp = attrs["current_temperature"].as<float>();
        }
        if (attrs["temperature"].is<float>() || attrs["temperature"].is<int>()) {
            st.hasTargetTemp = true;
            st.targetTemp = attrs["temperature"].as<float>();
        }
        if (attrs["min_temp"].is<float>() || attrs["min_temp"].is<int>()) {
            st.minTemp = attrs["min_temp"].as<float>();
        }
        if (attrs["max_temp"].is<float>() || attrs["max_temp"].is<int>()) {
            st.maxTemp = attrs["max_temp"].as<float>();
        }
        if (attrs["target_temp_step"].is<float>() || attrs["target_temp_step"].is<int>()) {
            float ts = attrs["target_temp_step"].as<float>();
            if (ts >= 0.1f && ts <= 5.0f) st.tempStep = ts;
        }
        if (attrs["current_humidity"].is<float>() || attrs["current_humidity"].is<int>()) {
            st.hasHumidity = true;
            st.currentHumidity = attrs["current_humidity"].as<float>();
        }
        st.fanMode   = attrs["fan_mode"]   | "";
        st.swingMode = attrs["swing_mode"] | "";
        parseStringList(attrs["hvac_modes"].as<JsonArrayConst>(), st.hvacModes, 7);
        parseStringList(attrs["fan_modes"].as<JsonArrayConst>(), st.fanModes, 8);
        parseStringList(attrs["swing_modes"].as<JsonArrayConst>(), st.swingModes, 8);

        // Cover (MotionBlinds)
        if (attrs["current_position"].is<int>() || attrs["current_position"].is<float>()) {
            st.hasCurrentPos = true;
            st.currentPos = (int)roundf(attrs["current_position"].as<float>());
        }
        if (attrs["current_tilt_position"].is<int>() || attrs["current_tilt_position"].is<float>()) {
            st.hasTiltPos = true;
            st.currentTiltPos = (int)roundf(attrs["current_tilt_position"].as<float>());
        }

        // Fan / Media / Number
        if (attrs["percentage"].is<int>() || attrs["percentage"].is<float>()) {
            st.hasPercentage = true;
            st.percentage = (int)roundf(attrs["percentage"].as<float>());
        }
        if (attrs["volume_level"].is<float>() || attrs["volume_level"].is<int>()) {
            st.hasVolume = true;
            st.volumeLevel = attrs["volume_level"].as<float>();
        }
        if ((attrs["min"].is<float>() || attrs["min"].is<int>()) &&
            (attrs["max"].is<float>() || attrs["max"].is<int>())) {
            st.hasMinMax = true;
            st.minVal = attrs["min"].as<float>();
            st.maxVal = attrs["max"].as<float>();
            if (attrs["step"].is<float>() || attrs["step"].is<int>()) {
                float sv = attrs["step"].as<float>();
                if (sv > 0.0f) st.stepVal = sv;
            }
        }
    }
}

void HAClient::handleMessage(const char *jsonText, size_t length) {
    SpiRamAllocator alloc;
    JsonDocument filter(&alloc);
    filter["type"] = true;
    filter["id"] = true;
    filter["success"] = true;
    filter["event"]["event_type"] = true;
    addEntityFilter(filter["event"]["data"]["new_state"].to<JsonObject>());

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

        JsonDocument sub;
        sub["id"] = 2;
        sub["type"] = "subscribe_events";
        sub["event_type"] = "state_changed";
        sendJson(sub);

        _pendingStatesFetch = true;
        return;
    }

    if (strcmp(mtype, "auth_invalid") == 0) {
        Serial.println("[ha] Auth invalid! Check Long-Lived Access Token.");
        setStatus(false, "Invalid HA token");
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

    String effCard = resolveCardType(tc);
    out.hasPopup = (effCard == "cover" || effCard == "climate" || effCard == "slider" ||
                    domain == "cover" || domain == "climate" || domain == "light" ||
                    domain == "fan" || domain == "media_player" ||
                    domain == "number" || domain == "input_number");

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
            int pct = constrain((int)roundf((st.brightness / 255.0f) * 100.0f), 0, 100);
            value = String(pct) + "%";
            out.hasLevel = true;
            out.levelPct = (uint8_t)pct;
        } else {
            value = active ? "ON" : "OFF";
            if (effCard == "slider" || st.hasBrightness) {
                out.hasLevel = true;
                out.levelPct = active ? 100 : 0;
            }
        }
    } else if (domain == "switch" || domain == "input_boolean") {
        active = (st.state == "on");
        value = active ? "ON" : "OFF";
    } else if (domain == "fan") {
        active = (st.state == "on");
        if (st.hasPercentage) {
            int pct = constrain(st.percentage, 0, 100);
            value = active ? (String(pct) + "%") : "OFF";
            out.hasLevel = true;
            out.levelPct = active ? (uint8_t)pct : 0;
        } else {
            value = active ? "ON" : "OFF";
        }
    } else if (domain == "climate") {
        active = (st.state != "off" && st.state != "unavailable" && st.state != "unknown");
        // Mode-aware accent colors when active
        if (st.state == "cool")            out.color = DashboardUI::COL_CYAN;
        else if (st.state == "heat")       out.color = DashboardUI::COL_WARN;
        else if (st.state == "heat_cool" || st.state == "auto") out.color = DashboardUI::COL_OK;
        else if (st.state == "dry")        out.color = DashboardUI::COL_PURPLE;
        else if (st.state == "fan_only")   out.color = 0x3B5F;

        if (st.hasCurrentTemp && st.hasTargetTemp && active) {
            char b[20];
            snprintf(b, sizeof(b), "%.0f>%.0fC", st.currentTemp, st.targetTemp);
            value = b;
        } else if (st.hasCurrentTemp) {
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

        if (st.hasTargetTemp && st.maxTemp > st.minTemp) {
            float frac = (st.targetTemp - st.minTemp) / (st.maxTemp - st.minTemp);
            out.hasLevel = true;
            out.levelPct = (uint8_t)constrain((int)roundf(frac * 100.0f), 0, 100);
        }
        String sub = st.state;
        sub.toUpperCase();
        strncpy(out.subBadge, sub.c_str(), sizeof(out.subBadge) - 1);
    } else if (domain == "cover") {
        active = (st.state == "open" || st.state == "opening");
        if (st.hasCurrentPos) {
            int pos = constrain(st.currentPos, 0, 100);
            active = (pos > 0);
            value = String(pos) + "%";
            out.hasLevel = true;
            out.levelPct = (uint8_t)pos;
            if (pos == 0) strncpy(out.subBadge, "CLOSED", sizeof(out.subBadge) - 1);
            else if (pos == 100) strncpy(out.subBadge, "OPEN", sizeof(out.subBadge) - 1);
            else strncpy(out.subBadge, "BLIND", sizeof(out.subBadge) - 1);
        } else {
            value = value.substring(0, 8);
            out.hasLevel = true;
            out.levelPct = active ? 100 : 0;
        }
    } else if (domain == "number" || domain == "input_number") {
        char *end = nullptr;
        float num = strtof(st.state.c_str(), &end);
        if (end && end != st.state.c_str()) {
            char b[20];
            if (fabsf(num - roundf(num)) > 0.05f) snprintf(b, sizeof(b), "%.1f", num);
            else snprintf(b, sizeof(b), "%d", (int)roundf(num));
            value = String(b) + st.unit;
            if (st.hasMinMax && st.maxVal > st.minVal) {
                float frac = (num - st.minVal) / (st.maxVal - st.minVal);
                out.hasLevel = true;
                out.levelPct = (uint8_t)constrain((int)roundf(frac * 100.0f), 0, 100);
            }
            active = (num > st.minVal);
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
        if (st.hasVolume) {
            out.hasLevel = true;
            out.levelPct = (uint8_t)constrain((int)roundf(st.volumeLevel * 100.0f), 0, 100);
        }
    } else if (domain == "lock") {
        active = (st.state == "unlocked");
        value = active ? "OPEN" : "LOCKED";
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

    std::vector<const HAEntityState *> controls, climateCovers, scenes, sensors, fallback;
    for (const auto &kv : _states) {
        const HAEntityState &st = kv.second;
        if (st.state == "unavailable" || st.state == "unknown") continue;

        int dot = st.entityId.indexOf('.');
        if (dot <= 0) continue;
        String dom = st.entityId.substring(0, dot);

        if (dom == "cover" || dom == "climate") {
            climateCovers.push_back(&st);
        } else if (dom == "light" || dom == "switch" || dom == "input_boolean" ||
                   dom == "fan" || dom == "lock" || dom == "media_player") {
            controls.push_back(&st);
        } else if (dom == "scene" || dom == "script") {
            scenes.push_back(&st);
        } else if (dom == "weather" || dom == "binary_sensor" ||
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
        tc.cardType = "auto";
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
    appendPages("Blinds & AC", climateCovers, 2);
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

bool HAClient::callServiceSimple(const String &domain, const String &service, const String &entityId) {
    if (!_authenticated || entityId.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = domain;
    msg["service"] = service;
    msg["service_data"]["entity_id"] = entityId;
    sendJson(msg);
    return true;
}

bool HAClient::setCoverPosition(const String &entityId, int positionPct) {
    if (!_authenticated || entityId.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "cover";
    msg["service"] = "set_cover_position";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["position"] = constrain(positionPct, 0, 100);
    sendJson(msg);
    return true;
}

bool HAClient::setCoverTiltPosition(const String &entityId, int tiltPct) {
    if (!_authenticated || entityId.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "cover";
    msg["service"] = "set_cover_tilt_position";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["tilt_position"] = constrain(tiltPct, 0, 100);
    sendJson(msg);
    return true;
}

bool HAClient::setClimateTemperature(const String &entityId, float tempC) {
    if (!_authenticated || entityId.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "climate";
    msg["service"] = "set_temperature";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["temperature"] = roundf(tempC * 10.0f) / 10.0f;
    sendJson(msg);
    return true;
}

bool HAClient::setClimateHvacMode(const String &entityId, const String &mode) {
    if (!_authenticated || entityId.isEmpty() || mode.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "climate";
    msg["service"] = "set_hvac_mode";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["hvac_mode"] = mode;
    sendJson(msg);
    return true;
}

bool HAClient::setClimateFanMode(const String &entityId, const String &mode) {
    if (!_authenticated || entityId.isEmpty() || mode.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "climate";
    msg["service"] = "set_fan_mode";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["fan_mode"] = mode;
    sendJson(msg);
    return true;
}

bool HAClient::setClimateSwingMode(const String &entityId, const String &mode) {
    if (!_authenticated || entityId.isEmpty() || mode.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "climate";
    msg["service"] = "set_swing_mode";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["swing_mode"] = mode;
    sendJson(msg);
    return true;
}

bool HAClient::setLightBrightnessPct(const String &entityId, int pct) {
    if (!_authenticated || entityId.isEmpty()) return false;
    pct = constrain(pct, 0, 100);
    if (pct == 0) {
        return callServiceSimple("light", "turn_off", entityId);
    }
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "light";
    msg["service"] = "turn_on";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["brightness_pct"] = pct;
    sendJson(msg);
    return true;
}

bool HAClient::setLightColorTempKelvin(const String &entityId, int kelvin) {
    if (!_authenticated || entityId.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "light";
    msg["service"] = "turn_on";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["color_temp_kelvin"] = constrain(kelvin, 1500, 9000);
    sendJson(msg);
    return true;
}

bool HAClient::setFanPercentage(const String &entityId, int pct) {
    if (!_authenticated || entityId.isEmpty()) return false;
    pct = constrain(pct, 0, 100);
    if (pct == 0) {
        return callServiceSimple("fan", "turn_off", entityId);
    }
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "fan";
    msg["service"] = "set_percentage";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["percentage"] = pct;
    sendJson(msg);
    return true;
}

bool HAClient::setMediaVolume(const String &entityId, float volume01) {
    if (!_authenticated || entityId.isEmpty()) return false;
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = "media_player";
    msg["service"] = "volume_set";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["volume_level"] = constrain(volume01, 0.0f, 1.0f);
    sendJson(msg);
    return true;
}

bool HAClient::setNumberValue(const String &entityId, float val) {
    if (!_authenticated || entityId.isEmpty()) return false;
    int dot = entityId.indexOf('.');
    String domain = (dot > 0) ? entityId.substring(0, dot) : "number";
    JsonDocument msg;
    msg["id"] = ++_msgId;
    msg["type"] = "call_service";
    msg["domain"] = domain;
    msg["service"] = "set_value";
    msg["service_data"]["entity_id"] = entityId;
    msg["service_data"]["value"] = val;
    sendJson(msg);
    return true;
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

    callServiceSimple(domain, service, tc.entityId);
    toastMsg = service + ": " + label;
    toastCol = DashboardUI::COL_WARN;
    return true;
}
