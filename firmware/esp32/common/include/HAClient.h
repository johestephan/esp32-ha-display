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
    bool hasBrightness = false;
    int brightness = 0;
    bool hasCurrentTemp = false;
    float currentTemp = 0.0f;
    bool hasTargetTemp = false;
    float targetTemp = 0.0f;
    bool hasCurrentPos = false;
    int currentPos = 0;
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

    void formatTile(const TileConfig &tc, TileView &out) const;
    void autoPopulatePages(std::vector<PageConfig> &outPages) const;
    bool triggerTileTap(const TileConfig &tc, String &toastMsg, uint16_t &toastCol);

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

    // PSRAM reassembly buffer for fragmented WebSocket messages
    char *_fragBuf = nullptr;
    size_t _fragLen = 0;
    size_t _fragCap = 0;

    StatusCallback _onStatus;
    StatesLoadedCallback _onStatesLoaded;
    EntityChangedCallback _onEntityChanged;

    void handleWsEvent(WStype_t type, uint8_t *payload, size_t length);
    void handleMessage(const char *jsonText, size_t length);
    bool fetchStatesHttp();
    void parseEntityObject(JsonObjectConst obj, HAEntityState &st) const;
    bool appendFragment(const uint8_t *data, size_t len);
    void clearFragments();
    void setStatus(bool connected, const char *msg);
    void sendJson(const JsonDocument &doc);
};
