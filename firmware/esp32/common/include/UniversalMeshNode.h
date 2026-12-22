#pragma once

#include <Arduino.h>
#include <functional>
#include "UniversalMesh.h"
#include "AppConfig.h"

struct MeshStatusSnapshot {
    bool enabled = true;
    bool running = false;
    bool registered = false;
    uint8_t channel = 1;          // Active RF Wi-Fi/ESP-NOW channel (1..13)
    uint16_t intervalSec = 60;
    float cpuTempC = 0.0f;
    char nodeName[24] = "CrowPanel-7";
    char meshChannel[24] = "1";   // Logical UniversalMesh channel name
    uint16_t channelHash = 0;     // Active channel hash
    bool hasSalt = false;
    bool hasNetworkKey = false;
    bool encrypted = false;       // True when using lowsecc custom channel encryption
    char localMac[18] = "00:00:00:00:00:00";
    char homeWijkMac[18] = "00:00:00:00:00:00";
    char homeWijkName[24] = "";
    uint32_t rxPackets = 0;
    uint32_t txPackets = 0;
    uint32_t forwarded = 0;
    uint32_t emergency112 = 0;
    uint32_t sensorTxCount = 0;
    bool lastTxOk = false;
    int32_t lastTxAgeSec = -1;
    char lastEvent[36] = "";
    char lastRxMsg[96] = "";
    char umVersion[20] = UM_VERSION;
};

class UniversalMeshNode {
public:
    static constexpr uint8_t APP_ID_TELEMETRY = 0x03;
    static constexpr uint8_t APP_ID_DISPLAY   = 0x20;

    using IncomingCallback = std::function<void(bool isEmergency112, const char *fromMac,
                                                const char *channel, const char *text)>;
    using OtaRequestCallback = std::function<void(uint8_t op, uint32_t counter, const char *url)>;

    void setIncomingCallback(IncomingCallback cb) { _onIncoming = cb; }
    void setOtaRequestCallback(OtaRequestCallback cb) { _onOtaRequest = cb; }
    bool reportOtaStatus(uint8_t state, uint32_t counter = 0, const char *detail = nullptr);

    void applyConfig(const AppConfig &cfg, uint8_t activeWifiChannel);
    void syncWifiChannel(uint8_t activeWifiChannel);
    void loop(uint8_t brightnessPct, bool haConnected);

    bool sendTelemetryNow(uint8_t brightnessPct, bool haConnected);
    bool scanAndRegister();

    bool isEnabled() const { return _enabled; }
    bool isRunning() const { return _enabled && _initialized; }
    MeshStatusSnapshot getStatus() const;

private:
    static UniversalMeshNode *_self;

    UniversalMesh _mesh;
    bool _enabled = true;
    bool _initialized = false;
    uint8_t _channel = 1;
    uint16_t _intervalSec = 60;
    String _nodeName = "CrowPanel-7";
    String _meshChannel = "1";
    String _salt;
    String _networkKey;

    unsigned long _lastTelemetryMs = 0;
    uint32_t _sensorTxCount = 0;
    bool _lastTxOk = false;
    bool _hasSentOnce = false;
    char _lastRxMsg[96] = "";

    IncomingCallback _onIncoming;
    OtaRequestCallback _onOtaRequest;

    void configureMeshChannels();
    void startMesh(uint8_t ch);
    void handleV2Message(const MeshPacketV2 *pkt, const uint8_t *payload, size_t len,
                         bool isEmergency112, const uint8_t *senderMac);
    void handleOtaRequest(const UMOtaCmdPayload *cmd, const uint8_t originWijkMac[6]);
    static void staticV2Callback(const MeshPacketV2 *pkt, const uint8_t *payload, size_t len,
                                 bool isEmergency112, const uint8_t *senderMac);
    static void staticOtaCallback(const UMOtaCmdPayload *cmd, const uint8_t originWijkMac[6]);
};
