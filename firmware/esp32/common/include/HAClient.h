#pragma once

#include <Arduino.h>
#include <WebSocketsClient.h>
#include <functional>
#include <map>
#include <set>
#include <vector>
#include "AppConfig.h"
#include "DashboardUI.h"
#include "PsramSupport.h"

struct HAEntityState {
    PsStr entityId;
    PsStr state;
    PsStr friendlyName;
    PsStr unit;
    PsStr deviceClass;

    // Light attributes
    bool hasBrightness = false;
    int brightness = 0; // 0..255
    bool hasColorTemp = false;
    int colorTempKelvin = 4000;
    int minColorTempKelvin = 2000;
    int maxColorTempKelvin = 6500;

    // Climate (Airco / Thermostat) attributes
    bool hasCurrentTemp = false;
    float currentTemp = 0.0f;
    bool hasTargetTemp = false;
    float targetTemp = 21.0f;
    float minTemp = 16.0f;
    float maxTemp = 30.0f;
    float tempStep = 0.5f;
    bool hasHumidity = false;
    float currentHumidity = 0.0f;
    PsStr fanMode;
    PsStrVector fanModes;
    PsStr swingMode;
    PsStrVector swingModes;
    PsStrVector hvacModes;

    // Cover (MotionBlinds / Shades) attributes
    bool hasCurrentPos = false;
    int currentPos = 0; // 0..100
    bool hasTiltPos = false;
    int currentTiltPos = 0; // 0..100

    // Fan / Media / Number attributes
    bool hasPercentage = false;
    int percentage = 0; // 0..100
    bool hasVolume = false;
    float volumeLevel = 0.0f; // 0.0..1.0
    bool hasMinMax = false;
    float minVal = 0.0f;
    float maxVal = 100.0f;
    float stepVal = 1.0f;
};

using PsEntityMap = std::map<
    PsStr,
    HAEntityState,
    PsStrLess,
    PsramStlAllocator<std::pair<const PsStr, HAEntityState>>
>;

enum class AssistEventType : uint8_t {
    RUN_START = 0,
    VAD_START,
    VAD_END,
    STT_END,
    INTENT_END,
    TTS_END,
    RUN_END,
    ERROR
};

struct AssistPipelineInfo {
    bool queried = false;
    bool hasStt = false;
    bool hasTts = false;
    String pipelineId;
    String pipelineName;
    String sttEngine;
    String ttsEngine;
    String summary = "Checking HA Assist...";
};

class HAClient {
public:
    using StatusCallback = std::function<void(bool connected, const char *statusMsg)>;
    using StatesLoadedCallback = std::function<void()>;
    using EntityChangedCallback = std::function<void(const String &entityId)>;
    using AssistEventCallback = std::function<void(AssistEventType type, const String &text, const String &extra)>;
    using SyncProgressCallback = std::function<void(bool active, size_t scanned, size_t kept)>;
    using OtaTriggerCallback = std::function<void(const String &overrideUrl)>;

    void setCallbacks(StatusCallback onStatus,
                      StatesLoadedCallback onStatesLoaded,
                      EntityChangedCallback onEntityChanged);
    void setAssistCallback(AssistEventCallback onAssist) { _onAssist = onAssist; }
    void setSyncProgressCallback(SyncProgressCallback onSync) { _onSyncProgress = onSync; }
    void setOtaTriggerCallback(OtaTriggerCallback onOta) { _onOtaTrigger = onOta; }

    void setWatchedEntities(const std::vector<PageConfig> &pages, const String &otaTriggerEntity);
    void connect(const String &haUrl, const String &haToken);
    void disconnect();
    void loop();
    void forceRefreshStates();

    bool isConnected() const { return _authenticated; }
    bool isSyncing() const { return _syncing; }
    const String &statusMessage() const { return _statusMsg; }
    const PsEntityMap &states() const { return _states; }
    const HAEntityState *findEntity(const String &entityId) const;
    const AssistPipelineInfo &assistInfo() const { return _assistInfo; }

    // Publish device firmware sensor state to Home Assistant (sensor.ha_display_firmware)
    bool publishFirmwareSensor(const String &installedVer, const String &latestVer,
                               bool updateAvail, const String &ipUrl,
                               const String &otaUrl, const String &triggerEntity);

    // Fire a lightweight Home Assistant event (e.g. esp32_ha_display_alarm on alarm ring/snooze/stop)
    bool fireAlarmEvent(const char *action, const char *timeStr);

    // Resolve effective card type ("toggle", "slider", "cover", "climate", "sensor")
    static String resolveCardType(const TileConfig &tc);

    void formatTile(const TileConfig &tc, TileView &out) const;
    void autoPopulatePages(std::vector<PageConfig> &outPages) const;
    bool triggerTileTap(const TileConfig &tc, String &toastMsg, uint16_t &toastCol);

    // Rich Home Assistant service calls for sliders, blinds, aircos, media
    bool callServiceSimple(const String &domain, const String &service, const String &entityId);
    bool setCoverPosition(const String &entityId, int positionPct);
    bool setCoverTiltPosition(const String &entityId, int tiltPct);
    bool setClimateTemperature(const String &entityId, float tempC);
    bool setClimateHvacMode(const String &entityId, const String &mode);
    bool setClimateFanMode(const String &entityId, const String &mode);
    bool setClimateSwingMode(const String &entityId, const String &mode);
    bool setLightBrightnessPct(const String &entityId, int pct);
    bool setLightColorTempKelvin(const String &entityId, int kelvin);
    bool setFanPercentage(const String &entityId, int pct);
    bool setMediaVolume(const String &entityId, float volume01);
    bool setNumberValue(const String &entityId, float val);

    // Home Assistant Assist Voice Pipeline (assist_pipeline/run over WebSocket)
    bool startAssistPipeline(uint32_t sampleRate = 16000, bool wantTts = true, const char *wakePhrase = "okay nabu");
    bool hasAssistBinaryHandler() const { return _assistActive && _assistHandlerId > 0; }
    bool isAssistActive() const { return _assistActive; }
    bool sendAssistAudio(const int16_t *pcm, size_t sampleCount);
    bool finishAssistAudio();
    void cancelAssistPipeline();
    bool downloadTtsAudio(const String &urlOrPath, uint8_t **outBuf, size_t *outLen, String &outMime);

private:
    WebSocketsClient _ws;
    bool _active = false;
    bool _authenticated = false;
    bool _syncing = false;
    bool _pendingStatesFetch = false;
    bool _forceNextStatesFetch = true;
    unsigned long _lastStatesSyncMs = 0;
    String _haUrl;
    String _haToken;
    String _statusMsg = "Not configured";
    uint32_t _msgId = 10;

    // Targeted subscribe_entities subscription (avoids >15KB unrelated events!)
    std::set<String> _watchedEntities;
    String _otaTriggerEntity = "input_button.ha_display_ota";
    String _lastOtaTriggerState;
    uint32_t _entitiesSubId = 0;
    uint32_t _otaEventSubId = 0;
    uint32_t _pipelineListReqId = 0;
    AssistPipelineInfo _assistInfo;

    // Active Assist Pipeline state
    bool _assistActive = false;
    uint32_t _assistReqId = 0;
    int _assistHandlerId = -1;
    bool _assistAudioEnded = false;
    String _conversationId;
    uint8_t *_assistTxBuf = nullptr;
    size_t _assistTxCap = 0;

    PsEntityMap _states;

    char *_fragBuf = nullptr;
    size_t _fragLen = 0;
    size_t _fragCap = 0;

    StatusCallback _onStatus;
    StatesLoadedCallback _onStatesLoaded;
    EntityChangedCallback _onEntityChanged;
    AssistEventCallback _onAssist;
    SyncProgressCallback _onSyncProgress;
    OtaTriggerCallback _onOtaTrigger;

    bool shouldKeepEntity(const char *entityId, const char *deviceClass) const;
    static bool isUsefulSensorClass(const char *deviceClass);
    String resolveHaHttpUrl(const String &urlOrPath) const;
    void subscribeWatchedEntities();
    void queryAssistPipelines();
    void handleWsEvent(WStype_t type, uint8_t *payload, size_t length);
    void handleMessage(const char *jsonText, size_t length);
    void handleAssistMessage(const char *jsonText, size_t length);
    void handlePipelineListMessage(const char *jsonText, size_t length);
    void handleSubscribedEntitiesEvent(const char *jsonText, size_t length);
    void applyCompressedAttrs(JsonObjectConst attrs, HAEntityState &st) const;
    bool fetchStatesHttp();
    void addEntityFilter(JsonObject obj) const;
    void parseEntityObject(JsonObjectConst obj, HAEntityState &st) const;
    bool appendFragment(const uint8_t *data, size_t len);
    void clearFragments();
    void setStatus(bool connected, const char *msg);
    void sendJson(const JsonDocument &doc);
};
