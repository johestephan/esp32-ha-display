#pragma once

#include <Arduino.h>
#include <WebSocketsClient.h>
#include <functional>
#include <map>
#include <vector>
#include "AppConfig.h"
#include "DashboardUI.h"

struct HAEntityState {
    String entityId;
    String state;
    String friendlyName;
    String unit;
    String deviceClass;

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
    String fanMode;
    std::vector<String> fanModes;
    String swingMode;
    std::vector<String> swingModes;
    std::vector<String> hvacModes;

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

class HAClient {
public:
    using StatusCallback = std::function<void(bool connected, const char *statusMsg)>;
    using StatesLoadedCallback = std::function<void()>;
    using EntityChangedCallback = std::function<void(const String &entityId)>;

    void setCallbacks(StatusCallback onStatus,
                      StatesLoadedCallback onStatesLoaded,
                      EntityChangedCallback onEntityChanged);

    void connect(const String &haUrl, const String &haToken);
    void disconnect();
    void loop();

    bool isConnected() const { return _authenticated; }
    const String &statusMessage() const { return _statusMsg; }
    const std::map<String, HAEntityState> &states() const { return _states; }
    const HAEntityState *findEntity(const String &entityId) const;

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

private:
    WebSocketsClient _ws;
    bool _active = false;
    bool _authenticated = false;
    bool _pendingStatesFetch = false;
    String _haUrl;
    String _haToken;
    String _statusMsg = "Not configured";
    uint32_t _msgId = 10;

    std::map<String, HAEntityState> _states;

    char *_fragBuf = nullptr;
    size_t _fragLen = 0;
    size_t _fragCap = 0;

    StatusCallback _onStatus;
    StatesLoadedCallback _onStatesLoaded;
    EntityChangedCallback _onEntityChanged;

    void handleWsEvent(WStype_t type, uint8_t *payload, size_t length);
    void handleMessage(const char *jsonText, size_t length);
    bool fetchStatesHttp();
    void addEntityFilter(JsonObject obj) const;
    void parseEntityObject(JsonObjectConst obj, HAEntityState &st) const;
    bool appendFragment(const uint8_t *data, size_t len);
    void clearFragments();
    void setStatus(bool connected, const char *msg);
    void sendJson(const JsonDocument &doc);
};
