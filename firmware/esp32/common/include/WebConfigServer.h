#pragma once

#include <Arduino.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <functional>
#include "AppConfig.h"
#include "HAClient.h"
#include "UniversalMeshNode.h"
#include "OtaManager.h"

struct WebCallbacks {
    std::function<void()> onWifiSaved;
    std::function<void()> onDeviceSaved;
    std::function<void()> onConnectionSaved;
    std::function<void()> onForceResync;
    std::function<void()> onMeshSaved;
    std::function<bool()> onMeshSendNow;
    std::function<bool()> onMeshScanWijks;
    std::function<void(int pageIndex)> onPagesSaved;
    std::function<void()> onAutoFill;
    std::function<void(int pageIndex, int slot)> onTestTap;
    std::function<void()> onVoiceTest;
    std::function<void()> onAlarmSaved;
    std::function<void()> onAlarmOpenClock;
    std::function<void()> onAlarmTestRing;
    std::function<void()> onOtaSettingsSaved;
    std::function<void()> onPasswordChanged;
    std::function<void()> onConfigRestored;
    std::function<String()> getNetworkStatus;
    std::function<int()> getCurrentPage;
    std::function<String()> getVoiceSummary;
};

class WebConfigServer {
public:
    void begin(AppConfig *cfg, HAClient *ha, UniversalMeshNode *mesh, OtaManager *ota, const WebCallbacks &cb);
    void setCaptivePortal(bool enabled, IPAddress apIp = IPAddress(192, 168, 4, 1));
    void loop();

private:
    WebServer _server{80};
    DNSServer _dns;
    bool _dnsRunning = false;
    bool _uploadAuthed = false;
    bool _uploadOk = false;
    AppConfig *_cfg = nullptr;
    HAClient *_ha = nullptr;
    UniversalMeshNode *_mesh = nullptr;
    OtaManager *_ota = nullptr;
    WebCallbacks _cb;

    bool requireAuth();
    bool requireAuthOrToken();

    void handleRoot();
    void handleStatus();
    void handleWifiScan();
    void handleSaveWifi();
    void handleSaveDevice();
    void handleSaveConnection();
    void handleForceResync();
    void handleSaveMesh();
    void handleMeshSend();
    void handleMeshScan();
    void handleSavePages();
    void handleAutoFill();
    void handleTap();
    void handleVoiceTest();
    void handleSaveAlarm();
    void handleAlarmOpen();
    void handleAlarmTest();
    void handleSaveOtaSettings();
    void handleOtaCheck();
    void handleOtaTrigger();
    void handleOtaUploadChunk();
    void handleOtaUploadDone();
    void handleChangePassword();
    void handleConfigDownload();
    void handleConfigRestore();
    void handleReboot();
    void handleNotFound();
    void sendJson(const JsonDocument &doc, int code = 200);
};
