#include "HAClient.h"
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <cmath>

namespace {
// 4 KB buffered Stream adapter over WiFiClient — speeds up ArduinoJson streaming by 5x-10x!
class BufferedHttpStream : public Stream {
public:
    explicit BufferedHttpStream(WiFiClient *src) : _src(src) {}
    ~BufferedHttpStream() override {
        if (_buf) free(_buf);
    }

    bool init(size_t cap = 4096) {
        _buf = (uint8_t *)malloc(cap);
        if (!_buf) _buf = (uint8_t *)ps_malloc(cap);
        _cap = _buf ? cap : 0;
        return _buf != nullptr;
    }

    int available() override {
        if (_pos < _len) return (int)(_len - _pos);
        return _src ? _src->available() : 0;
    }

    int read() override {
        if (_pos >= _len && !refill()) return -1;
        return _buf[_pos++];
    }

    int peek() override {
        if (_pos >= _len && !refill()) return -1;
        return _buf[_pos];
    }

    size_t readBytes(char *dst, size_t length) override {
        size_t total = 0;
        while (total < length) {
            if (_pos >= _len && !refill()) break;
            size_t take = min(length - total, _len - _pos);
            memcpy(dst + total, _buf + _pos, take);
            _pos += take;
            total += take;
        }
        return total;
    }

    size_t write(uint8_t) override { return 0; }

private:
    WiFiClient *_src = nullptr;
    uint8_t *_buf = nullptr;
    size_t _cap = 0;
    size_t _pos = 0;
    size_t _len = 0;

    bool refill() {
        if (!_src || !_buf || _cap == 0) return false;
        _pos = 0;
        _len = 0;
        unsigned long t0 = millis();
        while (millis() - t0 < 4000) {
            int avail = _src->available();
            if (avail > 0) {
                size_t toRead = min((size_t)avail, _cap);
                int got = _src->read(_buf, toRead);
                if (got > 0) {
                    _len = (size_t)got;
                    return true;
                }
            } else if (!_src->connected()) {
                return false;
            } else {
                delay(1);
            }
        }
        return false;
    }
};

static void parseStringList(JsonArrayConst arr, PsStrVector &out, size_t maxItems = 8) {
    out.clear();
    if (arr.isNull()) return;
    for (JsonVariantConst v : arr) {
        if (out.size() >= maxItems) break;
        const char *s = v.as<const char *>();
        if (s && *s) out.emplace_back(s);
    }
}
} // namespace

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

void HAClient::setWatchedEntities(const std::vector<PageConfig> &pages, const String &otaTriggerEntity) {
    std::set<String> next;
    for (const auto &p : pages) {
        for (const auto &t : p.tiles) {
            if (!t.entityId.isEmpty()) next.insert(t.entityId);
        }
    }
    _otaTriggerEntity = otaTriggerEntity;
    _otaTriggerEntity.trim();
    if (!_otaTriggerEntity.isEmpty()) {
        next.insert(_otaTriggerEntity);
    }

    bool changed = (next != _watchedEntities);
    _watchedEntities = std::move(next);
    if (changed && _authenticated) {
        subscribeWatchedEntities();
    }
}

bool HAClient::isUsefulSensorClass(const char *dc) {
    if (!dc || !*dc) return false;
    static const char *KEEP_CLASSES[] = {
        "temperature", "humidity", "power", "energy", "battery", "illuminance",
        "pm25", "pm10", "co2", "pressure", "current", "voltage", "apparent_power",
        "door", "window", "motion", "occupancy", "presence", "smoke", "moisture",
        "gas", "opening", "safety", "problem", "plug", "running", "heat", "cold",
        "garage_door", "lock", "light", "sound", "vibration"
    };
    for (const char *k : KEEP_CLASSES) {
        if (strcmp(dc, k) == 0) return true;
    }
    return false;
}

bool HAClient::shouldKeepEntity(const char *entityId, const char *deviceClass) const {
    if (!entityId || !*entityId) return false;
    // Always keep any entity pinned on a dashboard tile or configured as OTA button
    if (_watchedEntities.find(String(entityId)) != _watchedEntities.end()) {
        return true;
    }

    const char *dot = strchr(entityId, '.');
    if (!dot || dot == entityId) return false;
    size_t dlen = (size_t)(dot - entityId);

    // Primary interactive smart-home domains: always keep!
    static const char *PRIMARY_DOMAINS[] = {
        "light", "switch", "input_boolean", "cover", "climate", "fan",
        "media_player", "lock", "scene", "number", "input_number",
        "weather", "humidifier", "vacuum", "alarm_control_panel",
        "button", "input_button", "water_heater"
    };
    for (const char *d : PRIMARY_DOMAINS) {
        if (strlen(d) == dlen && strncmp(entityId, d, dlen) == 0) {
            return true;
        }
    }

    // For sensor / binary_sensor (which often have 800+ noisy diagnostic entities),
    // keep only meaningful smart-home device_class entities!
    if ((dlen == 6 && strncmp(entityId, "sensor", 6) == 0) ||
        (dlen == 13 && strncmp(entityId, "binary_sensor", 13) == 0)) {
        return isUsefulSensorClass(deviceClass);
    }

    return false;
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

String HAClient::resolveHaHttpUrl(const String &urlOrPath) const {
    if (urlOrPath.startsWith("http://") || urlOrPath.startsWith("https://")) {
        return urlOrPath;
    }
    String base = _haUrl;
    base.trim();
    if (base.startsWith("ws://")) base = "http://" + base.substring(5);
    else if (base.startsWith("wss://")) base = "https://" + base.substring(6);
    else if (!base.startsWith("http://") && !base.startsWith("https://")) {
        base = "http://" + base;
    }
    while (base.endsWith("/")) base.remove(base.length() - 1);
    if (urlOrPath.startsWith("/")) return base + urlOrPath;
    return base + "/" + urlOrPath;
}

void HAClient::connect(const String &haUrl, const String &haToken) {
    disconnect();

    _haUrl = haUrl;
    _haToken = haToken;
    _haUrl.trim();
    _haToken.trim();
    _forceNextStatesFetch = true;
    _assistInfo = AssistPipelineInfo{};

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
    _ws.enableHeartbeat(30000, 10000, 3);

    if (isSsl) {
        _ws.beginSSL(host.c_str(), port, wsPath.c_str());
    } else {
        _ws.begin(host.c_str(), port, wsPath.c_str());
    }
}

void HAClient::disconnect() {
    cancelAssistPipeline();
    if (_active) {
        _ws.disconnect();
        _active = false;
    }
    clearFragments();
    _authenticated = false;
    _syncing = false;
    _pendingStatesFetch = false;
    _entitiesSubId = 0;
    _otaEventSubId = 0;
    _pipelineListReqId = 0;
}

void HAClient::forceRefreshStates() {
    _forceNextStatesFetch = true;
    if (_authenticated) {
        _pendingStatesFetch = true;
    }
}

void HAClient::subscribeWatchedEntities() {
    if (!_authenticated) return;

    // Unsubscribe previous subscribe_entities subscription if active
    if (_entitiesSubId != 0) {
        JsonDocument unsub;
        unsub["id"] = ++_msgId;
        unsub["type"] = "unsubscribe_events";
        unsub["subscription"] = _entitiesSubId;
        sendJson(unsub);
        _entitiesSubId = 0;
    }

    if (_watchedEntities.empty()) {
        return; // Wait until initial sync populates tiles, then subscribeWatchedEntities() is called!
    }

    _entitiesSubId = ++_msgId;
    SpiRamAllocator alloc;
    JsonDocument sub(&alloc);
    sub["id"] = _entitiesSubId;
    sub["type"] = "subscribe_entities";
    JsonArray arr = sub["entity_ids"].to<JsonArray>();
    for (const auto &eid : _watchedEntities) {
        arr.add(eid);
    }
    Serial.printf("[ha] Subscribing to %u watched dashboard entities (id=%u)\n",
                  (unsigned)_watchedEntities.size(), (unsigned)_entitiesSubId);
    sendJson(sub);
}

void HAClient::queryAssistPipelines() {
    if (!_authenticated) return;
    _pipelineListReqId = ++_msgId;
    JsonDocument req;
    req["id"] = _pipelineListReqId;
    req["type"] = "assist_pipeline/pipeline/list";
    sendJson(req);
}

void HAClient::loop() {
    if (_active) {
        _ws.loop();
        if (_pendingStatesFetch && _authenticated) {
            _pendingStatesFetch = false;
            bool recentlySynced = (!_states.empty() && !_forceNextStatesFetch &&
                                   (millis() - _lastStatesSyncMs < 120000UL));
            if (!recentlySynced) {
                _syncing = true;
                if (_onSyncProgress) _onSyncProgress(true, 0, 0);
                bool ok = fetchStatesHttp();
                _syncing = false;
                if (_onSyncProgress) _onSyncProgress(false, 0, _states.size());
                if (ok) {
                    _forceNextStatesFetch = false;
                    _lastStatesSyncMs = millis();
                    if (_onStatesLoaded) {
                        _onStatesLoaded();
                    }
                }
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
    String url = resolveHaHttpUrl("/api/states");
    Serial.printf("[ha] Streaming states (4KB buffered) from %s ...\n", url.c_str());
    unsigned long t0 = millis();

    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure tlsClient;

    bool isHttps = url.startsWith("https://");
    bool began = isHttps ? (tlsClient.setInsecure(), http.begin(tlsClient, url))
                         : http.begin(plainClient, url);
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

    WiFiClient *rawStream = http.getStreamPtr();
    BufferedHttpStream bstream(rawStream);
    Stream *stream = bstream.init(4096) ? static_cast<Stream *>(&bstream) : static_cast<Stream *>(rawStream);

    if (!stream || !stream->find("[")) {
        Serial.println("[ha] Unexpected /api/states response format");
        http.end();
        return false;
    }

    SpiRamAllocator alloc;
    JsonDocument filter(&alloc);
    addEntityFilter(filter.to<JsonObject>());

    _states.clear();
    JsonDocument itemDoc(&alloc);

    size_t totalParsed = 0;
    size_t keptCount = 0;
    unsigned long lastProgMs = millis();

    do {
        itemDoc.clear();
        DeserializationError err = deserializeJson(itemDoc, *stream, DeserializationOption::Filter(filter));
        if (err) {
            if (err != DeserializationError::EmptyInput) {
                Serial.printf("[ha] Stream parse ended at #%u: %s\n", (unsigned)totalParsed, err.c_str());
            }
            break;
        }
        totalParsed++;
        const char *eid = itemDoc["entity_id"] | "";
        const char *dc  = itemDoc["attributes"]["device_class"] | "";
        if (shouldKeepEntity(eid, dc)) {
            HAEntityState st;
            parseEntityObject(itemDoc.as<JsonObjectConst>(), st);
            if (!st.entityId.isEmpty()) {
                if (!_otaTriggerEntity.isEmpty() && st.entityId == _otaTriggerEntity) {
                    _lastOtaTriggerState = st.state.c_str();
                }
                PsStr key = st.entityId;
                _states[std::move(key)] = std::move(st);
                keptCount++;
            }
        }
        if ((totalParsed % 24) == 0) {
            _ws.loop();
            delay(1);
            if (_onSyncProgress && (millis() - lastProgMs >= 160)) {
                lastProgMs = millis();
                _onSyncProgress(true, totalParsed, keptCount);
            }
        }
    } while (stream->findUntil(",", "]"));

    http.end();
    _ws.loop();
    Serial.printf("[ha] Synced %u clean entities (filtered from %u) in %lu ms | Heap: %u, PSRAM: %u\n",
                  (unsigned)keptCount, (unsigned)totalParsed, millis() - t0,
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getFreePsram());
    return keptCount > 0 || totalParsed > 0;
}

bool HAClient::publishFirmwareSensor(const String &installedVer, const String &latestVer,
                                     bool updateAvail, const String &ipUrl,
                                     const String &otaUrl, const String &triggerEntity) {
    if (_haToken.isEmpty() || _haUrl.isEmpty()) return false;
    String url = resolveHaHttpUrl("/api/states/sensor.ha_display_firmware");

    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure tlsClient;
    bool isHttps = url.startsWith("https://");
    bool began = isHttps ? (tlsClient.setInsecure(), http.begin(tlsClient, url))
                         : http.begin(plainClient, url);
    if (!began) return false;

    http.setTimeout(5000);
    http.addHeader("Authorization", "Bearer " + _haToken);
    http.addHeader("Content-Type", "application/json");

    JsonDocument doc;
    doc["state"] = installedVer;
    JsonObject a = doc["attributes"].to<JsonObject>();
    a["friendly_name"] = "ESP32 HA Display Firmware";
    a["icon"] = updateAvail ? "mdi:package-up" : "mdi:chip";
    a["installed_version"] = installedVer;
    a["latest_version"] = latestVer.isEmpty() ? installedVer : latestVer;
    a["update_available"] = updateAvail;
    a["web_url"] = ipUrl;
    a["ota_url"] = otaUrl;
    a["ota_trigger_entity"] = triggerEntity;
    a["ota_event"] = "esp32_ha_display_ota";

    String body;
    serializeJson(doc, body);
    int code = http.POST(body);
    http.end();
    Serial.printf("[ha] Published sensor.ha_display_firmware (v%s) -> HTTP %d\n",
                  installedVer.c_str(), code);
    return (code >= 200 && code < 300);
}

bool HAClient::fireAlarmEvent(const char *action, const char *timeStr) {
    if (_haToken.isEmpty() || _haUrl.isEmpty()) return false;
    String url = resolveHaHttpUrl("/api/events/esp32_ha_display_alarm");
    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure tlsClient;
    bool isHttps = url.startsWith("https://");
    bool began = isHttps ? (tlsClient.setInsecure(), http.begin(tlsClient, url))
                         : http.begin(plainClient, url);
    if (!began) return false;
    http.setTimeout(3500);
    http.addHeader("Authorization", "Bearer " + _haToken);
    http.addHeader("Content-Type", "application/json");
    JsonDocument doc;
    doc["action"] = action ? action : "ringing";
    doc["time"] = timeStr ? timeStr : "";
    String body;
    serializeJson(doc, body);
    int code = http.POST(body);
    http.end();
    return (code >= 200 && code < 300);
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
            _entitiesSubId = 0;
            _otaEventSubId = 0;
            if (_assistActive) {
                _assistActive = false;
                _assistHandlerId = -1;
                if (_onAssist) _onAssist(AssistEventType::ERROR, "Home Assistant disconnected", "ws_disconnect");
            }
            if (_active) {
                uint16_t closeCode = (payload && length >= 2) ? (uint16_t)((payload[0] << 8) | payload[1]) : 0;
                Serial.printf("[ha] WebSocket disconnected (code=%u)\n", (unsigned)closeCode);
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

void HAClient::applyCompressedAttrs(JsonObjectConst attrs, HAEntityState &st) const {
    if (attrs.isNull()) return;

    if (attrs["friendly_name"].is<const char *>())       st.friendlyName = attrs["friendly_name"].as<const char *>();
    if (attrs["unit_of_measurement"].is<const char *>()) st.unit         = attrs["unit_of_measurement"].as<const char *>();
    if (attrs["device_class"].is<const char *>())        st.deviceClass  = attrs["device_class"].as<const char *>();

    // Light
    if (attrs["brightness"].is<int>() || attrs["brightness"].is<float>()) {
        st.hasBrightness = true;
        st.brightness = (int)roundf(attrs["brightness"].as<float>());
    }
    if (attrs["color_temp_kelvin"].is<int>() || attrs["color_temp_kelvin"].is<float>()) {
        st.hasColorTemp = true;
        st.colorTempKelvin = (int)roundf(attrs["color_temp_kelvin"].as<float>());
    }
    if (attrs["min_color_temp_kelvin"].is<int>()) st.minColorTempKelvin = attrs["min_color_temp_kelvin"].as<int>();
    if (attrs["max_color_temp_kelvin"].is<int>()) st.maxColorTempKelvin = attrs["max_color_temp_kelvin"].as<int>();

    // Climate (Airco / Thermostat)
    if (attrs["current_temperature"].is<float>() || attrs["current_temperature"].is<int>()) {
        st.hasCurrentTemp = true;
        st.currentTemp = attrs["current_temperature"].as<float>();
    }
    if (attrs["temperature"].is<float>() || attrs["temperature"].is<int>()) {
        st.hasTargetTemp = true;
        st.targetTemp = attrs["temperature"].as<float>();
    }
    if (attrs["min_temp"].is<float>() || attrs["min_temp"].is<int>()) st.minTemp = attrs["min_temp"].as<float>();
    if (attrs["max_temp"].is<float>() || attrs["max_temp"].is<int>()) st.maxTemp = attrs["max_temp"].as<float>();
    if (attrs["target_temp_step"].is<float>() || attrs["target_temp_step"].is<int>()) {
        float ts = attrs["target_temp_step"].as<float>();
        if (ts >= 0.1f && ts <= 5.0f) st.tempStep = ts;
    }
    if (attrs["current_humidity"].is<float>() || attrs["current_humidity"].is<int>()) {
        st.hasHumidity = true;
        st.currentHumidity = attrs["current_humidity"].as<float>();
    }
    if (attrs["fan_mode"].is<const char *>())   st.fanMode   = attrs["fan_mode"].as<const char *>();
    if (attrs["swing_mode"].is<const char *>()) st.swingMode = attrs["swing_mode"].as<const char *>();
    if (attrs["hvac_modes"].is<JsonArrayConst>())  parseStringList(attrs["hvac_modes"].as<JsonArrayConst>(), st.hvacModes, 7);
    if (attrs["fan_modes"].is<JsonArrayConst>())   parseStringList(attrs["fan_modes"].as<JsonArrayConst>(), st.fanModes, 8);
    if (attrs["swing_modes"].is<JsonArrayConst>()) parseStringList(attrs["swing_modes"].as<JsonArrayConst>(), st.swingModes, 8);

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

void HAClient::parseEntityObject(JsonObjectConst obj, HAEntityState &st) const {
    st.entityId = obj["entity_id"] | "";
    st.state    = obj["state"]     | "unknown";
    applyCompressedAttrs(obj["attributes"].as<JsonObjectConst>(), st);
}

void HAClient::handlePipelineListMessage(const char *jsonText, size_t length) {
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    if (deserializeJson(doc, jsonText, length)) return;
    if (!(doc["success"] | false)) {
        _assistInfo.queried = true;
        _assistInfo.hasStt = false;
        _assistInfo.summary = "HA Assist not available";
        Serial.println("[assist] assist_pipeline/pipeline/list failed");
        return;
    }

    String prefId = doc["result"]["preferred_pipeline"] | "";
    JsonArrayConst pipes = doc["result"]["pipelines"].as<JsonArrayConst>();

    _assistInfo = AssistPipelineInfo{};
    _assistInfo.queried = true;

    String fallbackId, fallbackName, fallbackStt, fallbackTts;
    bool foundPrefWithStt = false;

    for (JsonObjectConst p : pipes) {
        String pid   = p["id"] | "";
        String pname = p["name"] | "Assist";
        String sttE  = p["stt_engine"].isNull() ? "" : String(p["stt_engine"] | "");
        String ttsE  = p["tts_engine"].isNull() ? "" : String(p["tts_engine"] | "");

        Serial.printf("[assist] Pipeline '%s' (id=%s): stt='%s' tts='%s'%s\n",
                      pname.c_str(), pid.c_str(),
                      sttE.isEmpty() ? "NONE" : sttE.c_str(),
                      ttsE.isEmpty() ? "NONE" : ttsE.c_str(),
                      (pid == prefId) ? " [PREFERRED]" : "");

        if (pid == prefId && !sttE.isEmpty()) {
            _assistInfo.pipelineId   = pid;
            _assistInfo.pipelineName = pname;
            _assistInfo.sttEngine    = sttE;
            _assistInfo.ttsEngine    = ttsE;
            _assistInfo.hasStt       = true;
            _assistInfo.hasTts       = !ttsE.isEmpty();
            foundPrefWithStt         = true;
            break;
        }
        if (!sttE.isEmpty() && fallbackId.isEmpty()) {
            fallbackId   = pid;
            fallbackName = pname;
            fallbackStt  = sttE;
            fallbackTts  = ttsE;
        }
    }

    if (!foundPrefWithStt && !fallbackId.isEmpty()) {
        _assistInfo.pipelineId   = fallbackId;
        _assistInfo.pipelineName = fallbackName;
        _assistInfo.sttEngine    = fallbackStt;
        _assistInfo.ttsEngine    = fallbackTts;
        _assistInfo.hasStt       = true;
        _assistInfo.hasTts       = !fallbackTts.isEmpty();
    }

    if (_assistInfo.hasStt) {
        _assistInfo.summary = _assistInfo.pipelineName + " (STT: " + _assistInfo.sttEngine +
                              (_assistInfo.hasTts ? (", TTS: " + _assistInfo.ttsEngine) : ", no TTS") + ")";
    } else {
        _assistInfo.summary = "No STT engine in HA! Enable Whisper/STT in HA -> Settings -> Voice Assistants";
    }
    Serial.printf("[assist] Selected: %s\n", _assistInfo.summary.c_str());
}

void HAClient::handleSubscribedEntitiesEvent(const char *jsonText, size_t length) {
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    if (deserializeJson(doc, jsonText, length)) return;
    if (strcmp(doc["type"] | "", "event") != 0) return;

    JsonObjectConst ev = doc["event"].as<JsonObjectConst>();
    if (ev.isNull()) return;

    // Initial snapshot ("a" = added)
    JsonObjectConst added = ev["a"].as<JsonObjectConst>();
    if (!added.isNull()) {
        for (JsonPairConst kv : added) {
            String eid = kv.key().c_str();
            JsonObjectConst val = kv.value().as<JsonObjectConst>();
            if (val.isNull()) continue;

            HAEntityState &st = _states[PsStr(eid)];
            st.entityId = eid;
            if (val["s"].is<const char *>()) st.state = val["s"].as<const char *>();
            applyCompressedAttrs(val["a"].as<JsonObjectConst>(), st);

            if (!_otaTriggerEntity.isEmpty() && eid == _otaTriggerEntity) {
                _lastOtaTriggerState = st.state.c_str();
            }
            if (_onEntityChanged) _onEntityChanged(eid);
        }
    }

    // Incremental delta ("c" = changed: { eid: { "+": { "s": ..., "a": {...} }, "-": { "a": [...] } } })
    JsonObjectConst changed = ev["c"].as<JsonObjectConst>();
    if (!changed.isNull()) {
        for (JsonPairConst kv : changed) {
            String eid = kv.key().c_str();
            JsonObjectConst delta = kv.value().as<JsonObjectConst>();
            if (delta.isNull()) continue;

            HAEntityState &st = _states[PsStr(eid)];
            st.entityId = eid;

            JsonObjectConst plus = delta["+"].as<JsonObjectConst>();
            if (!plus.isNull()) {
                if (plus["s"].is<const char *>()) {
                    st.state = plus["s"].as<const char *>();
                }
                applyCompressedAttrs(plus["a"].as<JsonObjectConst>(), st);
            }

            // Detect Home Assistant Update Button press (input_button / button timestamp changes!)
            if (!_otaTriggerEntity.isEmpty() && eid == _otaTriggerEntity) {
                String cur = st.state.c_str();
                if (!cur.isEmpty() && cur != "unknown" && cur != "unavailable" && cur != _lastOtaTriggerState) {
                    _lastOtaTriggerState = cur;
                    Serial.printf("[ota] Home Assistant trigger entity '%s' pressed! Starting OTA...\n", eid.c_str());
                    if (_onOtaTrigger) _onOtaTrigger("");
                }
            }

            if (_onEntityChanged) _onEntityChanged(eid);
        }
    }
}

void HAClient::handleAssistMessage(const char *jsonText, size_t length) {
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    if (deserializeJson(doc, jsonText, length)) return;

    const char *mtype = doc["type"] | "";
    if (strcmp(mtype, "result") == 0) {
        bool ok = doc["success"] | false;
        if (!ok) {
            const char *code = doc["error"]["code"] | "assist_error";
            const char *emsg = doc["error"]["message"] | "Assist pipeline request failed";
            Serial.printf("[assist] Request error (%s): %s\n", code, emsg);
            _assistActive = false;
            _assistHandlerId = -1;
            String friendly = String(emsg);
            if (friendly.indexOf("speech-to-text") >= 0 || strcmp(code, "stt-not-supported") == 0) {
                friendly = "Add a Speech-to-Text engine (Whisper) in HA -> Settings -> Voice Assistants";
            }
            if (_onAssist) _onAssist(AssistEventType::ERROR, friendly, String(code));
        }
        return;
    }

    if (strcmp(mtype, "event") != 0) return;

    JsonObjectConst ev = doc["event"].as<JsonObjectConst>();
    const char *evType = ev["type"] | "";
    JsonObjectConst data = ev["data"].as<JsonObjectConst>();

    if (strcmp(evType, "run-start") == 0) {
        int hid = data["runner_data"]["stt_binary_handler_id"] | -1;
        const char *cid = data["conversation_id"] | "";
        if (cid && *cid) _conversationId = cid;
        _assistHandlerId = hid;
        Serial.printf("[assist] run-start: stt_binary_handler_id=%d\n", hid);
        if (_onAssist) _onAssist(AssistEventType::RUN_START, String(hid), "");
    } else if (strcmp(evType, "stt-vad-start") == 0) {
        if (_onAssist) _onAssist(AssistEventType::VAD_START, "", "");
    } else if (strcmp(evType, "stt-vad-end") == 0) {
        if (_onAssist) _onAssist(AssistEventType::VAD_END, "", "");
    } else if (strcmp(evType, "stt-end") == 0) {
        _assistHandlerId = -1;
        const char *txt = data["stt_output"]["text"] | "";
        Serial.printf("[assist] stt-end: '%s'\n", txt);
        if (_onAssist) _onAssist(AssistEventType::STT_END, String(txt), "");
    } else if (strcmp(evType, "intent-end") == 0) {
        const char *cid = data["intent_output"]["conversation_id"] | "";
        if (cid && *cid) _conversationId = cid;
        const char *speech = data["intent_output"]["response"]["speech"]["plain"]["speech"] | "";
        Serial.printf("[assist] intent-end: '%s'\n", speech);
        if (_onAssist) _onAssist(AssistEventType::INTENT_END, String(speech), "");
    } else if (strcmp(evType, "tts-end") == 0) {
        const char *rawUrl = data["tts_output"]["url"] | "";
        const char *mime   = data["tts_output"]["mime_type"] | "";
        String fullUrl = (rawUrl && *rawUrl) ? resolveHaHttpUrl(String(rawUrl)) : String();
        Serial.printf("[assist] tts-end: url='%s' mime='%s'\n", fullUrl.c_str(), mime);
        if (_onAssist) _onAssist(AssistEventType::TTS_END, fullUrl, String(mime));
    } else if (strcmp(evType, "run-end") == 0) {
        Serial.println("[assist] run-end");
        _assistActive = false;
        _assistHandlerId = -1;
        if (_onAssist) _onAssist(AssistEventType::RUN_END, "", "");
    } else if (strcmp(evType, "error") == 0) {
        const char *code = data["code"] | "error";
        const char *emsg = data["message"] | "Assist error";
        Serial.printf("[assist] error (%s): %s\n", code, emsg);
        _assistActive = false;
        _assistHandlerId = -1;
        String friendly = String(emsg);
        if (friendly.indexOf("speech-to-text") >= 0 || strcmp(code, "stt-not-supported") == 0) {
            friendly = "Add a Speech-to-Text engine (Whisper) in HA -> Settings -> Voice Assistants";
        }
        if (_onAssist) _onAssist(AssistEventType::ERROR, friendly, String(code));
    }
}

static bool jsonHasId(const char *jsonText, uint32_t targetId) {
    if (targetId == 0 || !jsonText) return false;
    char p1[24], p2[24];
    snprintf(p1, sizeof(p1), "\"id\":%u", (unsigned)targetId);
    snprintf(p2, sizeof(p2), "\"id\": %u", (unsigned)targetId);
    const char *m = strstr(jsonText, p1);
    if (!m) m = strstr(jsonText, p2);
    if (!m) return false;
    // Ensure full integer match (next char is not a digit)
    char next = m[strlen(m == strstr(jsonText, p1) ? p1 : p2)];
    return next < '0' || next > '9';
}

void HAClient::handleMessage(const char *jsonText, size_t length) {
    // Route targeted messages directly without heavy filter overhead
    if (_assistReqId != 0 && jsonHasId(jsonText, _assistReqId)) {
        handleAssistMessage(jsonText, length);
        return;
    }
    if (_pipelineListReqId != 0 && jsonHasId(jsonText, _pipelineListReqId)) {
        uint32_t rid = _pipelineListReqId;
        _pipelineListReqId = 0;
        (void)rid;
        handlePipelineListMessage(jsonText, length);
        return;
    }
    if (_entitiesSubId != 0 && jsonHasId(jsonText, _entitiesSubId)) {
        handleSubscribedEntitiesEvent(jsonText, length);
        return;
    }
    if (_otaEventSubId != 0 && jsonHasId(jsonText, _otaEventSubId)) {
        SpiRamAllocator alloc;
        JsonDocument doc(&alloc);
        if (!deserializeJson(doc, jsonText, length) && strcmp(doc["type"] | "", "event") == 0) {
            String overrideUrl = doc["event"]["data"]["url"] | "";
            Serial.printf("[ota] Received HA event 'esp32_ha_display_ota' (url='%s')\n", overrideUrl.c_str());
            if (_onOtaTrigger) _onOtaTrigger(overrideUrl);
        }
        return;
    }

    SpiRamAllocator alloc;
    JsonDocument filter(&alloc);
    filter["type"] = true;
    filter["id"] = true;
    filter["success"] = true;

    JsonDocument doc(&alloc);
    if (deserializeJson(doc, jsonText, length, DeserializationOption::Filter(filter))) {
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

        // 1. Subscribe ONLY to watched dashboard entities (prevents >15KB payload disconnects!)
        subscribeWatchedEntities();

        // 2. Subscribe to custom HA OTA trigger event ('esp32_ha_display_ota')
        _otaEventSubId = ++_msgId;
        JsonDocument otaSub;
        otaSub["id"] = _otaEventSubId;
        otaSub["type"] = "subscribe_events";
        otaSub["event_type"] = "esp32_ha_display_ota";
        sendJson(otaSub);

        // 3. Auto-detect configured Assist STT/TTS pipelines
        queryAssistPipelines();

        _pendingStatesFetch = true;
        return;
    }

    if (strcmp(mtype, "auth_invalid") == 0) {
        Serial.println("[ha] Auth invalid! Check Long-Lived Access Token.");
        setStatus(false, "Invalid HA token");
        return;
    }
}

bool HAClient::startAssistPipeline(uint32_t sampleRate, bool wantTts, const char *wakePhrase) {
    if (!_authenticated) return false;

    // If we already queried pipelines and confirmed NO STT engine exists in HA, report clearly!
    if (_assistInfo.queried && !_assistInfo.hasStt) {
        if (_onAssist) {
            _onAssist(AssistEventType::ERROR,
                      "No Speech-to-Text engine in HA! Enable Whisper in HA -> Settings -> Voice Assistants",
                      "no_stt_engine");
        }
        return false;
    }

    _assistReqId = ++_msgId;
    _assistActive = true;
    _assistHandlerId = -1;
    _assistAudioEnded = false;

    bool useTts = wantTts && (!_assistInfo.queried || _assistInfo.hasTts);

    JsonDocument msg;
    msg["id"] = _assistReqId;
    msg["type"] = "assist_pipeline/run";
    msg["start_stage"] = "stt";
    msg["end_stage"] = useTts ? "tts" : "intent";
    if (!_assistInfo.pipelineId.isEmpty()) {
        msg["pipeline"] = _assistInfo.pipelineId;
    }
    msg["input"]["sample_rate"] = sampleRate;
    if (wakePhrase && *wakePhrase) {
        msg["input"]["wake_word_phrase"] = wakePhrase;
    }
    if (!_conversationId.isEmpty()) {
        msg["conversation_id"] = _conversationId;
    }
    msg["timeout"] = 30;

    Serial.printf("[assist] Starting pipeline id=%u (pipe='%s', sr=%u, end=%s)\n",
                  (unsigned)_assistReqId,
                  _assistInfo.pipelineName.isEmpty() ? "preferred" : _assistInfo.pipelineName.c_str(),
                  (unsigned)sampleRate, useTts ? "tts" : "intent");
    sendJson(msg);
    return true;
}

bool HAClient::sendAssistAudio(const int16_t *pcm, size_t sampleCount) {
    if (!_authenticated || !_assistActive || _assistHandlerId <= 0 || _assistAudioEnded || !pcm || sampleCount == 0) {
        return false;
    }
    size_t pcmBytes = sampleCount * sizeof(int16_t);
    size_t totalBytes = 1 + pcmBytes;
    if (totalBytes > _assistTxCap) {
        size_t newCap = max(totalBytes + 512, (size_t)4096);
        uint8_t *nb = (uint8_t *)(_assistTxBuf ? ps_realloc(_assistTxBuf, newCap) : ps_malloc(newCap));
        if (!nb) nb = (uint8_t *)(_assistTxBuf ? realloc(_assistTxBuf, newCap) : malloc(newCap));
        if (!nb) return false;
        _assistTxBuf = nb;
        _assistTxCap = newCap;
    }
    _assistTxBuf[0] = (uint8_t)_assistHandlerId;
    memcpy(_assistTxBuf + 1, pcm, pcmBytes);
    return _ws.sendBIN(_assistTxBuf, totalBytes);
}

bool HAClient::finishAssistAudio() {
    if (!_authenticated || !_assistActive || _assistHandlerId <= 0 || _assistAudioEnded) {
        return false;
    }
    _assistAudioEnded = true;
    uint8_t endByte = (uint8_t)_assistHandlerId;
    Serial.printf("[assist] Sending end-of-speech marker (handler=%u)\n", (unsigned)endByte);
    return _ws.sendBIN(&endByte, 1);
}

void HAClient::cancelAssistPipeline() {
    if (_assistActive && _authenticated && _assistHandlerId > 0 && !_assistAudioEnded) {
        uint8_t endByte = (uint8_t)_assistHandlerId;
        _ws.sendBIN(&endByte, 1);
    }
    _assistActive = false;
    _assistHandlerId = -1;
    _assistAudioEnded = true;
}

bool HAClient::downloadTtsAudio(const String &urlOrPath, uint8_t **outBuf, size_t *outLen, String &outMime) {
    if (!outBuf || !outLen || urlOrPath.isEmpty()) return false;
    *outBuf = nullptr;
    *outLen = 0;

    String url = resolveHaHttpUrl(urlOrPath);
    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure tlsClient;

    bool isHttps = url.startsWith("https://");
    bool began = isHttps ? (tlsClient.setInsecure(), http.begin(tlsClient, url))
                         : http.begin(plainClient, url);
    if (!began) return false;

    http.useHTTP10(true);
    http.setTimeout(10000);
    if (!_haToken.isEmpty()) {
        http.addHeader("Authorization", "Bearer " + _haToken);
    }
    const char *hdrs[] = {"Content-Type"};
    http.collectHeaders(hdrs, 1);

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        Serial.printf("[assist] TTS HTTP GET failed: %d (%s)\n", code, url.c_str());
        http.end();
        return false;
    }

    if (http.hasHeader("Content-Type")) {
        outMime = http.header("Content-Type");
    }

    int contentLen = http.getSize();
    size_t cap = (contentLen > 0 && contentLen < 1500000) ? (size_t)(contentLen + 16) : 65536;
    uint8_t *buf = (uint8_t *)ps_malloc(cap);
    if (!buf) {
        http.end();
        return false;
    }

    WiFiClient *stream = http.getStreamPtr();
    size_t total = 0;
    unsigned long lastReadMs = millis();
    while (http.connected() || (stream && stream->available() > 0)) {
        int avail = stream ? stream->available() : 0;
        if (avail > 0) {
            if (total + (size_t)avail > cap) {
                size_t newCap = max(cap * 2, total + (size_t)avail + 16384);
                if (newCap > 1600000) break;
                uint8_t *nb = (uint8_t *)ps_realloc(buf, newCap);
                if (!nb) break;
                buf = nb;
                cap = newCap;
            }
            int got = stream->readBytes(buf + total, avail);
            if (got > 0) {
                total += (size_t)got;
                lastReadMs = millis();
            }
        } else {
            if (contentLen > 0 && (int)total >= contentLen) break;
            if (millis() - lastReadMs > 2500) break;
            _ws.loop();
            delay(2);
        }
        if ((total & 0x3FFF) == 0) {
            _ws.loop();
        }
    }

    http.end();
    if (total == 0) {
        free(buf);
        return false;
    }
    *outBuf = buf;
    *outLen = total;
    Serial.printf("[assist] Downloaded TTS audio: %u bytes (%s)\n", (unsigned)total, outMime.c_str());
    return true;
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
    String friendly = st.friendlyName.isEmpty() ? tail : String(st.friendlyName.c_str());
    String lbl = ConfigStore::sanitizeAscii(tc.label.isEmpty() ? friendly : tc.label, 22);
    strncpy(out.label, lbl.c_str(), sizeof(out.label) - 1);

    bool active = false;
    String value = st.state.c_str();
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
        String sub = st.state.c_str();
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
            value = String(b) + st.unit.c_str();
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
            value = String(b) + st.unit.c_str();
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
        tc.entityId = st->entityId.c_str();
        int dot = st->entityId.indexOf('.');
        String dom = (dot > 0) ? st->entityId.substring(0, dot) : "home";
        String tail = (dot > 0) ? st->entityId.substring(dot + 1) : String(st->entityId.c_str());
        tail.replace("_", " ");
        ConfigStore::domainDefaults(dom, tc.icon, tc.color);
        tc.cardType = "auto";
        String fn = st->friendlyName.isEmpty() ? tail : String(st->friendlyName.c_str());
        tc.label = ConfigStore::sanitizeAscii(fn, 18);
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
    String rawState = (it != _states.end()) ? String(it->second.state.c_str()) : String("unknown");
    String unit     = (it != _states.end()) ? String(it->second.unit.c_str())  : String("");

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
