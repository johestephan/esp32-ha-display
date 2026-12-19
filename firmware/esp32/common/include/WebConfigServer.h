#pragma once

#include <Arduino.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <functional>
#include "AppConfig.h"
#include "HAClient.h"
#include "UniversalMeshNode.h"

struct WebCallbacks {
    std::function<void()> onWifiSaved;
    std::function<void()> onDeviceSaved;
    std::function<void()> onConnectionSaved;
    std::function<void()> onMeshSaved;
    std::function<bool()> onMeshSendNow;
    std::function<bool()> onMeshScanWijks;
    std::function<void(int pageIndex)> onPagesSaved;
    std::function<void()> onAutoFill;
    std::function<void(int pageIndex, int slot)> onTestTap;
    std::function<String()> getNetworkStatus;
    std::function<int()> getCurrentPage;
};

class WebConfigServer {
public:
    void begin(AppConfig *cfg, HAClient *ha, UniversalMeshNode *mesh, const WebCallbacks &cb);
    void setCaptivePortal(bool enabled, IPAddress apIp = IPAddress(192, 168, 4, 1));
    void loop();

private:
    WebServer _server{80};
    DNSServer _dns;
    bool _dnsRunning = false;
    AppConfig *_cfg = nullptr;
    HAClient *_ha = nullptr;
    UniversalMeshNode *_mesh = nullptr;
    WebCallbacks _cb;

    void handleRoot();
    void handleStatus();
    void handleWifiScan();
    void handleSaveWifi();
    void handleSaveDevice();
    void handleSaveConnection();
    void handleSaveMesh();
    void handleMeshSend();
    void handleMeshScan();
    void handleSavePages();
    void handleAutoFill();
    void handleTap();
    void handleReboot();
    void handleNotFound();
    void sendJson(const JsonDocument &doc, int code = 200);
};
