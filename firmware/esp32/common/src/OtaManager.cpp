#include "OtaManager.h"
#include <WiFi.h>
#include <ArduinoOTA.h>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFiClientSecure.h>
#include <esp_ota_ops.h>

String OtaManager::getRunningPartitionName() const {
    const esp_partition_t *p = esp_ota_get_running_partition();
    return p ? String(p->label) : String("unknown");
}

OtaStatusSnapshot OtaManager::getStatus() const {
    OtaStatusSnapshot s;
    s.installedVersion = FW_VERSION;
    s.latestVersion    = _latestVersion;
    s.runningPartition = getRunningPartitionName();
    s.lastMessage      = _lastMessage;
    s.updateAvailable  = _updateAvailable;
    s.inProgress       = _inProgress;
    s.progressPct      = _progressPct;
    return s;
}

int OtaManager::compareVersions(const String &aRaw, const String &bRaw) {
    String a = aRaw, b = bRaw;
    a.trim(); b.trim();
    if (a.startsWith("v") || a.startsWith("V")) a = a.substring(1);
    if (b.startsWith("v") || b.startsWith("V")) b = b.substring(1);
    int a1 = 0, a2 = 0, a3 = 0;
    int b1 = 0, b2 = 0, b3 = 0;
    sscanf(a.c_str(), "%d.%d.%d", &a1, &a2, &a3);
    sscanf(b.c_str(), "%d.%d.%d", &b1, &b2, &b3);
    if (a1 != b1) return (a1 > b1) ? 1 : -1;
    if (a2 != b2) return (a2 > b2) ? 1 : -1;
    if (a3 != b3) return (a3 > b3) ? 1 : -1;
    return 0;
}

void OtaManager::reportProgress(uint8_t pct, const char *msg, bool isError) {
    _progressPct = pct;
    _lastMessage = msg ? msg : "";
    if (_onProgress) {
        _onProgress(pct, _lastMessage.c_str(), isError);
    }
}

void OtaManager::begin(const char *hostname, const String &password, ProgressCallback onProgress) {
    _onProgress = onProgress;

    ArduinoOTA.setHostname(hostname && *hostname ? hostname : "ha-display");
    if (!password.isEmpty()) {
        ArduinoOTA.setPassword(password.c_str());
    }

    ArduinoOTA.onStart([this]() {
        _inProgress = true;
        _lastReportedPct = 255;
        reportProgress(0, "Starting Wireless OTA (ArduinoOTA)...");
    });
    ArduinoOTA.onProgress([this](unsigned int progress, unsigned int total) {
        uint8_t pct = (total > 0) ? (uint8_t)((progress * 100U) / total) : 0;
        if (pct != _lastReportedPct && (pct == 100 || pct - _lastReportedPct >= 3 || _lastReportedPct == 255)) {
            _lastReportedPct = pct;
            char buf[64];
            snprintf(buf, sizeof(buf), "Flashing firmware... %u%%", (unsigned)pct);
            reportProgress(pct, buf);
        }
    });
    ArduinoOTA.onEnd([this]() {
        reportProgress(100, "OTA complete! Rebooting...");
        delay(400);
    });
    ArduinoOTA.onError([this](ota_error_t error) {
        _inProgress = false;
        char buf[64];
        snprintf(buf, sizeof(buf), "ArduinoOTA error #%u", (unsigned)error);
        reportProgress(0, buf, true);
    });

    ArduinoOTA.begin();
    _arduinoOtaStarted = true;
    Serial.printf("[ota] Ready: v%s on partition '%s' (ArduinoOTA + HTTP OTA)\n",
                  FW_VERSION, getRunningPartitionName().c_str());
}

void OtaManager::setPassword(const String &password) {
    if (!password.isEmpty()) {
        ArduinoOTA.setPassword(password.c_str());
    }
}

void OtaManager::scheduleHttpOta(const String &url) {
    if (_inProgress) return;
    _pendingUrl = url;
    _pendingUrl.trim();
    _pendingOta = true;
}

void OtaManager::loop() {
    if (_arduinoOtaStarted) {
        ArduinoOTA.handle();
    }
    if (_pendingOta && !_inProgress) {
        _pendingOta = false;
        String target = _pendingUrl;
        _pendingUrl = "";
        if (!target.isEmpty()) {
            performHttpOta(target);
        }
    }
}

bool OtaManager::checkForUpdate(const String &otaUrl) {
    String checkUrl;
    bool isGithubApi = false;

    if (otaUrl.endsWith(".json")) {
        checkUrl = otaUrl;
    } else if (otaUrl.indexOf("github.com/") >= 0) {
        // Derive GitHub Releases API URL: https://api.github.com/repos/<owner>/<repo>/releases/latest
        int idx = otaUrl.indexOf("github.com/");
        String rest = otaUrl.substring(idx + 11);
        int s1 = rest.indexOf('/');
        int s2 = (s1 > 0) ? rest.indexOf('/', s1 + 1) : -1;
        if (s1 > 0 && s2 > s1) {
            String ownerRepo = rest.substring(0, s2);
            checkUrl = "https://api.github.com/repos/" + ownerRepo + "/releases/latest";
            isGithubApi = true;
        }
    }

    if (checkUrl.isEmpty()) {
        _latestVersion = FW_VERSION;
        _updateAvailable = false;
        _lastMessage = "Direct .bin URL configured (ready to flash)";
        return true;
    }

    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure tlsClient;
    bool isHttps = checkUrl.startsWith("https://");
    bool began = isHttps ? (tlsClient.setInsecure(), http.begin(tlsClient, checkUrl))
                         : http.begin(plainClient, checkUrl);
    if (!began) {
        _lastMessage = "Update check failed (HTTP init)";
        return false;
    }

    http.setTimeout(8000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.addHeader("User-Agent", "esp32-ha-display/" FW_VERSION);
    http.addHeader("Accept", "application/json");

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        char buf[64];
        snprintf(buf, sizeof(buf), isGithubApi && code == 404 ? "No GitHub release published yet (v%s)" : "Update check HTTP %d",
                 isGithubApi && code == 404 ? 0 : code);
        if (isGithubApi && code == 404) {
            _lastMessage = String("No GitHub release published yet (running v") + FW_VERSION + ")";
            _latestVersion = FW_VERSION;
            _updateAvailable = false;
            http.end();
            return true;
        }
        _lastMessage = buf;
        http.end();
        return false;
    }

    SpiRamAllocator alloc;
    JsonDocument filter(&alloc);
    filter["version"] = true;
    filter["url"] = true;
    filter["tag_name"] = true;
    filter["assets"][0]["name"] = true;
    filter["assets"][0]["browser_download_url"] = true;

    JsonDocument doc(&alloc);
    DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
    http.end();

    if (err) {
        _lastMessage = String("Manifest parse error: ") + err.c_str();
        return false;
    }

    String ver = isGithubApi ? String(doc["tag_name"] | "") : String(doc["version"] | "");
    ver.trim();
    if (ver.startsWith("v") || ver.startsWith("V")) ver = ver.substring(1);

    if (ver.isEmpty()) {
        _lastMessage = "No version field in manifest";
        return false;
    }

    _latestVersion = ver;
    _updateAvailable = (compareVersions(ver, FW_VERSION) > 0);

    if (isGithubApi) {
        for (JsonObjectConst a : doc["assets"].as<JsonArrayConst>()) {
            String nm = a["name"] | "";
            if (nm.endsWith(".bin")) {
                _resolvedBinUrl = a["browser_download_url"] | "";
                break;
            }
        }
    } else if (doc["url"].is<const char *>()) {
        _resolvedBinUrl = doc["url"].as<const char *>();
    }

    _lastMessage = _updateAvailable
                       ? ("Update available: v" + _latestVersion + " (installed v" + FW_VERSION + ")")
                       : ("Up to date (v" + String(FW_VERSION) + ")");
    Serial.printf("[ota] %s\n", _lastMessage.c_str());
    return true;
}

bool OtaManager::performHttpOta(const String &rawUrl) {
    if (_inProgress) return false;
    String url = rawUrl;
    url.trim();
    if (url.isEmpty()) {
        reportProgress(0, "OTA URL is empty", true);
        return false;
    }

    // If URL points to a JSON manifest, resolve its firmware .bin URL first
    if (url.endsWith(".json")) {
        _resolvedBinUrl = "";
        if (!checkForUpdate(url) || _resolvedBinUrl.isEmpty()) {
            reportProgress(0, "Could not resolve .bin URL from manifest", true);
            return false;
        }
        url = _resolvedBinUrl;
    }

    _inProgress = true;
    _lastReportedPct = 255;
    reportProgress(2, "Connecting to OTA server...");
    Serial.printf("[ota] Starting HTTP OTA from: %s\n", url.c_str());

    HTTPClient http;
    WiFiClient plainClient;
    WiFiClientSecure tlsClient;

    bool isHttps = url.startsWith("https://");
    bool began = isHttps ? (tlsClient.setInsecure(), http.begin(tlsClient, url))
                         : http.begin(plainClient, url);
    if (!began) {
        _inProgress = false;
        reportProgress(0, "OTA HTTP begin failed", true);
        return false;
    }

    http.setTimeout(20000);
    http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS);
    http.addHeader("User-Agent", "esp32-ha-display/" FW_VERSION);

    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        char buf[80];
        snprintf(buf, sizeof(buf), "OTA download failed (HTTP %d)", code);
        http.end();
        _inProgress = false;
        reportProgress(0, buf, true);
        Serial.println(buf);
        return false;
    }

    int contentLen = http.getSize();
    if (contentLen > 0 && contentLen < 65536) {
        http.end();
        _inProgress = false;
        reportProgress(0, "OTA file too small — check firmware URL", true);
        return false;
    }

    if (!Update.begin(contentLen > 0 ? (size_t)contentLen : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
        String err = String("Update.begin failed: ") + Update.errorString();
        http.end();
        _inProgress = false;
        reportProgress(0, err.c_str(), true);
        Serial.println(err);
        return false;
    }

    WiFiClient *stream = http.getStreamPtr();
    uint8_t *buf = (uint8_t *)malloc(4096);
    if (!buf) {
        Update.abort();
        http.end();
        _inProgress = false;
        reportProgress(0, "Out of memory for OTA buffer", true);
        return false;
    }

    size_t written = 0;
    unsigned long lastDataMs = millis();

    while (http.connected() || (stream && stream->available() > 0)) {
        int avail = stream ? stream->available() : 0;
        if (avail > 0) {
            int got = stream->readBytes(buf, min((size_t)avail, (size_t)4096));
            if (got > 0) {
                lastDataMs = millis();
                if (Update.write(buf, (size_t)got) != (size_t)got) {
                    String err = String("Flash write error: ") + Update.errorString();
                    free(buf);
                    Update.abort();
                    http.end();
                    _inProgress = false;
                    reportProgress(0, err.c_str(), true);
                    return false;
                }
                written += (size_t)got;

                uint8_t pct = (contentLen > 0) ? (uint8_t)min(99UL, (unsigned long)((written * 100ULL) / (size_t)contentLen)) : 50;
                if (pct != _lastReportedPct && (pct - _lastReportedPct >= 4 || _lastReportedPct == 255)) {
                    _lastReportedPct = pct;
                    char msg[64];
                    snprintf(msg, sizeof(msg), "Flashing firmware... %u%% (%u KB)",
                             (unsigned)pct, (unsigned)(written / 1024));
                    reportProgress(pct, msg);
                }
            }
        } else {
            if (contentLen > 0 && (int)written >= contentLen) break;
            if (millis() - lastDataMs > 12000) {
                free(buf);
                Update.abort();
                http.end();
                _inProgress = false;
                reportProgress(0, "OTA stream timed out", true);
                return false;
            }
            delay(2);
        }
        yield();
    }

    free(buf);
    http.end();

    if (!Update.end(true)) {
        String err = String("OTA verify failed: ") + Update.errorString();
        _inProgress = false;
        reportProgress(0, err.c_str(), true);
        Serial.println(err);
        return false;
    }

    reportProgress(100, "OTA Verified! Rebooting into new firmware...");
    Serial.printf("[ota] SUCCESS (%u bytes). Rebooting...\n", (unsigned)written);
    delay(800);
    ESP.restart();
    return true;
}

bool OtaManager::beginDirectUpload(size_t totalSize) {
    if (_inProgress) return false;
    _inProgress = true;
    _uploadTotal = totalSize;
    _uploadWritten = 0;
    _lastReportedPct = 255;

    if (!Update.begin(totalSize > 0 ? totalSize : UPDATE_SIZE_UNKNOWN, U_FLASH)) {
        String err = String("Upload OTA begin failed: ") + Update.errorString();
        _inProgress = false;
        reportProgress(0, err.c_str(), true);
        return false;
    }
    reportProgress(2, "Uploading firmware from browser...");
    return true;
}

bool OtaManager::writeDirectUpload(const uint8_t *data, size_t len) {
    if (!_inProgress || !data || len == 0) return false;
    if (Update.write(const_cast<uint8_t *>(data), len) != len) {
        abortDirectUpload(Update.errorString());
        return false;
    }
    _uploadWritten += len;
    uint8_t pct = (_uploadTotal > 0)
                      ? (uint8_t)min(99UL, (unsigned long)((_uploadWritten * 100ULL) / _uploadTotal))
                      : (uint8_t)min(95UL, (unsigned long)((_uploadWritten / 20480U) % 95U + 5U));
    if (pct != _lastReportedPct && (pct - _lastReportedPct >= 4 || _lastReportedPct == 255)) {
        _lastReportedPct = pct;
        char msg[64];
        snprintf(msg, sizeof(msg), "Flashing upload... %u KB", (unsigned)(_uploadWritten / 1024));
        reportProgress(pct, msg);
    }
    return true;
}

bool OtaManager::endDirectUpload() {
    if (!_inProgress) return false;
    if (!Update.end(true)) {
        abortDirectUpload(Update.errorString());
        return false;
    }
    reportProgress(100, "Upload OTA Verified! Rebooting...");
    _inProgress = false;
    return true;
}

void OtaManager::abortDirectUpload(const char *reason) {
    Update.abort();
    _inProgress = false;
    char buf[80];
    snprintf(buf, sizeof(buf), "Upload OTA failed: %s", reason ? reason : "aborted");
    reportProgress(0, buf, true);
}
