#include "UniversalMeshNode.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include <cstring>
#include <cmath>

#ifndef DISPLAY_BOARD_NAME
#define DISPLAY_BOARD_NAME "ESP32-HA-Display"
#endif

UniversalMeshNode *UniversalMeshNode::_self = nullptr;

void UniversalMeshNode::staticV2Callback(const MeshPacketV2 *pkt, const uint8_t *payload, size_t len,
                                         bool isEmergency112, const uint8_t *senderMac) {
    if (_self) {
        _self->handleV2Message(pkt, payload, len, isEmergency112, senderMac);
    }
}

void UniversalMeshNode::staticOtaCallback(const UMOtaCmdPayload *cmd, const uint8_t originWijkMac[6]) {
    if (_self) {
        _self->handleOtaRequest(cmd, originWijkMac);
    }
}

bool UniversalMeshNode::reportOtaStatus(uint8_t state, uint32_t counter, const char *detail) {
    if (!_enabled || !_initialized) return false;
    return _mesh.sendOtaStatus(state, counter, detail);
}

void UniversalMeshNode::handleOtaRequest(const UMOtaCmdPayload *cmd, const uint8_t originWijkMac[6]) {
    (void)originWijkMac;
    if (!_enabled || !cmd) return;
    Serial.printf("[um] Authenticated Wijk-Channel OTA cmd op=%u ctr=%lu target=%s url=%s\n",
                  (unsigned)cmd->op, (unsigned long)cmd->counter, cmd->hwTarget, cmd->url);
    if (cmd->op == UM_OTA_OP_PULL_HTTP && cmd->url[0] != '\0') {
        _mesh.sendOtaStatus(UM_OTA_STATE_ACCEPTED, cmd->counter, "queued");
        if (_onOtaRequest) {
            _onOtaRequest(cmd->op, cmd->counter, cmd->url);
        }
    } else if (cmd->op == UM_OTA_OP_WAKE_AP) {
        _mesh.sendOtaStatus(UM_OTA_STATE_REPORT, cmd->counter, "web_ui_active");
    } else {
        _mesh.sendOtaStatus(UM_OTA_STATE_REJECTED, cmd->counter, "unsupported_op");
    }
}

void UniversalMeshNode::configureMeshChannels() {
    UMNodeConfig umCfg;
    UMConfig::loadDefaults(umCfg);
    umCfg.role = 0; // Sensor / Client node
    umCfg.wifiChannel = _channel;

    strncpy(umCfg.nodeName, _nodeName.c_str(), sizeof(umCfg.nodeName) - 1);
    umCfg.nodeName[sizeof(umCfg.nodeName) - 1] = '\0';

    String chName = _meshChannel;
    chName.trim();
    if (chName.isEmpty()) chName = "1";

    strncpy(umCfg.channel, chName.c_str(), sizeof(umCfg.channel) - 1);
    umCfg.channel[sizeof(umCfg.channel) - 1] = '\0';

    strncpy(umCfg.salt, _salt.c_str(), sizeof(umCfg.salt) - 1);
    umCfg.salt[sizeof(umCfg.salt) - 1] = '\0';

    strncpy(umCfg.networkKey, _networkKey.c_str(), sizeof(umCfg.networkKey) - 1);
    umCfg.networkKey[sizeof(umCfg.networkKey) - 1] = '\0';

    // Always keep Slot 0 ("1") and Slot 1 ("112") active;
    // enable Slot 2 (Wijk / Home Channel) when a custom channel is set
    if (chName != "1" && chName != "112") {
        umCfg.channels[UM_WIJK_CHANNEL_SLOT].enabled = true;
        strncpy(umCfg.channels[UM_WIJK_CHANNEL_SLOT].channelId, chName.c_str(),
                sizeof(umCfg.channels[UM_WIJK_CHANNEL_SLOT].channelId) - 1);
        umCfg.channels[UM_WIJK_CHANNEL_SLOT].channelId[sizeof(umCfg.channels[UM_WIJK_CHANNEL_SLOT].channelId) - 1] = '\0';
        strncpy(umCfg.channels[UM_WIJK_CHANNEL_SLOT].salt, _salt.c_str(),
                sizeof(umCfg.channels[UM_WIJK_CHANNEL_SLOT].salt) - 1);
        umCfg.channels[UM_WIJK_CHANNEL_SLOT].salt[sizeof(umCfg.channels[UM_WIJK_CHANNEL_SLOT].salt) - 1] = '\0';
        strncpy(umCfg.channels[UM_WIJK_CHANNEL_SLOT].key, _networkKey.c_str(),
                sizeof(umCfg.channels[UM_WIJK_CHANNEL_SLOT].key) - 1);
        umCfg.channels[UM_WIJK_CHANNEL_SLOT].key[sizeof(umCfg.channels[UM_WIJK_CHANNEL_SLOT].key) - 1] = '\0';
    }
    umCfg.mqttChannelSlot = UM_WIJK_CHANNEL_SLOT;

    _mesh.configureFromConfig(umCfg);
    _mesh.setHardwareTarget(DISPLAY_BOARD_NAME, FW_VERSION);

    // Also set V1 legacy network key if provided for backward compatibility
    if (!_networkKey.isEmpty()) {
        _mesh.setNetworkKey(_networkKey.c_str());
    }
}

void UniversalMeshNode::startMesh(uint8_t ch) {
    if (ch < 1 || ch > 13) ch = 1;
    _channel = ch;
    _self = this;

    configureMeshChannels();

    bool ok = _mesh.begin(_channel, MESH_NODE);
    if (ok) {
        _initialized = true;
        _mesh.onReceiveV2(staticV2Callback);
        _mesh.onOtaRequest(staticOtaCallback);
        char macStr[18];
        umMacToString(_mesh.localMac(), macStr);
        Serial.printf("[um] UniversalMesh v%s Sensor Node started: board='%s' fw=%s name='%s' mac=%s rf_ch=%u mesh_ch='%s' hash=0x%04X enc=%s\n",
                      UM_VERSION, DISPLAY_BOARD_NAME, FW_VERSION,
                      _nodeName.c_str(), macStr, (unsigned)_channel,
                      _mesh.activeChannel().channelName,
                      (unsigned)_mesh.activeChannel().channelHash,
                      (_meshChannel != "1" && _meshChannel != "112") ? "lowsecc" : "public");
    } else {
        Serial.println("[um] UniversalMesh begin() failed!");
    }
}

void UniversalMeshNode::applyConfig(const AppConfig &cfg, uint8_t activeWifiChannel) {
    _enabled     = cfg.umEnabled;
    _nodeName    = cfg.umNodeName.isEmpty() ? "CrowPanel-7" : cfg.umNodeName;
    _intervalSec = constrain(cfg.umTelemetrySec, (uint16_t)10, (uint16_t)3600);
    _meshChannel = cfg.umMeshChannel.isEmpty() ? "1" : cfg.umMeshChannel;
    _salt        = cfg.umSalt;
    _networkKey  = cfg.umNetworkKey;

    uint8_t targetCh = (activeWifiChannel >= 1 && activeWifiChannel <= 13)
                           ? activeWifiChannel
                           : constrain(cfg.umChannel, (uint8_t)1, (uint8_t)13);

    if (!_enabled) {
        Serial.println("[um] UniversalMesh Sensor Node disabled by setting");
        return;
    }

    if (!_initialized) {
        startMesh(targetCh);
        _lastTelemetryMs = millis() - ((unsigned long)_intervalSec * 1000UL) + 6000UL;
    } else {
        if (targetCh != _channel) {
            _channel = targetCh;
            _mesh.transport().setChannel(_channel);
            Serial.printf("[um] Switched RF mesh channel to %u\n", (unsigned)_channel);
        }
        configureMeshChannels();
        _mesh.scanLocalWijks();
    }
}

void UniversalMeshNode::syncWifiChannel(uint8_t activeWifiChannel) {
    if (!_enabled || !_initialized) return;
    if (activeWifiChannel < 1 || activeWifiChannel > 13) return;
    if (activeWifiChannel == _channel) return;

    _channel = activeWifiChannel;
    _mesh.transport().setChannel(_channel);
    _mesh.scanLocalWijks();
    Serial.printf("[um] Synced UniversalMesh to Wi-Fi channel %u\n", (unsigned)_channel);
}

void UniversalMeshNode::loop(uint8_t brightnessPct, bool haConnected) {
    if (!_enabled || !_initialized) return;

    _mesh.update();

    unsigned long now = millis();
    if (now - _lastTelemetryMs >= (unsigned long)_intervalSec * 1000UL) {
        sendTelemetryNow(brightnessPct, haConnected);
    }
}

bool UniversalMeshNode::sendTelemetryNow(uint8_t brightnessPct, bool haConnected) {
    if (!_enabled || !_initialized) return false;
    _lastTelemetryMs = millis();

    float cpuTemp = 0.0f;
#if defined(ESP32)
    cpuTemp = temperatureRead();
#endif

    JsonDocument doc;
    doc["node"]     = _nodeName;
    doc["role"]     = "display_sensor";
    doc["cpu_temp"] = roundf(cpuTemp * 10.0f) / 10.0f;
    doc["bri"]      = brightnessPct;
    doc["ha"]       = haConnected ? 1 : 0;
    if (WiFi.status() == WL_CONNECTED) {
        doc["rssi"] = WiFi.RSSI();
    }
    doc["uptime"]   = millis() / 1000UL;
    doc["heap"]     = (uint32_t)ESP.getFreeHeap();

    String json;
    serializeJson(doc, json);

    // Prefer dedicated Wijk / Home Channel (Slot 2) with sendHome() when active (supports 868 MHz roaming)
    bool ok = false;
    if (_mesh.channelAt(UM_WIJK_CHANNEL_SLOT).valid &&
        _mesh.activeChannel().channelHash == _mesh.channelAt(UM_WIJK_CHANNEL_SLOT).channelHash) {
        ok = _mesh.sendHome(UM_PAYLOAD_SENSOR_JSON, APP_ID_TELEMETRY,
                            reinterpret_cast<const uint8_t *>(json.c_str()),
                            json.length(), 4);
    } else {
        ok = _mesh.sendV2ToCoordinator(
            APP_ID_TELEMETRY,
            reinterpret_cast<const uint8_t *>(json.c_str()),
            json.length(),
            true,  // WTW routable if local coordinator unavailable
            false, // not emergency 112
            UM_PAYLOAD_SENSOR_JSON
        );
    }

    _sensorTxCount++;
    _lastTxOk = ok;
    _hasSentOnce = true;

    Serial.printf("[um] Sensor telemetry TX #%u on ch='%s' (%u bytes, %.1fC) -> %s\n",
                  (unsigned)_sensorTxCount, _mesh.activeChannel().channelName,
                  (unsigned)json.length(), cpuTemp,
                  ok ? "OK" : "QUEUED/NO_ACK");
    return ok;
}

bool UniversalMeshNode::scanAndRegister() {
    if (!_enabled || !_initialized) return false;
    bool ok = _mesh.scanLocalWijks();
    _mesh.registerWithLocalWijk();
    Serial.printf("[um] Triggered local Wijk scan & register (%s)\n", ok ? "OK" : "sent");
    return ok;
}

void UniversalMeshNode::handleV2Message(const MeshPacketV2 *pkt, const uint8_t *payload, size_t len,
                                        bool isEmergency112, const uint8_t *senderMac) {
    (void)senderMac;
    if (!_enabled || !pkt || !payload || len == 0) return;

    char fromMac[18];
    umMacToString(pkt->srcMac, fromMac);

    char text[UM_MAX_PAYLOAD_SIZE + 1];
    size_t n = (len > UM_MAX_PAYLOAD_SIZE) ? UM_MAX_PAYLOAD_SIZE : len;
    memcpy(text, payload, n);
    text[n] = '\0';

    int slot = _mesh.findChannelSlotByHash(pkt->channelHash);
    const char *chName = (slot >= 0) ? _mesh.channelAt(slot).channelName : "?";

    // Always treat any Channel 112 / emergency flag / emergency payloadType as 112 Emergency!
    bool is112 = isEmergency112 ||
                 umHasFlag(pkt, UM_FLAG_PRIORITY_EMERGENCY) ||
                 (pkt->channelHash == _mesh.emergency112Channel().channelHash) ||
                 (pkt->payloadType == UM_PAYLOAD_EMERGENCY_TEXT) ||
                 (strcmp(chName, "112") == 0);

    String displayMsg = ConfigStore::sanitizeAscii(String(text), sizeof(_lastRxMsg) - 1);

    if (!is112 && pkt->appId == APP_ID_DISPLAY) {
        JsonDocument doc;
        if (deserializeJson(doc, text) == DeserializationError::Ok) {
            String t = doc["title"] | "";
            String b = doc["body"]  | "";
            if (!t.isEmpty() || !b.isEmpty()) {
                displayMsg = ConfigStore::sanitizeAscii(t + (t.isEmpty() ? "" : ": ") + b,
                                                        sizeof(_lastRxMsg) - 1);
            }
        }
    }

    strncpy(_lastRxMsg, displayMsg.c_str(), sizeof(_lastRxMsg) - 1);
    _lastRxMsg[sizeof(_lastRxMsg) - 1] = '\0';

    Serial.printf("[um] RX ch=%s from=%s 112=%d app=0x%02X: %s\n",
                  chName, fromMac, is112 ? 1 : 0, (unsigned)pkt->appId, _lastRxMsg);

    if (_onIncoming) {
        _onIncoming(is112, fromMac, chName, is112 ? text : _lastRxMsg);
    }
}

MeshStatusSnapshot UniversalMeshNode::getStatus() const {
    MeshStatusSnapshot s;
    s.enabled = _enabled;
    s.running = _enabled && _initialized;
    s.intervalSec = _intervalSec;
    strncpy(s.nodeName, _nodeName.c_str(), sizeof(s.nodeName) - 1);
    strncpy(s.meshChannel, _meshChannel.c_str(), sizeof(s.meshChannel) - 1);
    s.hasSalt = !_salt.isEmpty();
    s.hasNetworkKey = !_networkKey.isEmpty();
    s.encrypted = (_meshChannel != "1" && _meshChannel != "112");
#if defined(ESP32)
    s.cpuTempC = temperatureRead();
#endif

    if (_initialized) {
        const UMMeshStats &ms = _mesh.stats();
        s.registered = _mesh.isRegisteredWithWijk();
        s.channel = _mesh.wifiChannel();
        s.channelHash = _mesh.activeChannel().channelHash;
        umMacToString(_mesh.localMac(), s.localMac);
        umMacToString(_mesh.homeWijkMac(), s.homeWijkMac);
        if (_mesh.homeWijkName()) {
            strncpy(s.homeWijkName, _mesh.homeWijkName(), sizeof(s.homeWijkName) - 1);
        }
        s.rxPackets = ms.rxPackets;
        s.txPackets = ms.txPackets;
        s.forwarded = ms.forwardedMesh;
        s.emergency112 = ms.emergency112;
        strncpy(s.lastEvent, ms.lastEvent, sizeof(s.lastEvent) - 1);
    } else {
        s.channel = _channel;
        String mac = WiFi.macAddress();
        strncpy(s.localMac, mac.c_str(), sizeof(s.localMac) - 1);
    }

    s.sensorTxCount = _sensorTxCount;
    s.lastTxOk = _lastTxOk;
    s.lastTxAgeSec = _hasSentOnce ? (int32_t)((millis() - _lastTelemetryMs) / 1000UL) : -1;
    strncpy(s.lastRxMsg, _lastRxMsg, sizeof(s.lastRxMsg) - 1);
    strncpy(s.umVersion, UM_VERSION, sizeof(s.umVersion) - 1);
    return s;
}
