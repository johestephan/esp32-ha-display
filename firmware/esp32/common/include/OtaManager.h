#pragma once

#include <Arduino.h>
#include <functional>
#include "AppConfig.h"

struct OtaStatusSnapshot {
    String installedVersion = FW_VERSION;
    String latestVersion = FW_VERSION;
    String runningPartition;
    String lastMessage = "Ready";
    bool updateAvailable = false;
    bool inProgress = false;
    uint8_t progressPct = 0;
};

class OtaManager {
public:
    using ProgressCallback = std::function<void(uint8_t pct, const char *status, bool isError)>;

    void begin(const char *hostname, const String &password, ProgressCallback onProgress);
    void setPassword(const String &password);
    void loop();

    OtaStatusSnapshot getStatus() const;
    String getRunningPartitionName() const;

    // Check latest version (supports JSON manifest URL or GitHub Releases latest API)
    bool checkForUpdate(const String &otaUrl);

    // Pull & flash .bin firmware over HTTP/HTTPS (handles GitHub 302 redirects!)
    bool performHttpOta(const String &url);

    // Queue an HTTP OTA from an async trigger (Web API or Home Assistant button/event)
    void scheduleHttpOta(const String &url);
    bool hasPendingOta() const { return _pendingOta; }

    // Direct HTTP upload streaming hooks (for WebConfigServer /api/ota/upload)
    bool beginDirectUpload(size_t totalSize = 0);
    bool writeDirectUpload(const uint8_t *data, size_t len);
    bool endDirectUpload();
    void abortDirectUpload(const char *reason);

private:
    ProgressCallback _onProgress;
    bool _arduinoOtaStarted = false;
    bool _inProgress = false;
    bool _pendingOta = false;
    String _pendingUrl;
    String _latestVersion = FW_VERSION;
    String _resolvedBinUrl;
    String _lastMessage = "Ready";
    bool _updateAvailable = false;
    uint8_t _progressPct = 0;
    size_t _uploadTotal = 0;
    size_t _uploadWritten = 0;
    uint8_t _lastReportedPct = 255;

    static int compareVersions(const String &a, const String &b);
    void reportProgress(uint8_t pct, const char *msg, bool isError = false);
};
