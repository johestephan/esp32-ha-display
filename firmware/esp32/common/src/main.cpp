#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <time.h>
#include <vector>
#include <algorithm>

#include "DisplayHardware.h"
#include "DashboardUI.h"
#include "AppConfig.h"
#include "HAClient.h"
#include "UniversalMeshNode.h"
#include "WebConfigServer.h"

#ifndef DISPLAY_BOARD_NAME
#define DISPLAY_BOARD_NAME "ESP32-HA-Display"
#endif

static constexpr const char *AP_SSID   = "HA-Display-Setup";
static constexpr const char *AP_PASS   = "hadisplay123";
static constexpr const char *MDNS_HOST = "ha-display";

static DisplayHardware hw;
static DashboardUI ui;
static AppConfig cfg;
static HAClient ha;
static UniversalMeshNode meshNode;
static WebConfigServer web;

static int currentPage = 0;
static bool apActive = false;
static bool wifiConnecting = false;
static bool haStarted = false;
static bool mdnsStarted = false;
static unsigned long wifiConnectStartMs = 0;
static unsigned long lastClockCheckMs = 0;
static unsigned long lastSettingsRefreshMs = 0;
static unsigned long lastActivityMs = 0;
static bool screenDimmed = false;
static char lastClockStr[10] = "--:--";

static std::vector<WifiScanItem> wifiScanList;

enum class KbTarget : uint8_t {
    NONE = 0,
    WIFI_SSID,
    WIFI_PASS,
    WIFI_PICKED_PASS,
    HA_URL,
    HA_TOKEN,
    UM_NAME,
    UM_MESH_CH,
    UM_SALT,
    UM_NETKEY
};
static KbTarget kbTarget = KbTarget::NONE;
static ScreenView kbReturnView = ScreenView::SETTINGS_MENU;
static ScreenView emergencyReturnView = ScreenView::DASHBOARD;
static String kbPickedSsid;

static const uint16_t UM_INTERVAL_STEPS[] = {15, 30, 60, 120, 300, 600};

static String getWebUrl() {
    if (WiFi.status() == WL_CONNECTED) {
        return "http://" + WiFi.localIP().toString();
    }
    return "http://" + WiFi.softAPIP().toString();
}

static uint8_t getActiveWifiChannel() {
    if (WiFi.status() == WL_CONNECTED) {
        uint8_t ch = (uint8_t)WiFi.channel();
        if (ch >= 1 && ch <= 13) return ch;
    }
    return constrain(cfg.umChannel, (uint8_t)1, (uint8_t)13);
}

static String getClockString() {
    struct tm tmNow;
    if (getLocalTime(&tmNow, 5)) {
        char buf[10];
        snprintf(buf, sizeof(buf), "%02d:%02d", tmNow.tm_hour, tmNow.tm_min);
        return String(buf);
    }
    return "--:--";
}

static uint8_t getHaStatusCode() {
    if (ha.isConnected()) return 2;
    if (WiFi.status() != WL_CONNECTED || cfg.haToken.isEmpty()) return 1;
    return 0;
}

static SettingsViewData buildSettingsData() {
    SettingsViewData d;
    d.wifiConnected  = (WiFi.status() == WL_CONNECTED);
    d.wifiConnecting = wifiConnecting;
    d.apActive       = apActive;
    d.wifiSsid       = cfg.wifiSsid;
    d.hasWifiPass    = !cfg.wifiPass.isEmpty();
    d.ipStr          = d.wifiConnected ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
    d.rssi           = d.wifiConnected ? WiFi.RSSI() : 0;
    d.wifiChannel    = getActiveWifiChannel();
    d.webUrl         = getWebUrl();

    d.haConnected    = ha.isConnected();
    d.haStatusMsg    = ha.statusMessage();
    d.haUrl          = cfg.haUrl;
    d.hasHaToken     = !cfg.haToken.isEmpty();
    d.haEntityCount  = (uint32_t)ha.states().size();

    d.mesh           = meshNode.getStatus();
    return d;
}

static void refreshHeader() {
    ConfigStore::ensureValidPages(cfg);
    if (currentPage < 0 || currentPage >= (int)cfg.pages.size()) {
        currentPage = 0;
    }
    String title = ConfigStore::sanitizeAscii(cfg.pages[currentPage].title, 18);
    char pStr[12];
    snprintf(pStr, sizeof(pStr), "%d/%d", currentPage + 1, (int)cfg.pages.size());
    String clk = getClockString();
    strncpy(lastClockStr, clk.c_str(), sizeof(lastClockStr) - 1);
    ui.setHeader(getHaStatusCode(), title.c_str(), pStr, clk.c_str(), hw.getBrightness());
}

static void redrawCurrentSettingsView() {
    SettingsViewData d = buildSettingsData();
    switch (ui.currentView()) {
        case ScreenView::SETTINGS_MENU:
            ui.drawSettingsMenu(d);
            break;
        case ScreenView::SETTINGS_WIFI:
            ui.drawSettingsWifi(d, wifiScanList, false);
            break;
        case ScreenView::SETTINGS_HA:
            ui.drawSettingsHA(d);
            break;
        case ScreenView::SETTINGS_UM:
            ui.drawSettingsUM(d);
            break;
        default:
            break;
    }
}

static void showEmergency112Alert(const char *fromMac, const char *text) {
    if (ui.currentView() != ScreenView::EMERGENCY_112) {
        emergencyReturnView = ui.currentView();
        if (emergencyReturnView == ScreenView::KEYBOARD) {
            emergencyReturnView = kbReturnView;
        }
    }
    // Always wake display to 100% brightness for 112 emergencies!
    screenDimmed = false;
    lastActivityMs = millis();
    hw.setBrightness(100);
    String clk = getClockString();
    ui.drawEmergency112(fromMac, text, clk.c_str());
}

static void refreshFullScreen(bool forceDashboard = false) {
    if (ui.currentView() == ScreenView::EMERGENCY_112) {
        return; // Never overwrite an active unacknowledged 112 emergency alert
    }
    if (!forceDashboard && ui.currentView() != ScreenView::DASHBOARD && ui.currentView() != ScreenView::SETUP) {
        redrawCurrentSettingsView();
        return;
    }

    refreshHeader();
    String url = getWebUrl();

    if (WiFi.status() != WL_CONNECTED) {
        ui.drawSetupScreen(true, AP_SSID, AP_PASS, url.c_str(), cfg.haUrl.c_str());
        ui.setToast(wifiConnecting ? "Connecting to Wi-Fi..." : "Join Setup Wi-Fi or tap Settings gear",
                    DashboardUI::COL_WARN, url.c_str());
        return;
    }

    if (cfg.haToken.isEmpty()) {
        ui.drawSetupScreen(false, AP_SSID, AP_PASS, url.c_str(), cfg.haUrl.c_str());
        ui.setToast("Open Web Configurator or tap Settings gear", DashboardUI::COL_CYAN, url.c_str());
        return;
    }

    ConfigStore::ensureValidPages(cfg);
    if (currentPage < 0 || currentPage >= (int)cfg.pages.size()) {
        currentPage = 0;
    }

    ui.clearTiles();
    const auto &tiles = cfg.pages[currentPage].tiles;
    for (uint8_t slot = 0; slot < DashboardUI::TILE_COUNT; slot++) {
        TileView tv;
        if (slot < tiles.size() && !tiles[slot].entityId.isEmpty()) {
            ha.formatTile(tiles[slot], tv);
        }
        ui.setTile(slot, tv);
    }

    if (ha.isConnected()) {
        char msg[64];
        snprintf(msg, sizeof(msg), "HA Connected (%u entities)%s",
                 (unsigned)ha.states().size(),
                 meshNode.isEnabled() ? " | Mesh ON" : "");
        ui.setToast(msg, DashboardUI::COL_OK, url.c_str());
    } else {
        String msg = "HA: " + ha.statusMessage();
        ui.setToast(msg.c_str(), DashboardUI::COL_WARN, url.c_str());
    }
}

static void refreshEntityOnScreen(const String &entityId) {
    if (ui.currentView() != ScreenView::DASHBOARD || cfg.haToken.isEmpty()) return;
    if (currentPage < 0 || currentPage >= (int)cfg.pages.size()) return;

    const auto &tiles = cfg.pages[currentPage].tiles;
    for (uint8_t slot = 0; slot < tiles.size() && slot < DashboardUI::TILE_COUNT; slot++) {
        if (tiles[slot].entityId == entityId) {
            TileView tv;
            ha.formatTile(tiles[slot], tv);
            ui.setTile(slot, tv);
        }
    }
}

static void startAPMode() {
    if (apActive) return;
    WiFi.mode(cfg.wifiSsid.isEmpty() ? WIFI_AP : WIFI_AP_STA);
    WiFi.softAP(AP_SSID, AP_PASS, constrain(cfg.umChannel, (uint8_t)1, (uint8_t)13));
    apActive = true;
    web.setCaptivePortal(true, WiFi.softAPIP());
    Serial.printf("[wifi] AP started: SSID='%s' PASS='%s' IP=%s ch=%u\n",
                  AP_SSID, AP_PASS, WiFi.softAPIP().toString().c_str(), (unsigned)cfg.umChannel);
    refreshFullScreen();
}

static void startWifiConnection() {
    ha.disconnect();
    haStarted = false;

    if (cfg.wifiSsid.isEmpty()) {
        wifiConnecting = false;
        startAPMode();
        return;
    }

    Serial.printf("[wifi] Connecting to SSID '%s'...\n", cfg.wifiSsid.c_str());
    WiFi.mode(apActive ? WIFI_AP_STA : WIFI_STA);
    WiFi.setHostname(MDNS_HOST);
    WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPass.c_str());
    wifiConnecting = true;
    wifiConnectStartMs = millis();
    ui.setToast(("Connecting to " + cfg.wifiSsid + "...").c_str(), DashboardUI::COL_WARN);
}

static void onWifiConnected() {
    wifiConnecting = false;
    uint8_t ch = (uint8_t)WiFi.channel();
    Serial.printf("[wifi] Connected! IP=%s ch=%u RSSI=%d dBm\n",
                  WiFi.localIP().toString().c_str(), (unsigned)ch, WiFi.RSSI());

    if (apActive) {
        web.setCaptivePortal(false);
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_STA);
        apActive = false;
    }

    if (!mdnsStarted) {
        if (MDNS.begin(MDNS_HOST)) {
            MDNS.addService("http", "tcp", 80);
            mdnsStarted = true;
            Serial.printf("[mdns] http://%s.local\n", MDNS_HOST);
        }
    }

    configTzTime(cfg.tzPosix.c_str(), "pool.ntp.org", "time.nist.gov");

    // Keep UniversalMesh synced to the active Wi-Fi channel so both coexist smoothly
    meshNode.syncWifiChannel(ch);

    if (!cfg.haToken.isEmpty()) {
        ha.connect(cfg.haUrl, cfg.haToken);
        haStarted = true;
    }
    refreshFullScreen();
}

static void performWifiScan() {
    SettingsViewData d = buildSettingsData();
    ui.drawSettingsWifi(d, wifiScanList, true);
    ui.setToast("Scanning Wi-Fi networks...", DashboardUI::COL_WARN, getWebUrl().c_str());

    int n = WiFi.scanNetworks();
    wifiScanList.clear();
    for (int i = 0; i < n; i++) {
        String s = WiFi.SSID(i);
        if (s.isEmpty()) continue;
        // Deduplicate keeping strongest RSSI
        bool found = false;
        for (auto &item : wifiScanList) {
            if (item.ssid == s) {
                if (WiFi.RSSI(i) > item.rssi) item.rssi = WiFi.RSSI(i);
                found = true;
                break;
            }
        }
        if (!found) {
            WifiScanItem it;
            it.ssid = s;
            it.rssi = WiFi.RSSI(i);
            wifiScanList.push_back(it);
        }
    }
    WiFi.scanDelete();

    std::sort(wifiScanList.begin(), wifiScanList.end(),
              [](const WifiScanItem &a, const WifiScanItem &b) { return a.rssi > b.rssi; });

    char msg[48];
    snprintf(msg, sizeof(msg), "Found %u Wi-Fi networks", (unsigned)wifiScanList.size());
    ui.setToast(msg, DashboardUI::COL_OK, getWebUrl().c_str());
    d = buildSettingsData();
    ui.drawSettingsWifi(d, wifiScanList, false);
}

static void handleTileTap(int pageIdx, int slot) {
    if (pageIdx < 0 || pageIdx >= (int)cfg.pages.size()) return;
    const auto &tiles = cfg.pages[pageIdx].tiles;
    if (slot < 0 || slot >= (int)tiles.size() || tiles[slot].entityId.isEmpty()) return;

    if (pageIdx == currentPage && ui.currentView() == ScreenView::DASHBOARD) {
        ui.drawTile((uint8_t)slot, true);
    }

    String toastMsg;
    uint16_t toastCol = DashboardUI::COL_CYAN;
    ha.triggerTileTap(tiles[slot], toastMsg, toastCol);
    if (!toastMsg.isEmpty()) {
        ui.setToast(toastMsg.c_str(), toastCol, getWebUrl().c_str());
    }

    if (pageIdx == currentPage && ui.currentView() == ScreenView::DASHBOARD) {
        delay(80);
        ui.drawTile((uint8_t)slot, false);
    }
}

static void applyKeyboardSave() {
    String val = ui.keyboardText();
    val.trim();

    switch (kbTarget) {
        case KbTarget::WIFI_SSID:
            if (!val.isEmpty()) {
                cfg.wifiSsid = val;
                ConfigStore::save(cfg);
                ui.setToast("SSID saved! Tap Reconnect to connect", DashboardUI::COL_OK, getWebUrl().c_str());
            }
            break;

        case KbTarget::WIFI_PASS:
            cfg.wifiPass = ui.keyboardText(); // preserve leading/trailing spaces if any in passwords
            ConfigStore::save(cfg);
            startWifiConnection();
            break;

        case KbTarget::WIFI_PICKED_PASS:
            cfg.wifiSsid = kbPickedSsid;
            cfg.wifiPass = ui.keyboardText();
            ConfigStore::save(cfg);
            startWifiConnection();
            break;

        case KbTarget::HA_URL:
            if (!val.isEmpty()) {
                while (val.endsWith("/")) val.remove(val.length() - 1);
                cfg.haUrl = val;
                ConfigStore::save(cfg);
                if (WiFi.status() == WL_CONNECTED && !cfg.haToken.isEmpty()) {
                    ha.connect(cfg.haUrl, cfg.haToken);
                    haStarted = true;
                }
                ui.setToast("HA URL updated", DashboardUI::COL_OK, getWebUrl().c_str());
            }
            break;

        case KbTarget::HA_TOKEN:
            if (!val.isEmpty()) {
                cfg.haToken = val;
                ConfigStore::save(cfg);
                if (WiFi.status() == WL_CONNECTED) {
                    ha.connect(cfg.haUrl, cfg.haToken);
                    haStarted = true;
                }
                ui.setToast("HA Token saved, connecting...", DashboardUI::COL_OK, getWebUrl().c_str());
            }
            break;

        case KbTarget::UM_NAME:
            if (!val.isEmpty()) {
                cfg.umNodeName = val.substring(0, 22);
                ConfigStore::save(cfg);
                meshNode.applyConfig(cfg, getActiveWifiChannel());
                ui.setToast("UniversalMesh Node Name updated", DashboardUI::COL_OK, getWebUrl().c_str());
            }
            break;

        case KbTarget::UM_MESH_CH:
            cfg.umMeshChannel = val.isEmpty() ? String("1") : val.substring(0, 22);
            ConfigStore::save(cfg);
            meshNode.applyConfig(cfg, getActiveWifiChannel());
            ui.setToast(("Mesh Channel set to: " + cfg.umMeshChannel).c_str(), DashboardUI::COL_OK, getWebUrl().c_str());
            break;

        case KbTarget::UM_SALT:
            cfg.umSalt = val.substring(0, 31);
            ConfigStore::save(cfg);
            meshNode.applyConfig(cfg, getActiveWifiChannel());
            ui.setToast(cfg.umSalt.isEmpty() ? "Mesh Salt cleared" : "Mesh Salt saved", DashboardUI::COL_OK, getWebUrl().c_str());
            break;

        case KbTarget::UM_NETKEY:
            cfg.umNetworkKey = val.substring(0, 32);
            ConfigStore::save(cfg);
            meshNode.applyConfig(cfg, getActiveWifiChannel());
            ui.setToast(cfg.umNetworkKey.isEmpty() ? "Mesh Network Key cleared" : "Mesh Network Key saved",
                        DashboardUI::COL_OK, getWebUrl().c_str());
            break;

        default:
            break;
    }

    kbTarget = KbTarget::NONE;
    SettingsViewData d = buildSettingsData();
    switch (kbReturnView) {
        case ScreenView::SETTINGS_WIFI: ui.drawSettingsWifi(d, wifiScanList, false); break;
        case ScreenView::SETTINGS_HA:   ui.drawSettingsHA(d); break;
        case ScreenView::SETTINGS_UM:   ui.drawSettingsUM(d); break;
        default:                        ui.drawSettingsMenu(d); break;
    }
}

static void handleTouch(int16_t x, int16_t y) {
    lastActivityMs = millis();

    if (screenDimmed) {
        screenDimmed = false;
        hw.setBrightness(cfg.brightness);
        ui.setToast("Screen awake", DashboardUI::COL_CYAN, getWebUrl().c_str());
        return;
    }

    HitResult hit = ui.hitTest(x, y);
    switch (hit.area) {
        // --- Dashboard / Header controls ---
        case HitArea::OPEN_SETTINGS: {
            ui.drawHeader(3);
            delay(60);
            SettingsViewData d = buildSettingsData();
            ui.drawSettingsMenu(d);
            ui.setToast("Settings: Wi-Fi | Home Assistant | UniversalMesh",
                        DashboardUI::COL_CYAN, getWebUrl().c_str());
            break;
        }
        case HitArea::SETTINGS_BACK: {
            if (ui.currentView() == ScreenView::SETTINGS_MENU) {
                refreshFullScreen(true);
            } else {
                SettingsViewData d = buildSettingsData();
                ui.drawSettingsMenu(d);
            }
            break;
        }
        case HitArea::BRIGHTNESS: {
            ui.drawHeader(2);
            if (cfg.brightness > 80)      cfg.brightness = 60;
            else if (cfg.brightness > 40) cfg.brightness = 25;
            else                          cfg.brightness = 100;
            hw.setBrightness(cfg.brightness);
            ConfigStore::save(cfg);
            char msg[32];
            snprintf(msg, sizeof(msg), "Brightness: %u%%", cfg.brightness);
            ui.setToast(msg, DashboardUI::COL_WARN, getWebUrl().c_str());
            delay(80);
            refreshHeader();
            break;
        }
        case HitArea::NAV_PREV: {
            ui.drawHeader(-1);
            if (cfg.pages.size() > 1) {
                currentPage = (currentPage - 1 + (int)cfg.pages.size()) % (int)cfg.pages.size();
                delay(70);
                refreshFullScreen(true);
            } else {
                ui.setToast("Only 1 page configured", DashboardUI::COL_TEXT_MUTED, getWebUrl().c_str());
                delay(70);
                ui.drawHeader(0);
            }
            break;
        }
        case HitArea::NAV_NEXT: {
            ui.drawHeader(1);
            if (cfg.pages.size() > 1) {
                currentPage = (currentPage + 1) % (int)cfg.pages.size();
                delay(70);
                refreshFullScreen(true);
            } else {
                ui.setToast("Only 1 page configured", DashboardUI::COL_TEXT_MUTED, getWebUrl().c_str());
                delay(70);
                ui.drawHeader(0);
            }
            break;
        }
        case HitArea::TILE:
            handleTileTap(currentPage, hit.index);
            break;

        case HitArea::SETUP_TAP:
            refreshFullScreen(true);
            break;

        // --- Settings Main Menu ---
        case HitArea::MENU_WIFI: {
            SettingsViewData d = buildSettingsData();
            ui.drawSettingsWifi(d, wifiScanList, false);
            break;
        }
        case HitArea::MENU_HA: {
            SettingsViewData d = buildSettingsData();
            ui.drawSettingsHA(d);
            break;
        }
        case HitArea::MENU_UM: {
            SettingsViewData d = buildSettingsData();
            ui.drawSettingsUM(d);
            break;
        }

        // --- Subsetting 1: Set Wi-Fi ---
        case HitArea::WIFI_EDIT_SSID:
            kbTarget = KbTarget::WIFI_SSID;
            kbReturnView = ScreenView::SETTINGS_WIFI;
            ui.openKeyboard("Edit Wi-Fi SSID", cfg.wifiSsid, false);
            break;

        case HitArea::WIFI_EDIT_PASS:
            kbTarget = KbTarget::WIFI_PASS;
            kbReturnView = ScreenView::SETTINGS_WIFI;
            ui.openKeyboard("Edit Wi-Fi Password", "", true);
            break;

        case HitArea::WIFI_SCAN:
            performWifiScan();
            break;

        case HitArea::WIFI_PICK_NET:
            if (hit.index >= 0 && hit.index < (int8_t)wifiScanList.size()) {
                kbPickedSsid = wifiScanList[hit.index].ssid;
                kbTarget = KbTarget::WIFI_PICKED_PASS;
                kbReturnView = ScreenView::SETTINGS_WIFI;
                String prompt = "Password: " + ConfigStore::sanitizeAscii(kbPickedSsid, 20);
                ui.openKeyboard(prompt.c_str(), "", true);
            }
            break;

        case HitArea::WIFI_RECONNECT:
            startWifiConnection();
            redrawCurrentSettingsView();
            break;

        case HitArea::WIFI_START_AP:
            startAPMode();
            ui.setToast("Setup AP started: HA-Display-Setup", DashboardUI::COL_WARN, "http://192.168.4.1");
            redrawCurrentSettingsView();
            break;

        // --- Subsetting 2: Set Home Assistant ---
        case HitArea::HA_EDIT_URL:
            kbTarget = KbTarget::HA_URL;
            kbReturnView = ScreenView::SETTINGS_HA;
            ui.openKeyboard("Edit Home Assistant URL", cfg.haUrl, false);
            break;

        case HitArea::HA_EDIT_TOKEN:
            kbTarget = KbTarget::HA_TOKEN;
            kbReturnView = ScreenView::SETTINGS_HA;
            ui.openKeyboard("Edit HA Access Token", "", true);
            break;

        case HitArea::HA_RECONNECT:
            if (WiFi.status() == WL_CONNECTED && !cfg.haToken.isEmpty()) {
                ha.connect(cfg.haUrl, cfg.haToken);
                haStarted = true;
                ui.setToast("Reconnecting to Home Assistant...", DashboardUI::COL_WARN, getWebUrl().c_str());
            } else {
                ui.setToast("Connect Wi-Fi & set HA token first", DashboardUI::COL_ERR, getWebUrl().c_str());
            }
            redrawCurrentSettingsView();
            break;

        case HitArea::HA_AUTOFILL:
            if (ha.isConnected() && !ha.states().empty()) {
                ha.autoPopulatePages(cfg.pages);
                currentPage = 0;
                ConfigStore::save(cfg);
                ui.setToast("Auto-filled 4x2 tiles from Home Assistant!", DashboardUI::COL_OK, getWebUrl().c_str());
                refreshFullScreen(true);
            } else {
                ui.setToast("Connect to Home Assistant first!", DashboardUI::COL_WARN, getWebUrl().c_str());
            }
            break;

        case HitArea::HA_GO_DASH:
            refreshFullScreen(true);
            break;

        // --- Subsetting 3: Set UniversalMesh ---
        case HitArea::UM_TOGGLE: {
            cfg.umEnabled = !cfg.umEnabled;
            ConfigStore::save(cfg);
            meshNode.applyConfig(cfg, getActiveWifiChannel());
            ui.setToast(cfg.umEnabled ? "UniversalMesh Sensor Node: ENABLED" : "UniversalMesh Sensor Node: DISABLED",
                        cfg.umEnabled ? DashboardUI::COL_OK : DashboardUI::COL_WARN,
                        getWebUrl().c_str());
            redrawCurrentSettingsView();
            break;
        }
        case HitArea::UM_EDIT_NAME:
            kbTarget = KbTarget::UM_NAME;
            kbReturnView = ScreenView::SETTINGS_UM;
            ui.openKeyboard("UniversalMesh Node Name", cfg.umNodeName, false);
            break;

        case HitArea::UM_EDIT_MESH_CH:
            kbTarget = KbTarget::UM_MESH_CH;
            kbReturnView = ScreenView::SETTINGS_UM;
            ui.openKeyboard("Mesh Channel (1=Public or custom)", cfg.umMeshChannel, false);
            break;

        case HitArea::UM_EDIT_SALT:
            kbTarget = KbTarget::UM_SALT;
            kbReturnView = ScreenView::SETTINGS_UM;
            ui.openKeyboard("Encryption Salt (empty=clear)", "", true);
            break;

        case HitArea::UM_EDIT_NETKEY:
            kbTarget = KbTarget::UM_NETKEY;
            kbReturnView = ScreenView::SETTINGS_UM;
            ui.openKeyboard("Network Key (empty=clear)", "", true);
            break;

        case HitArea::UM_INT_DEC:
        case HitArea::UM_INT_INC: {
            int nSteps = (int)(sizeof(UM_INTERVAL_STEPS) / sizeof(UM_INTERVAL_STEPS[0]));
            int cur = 2;
            for (int i = 0; i < nSteps; i++) {
                if (cfg.umTelemetrySec <= UM_INTERVAL_STEPS[i]) { cur = i; break; }
            }
            cur += (hit.area == HitArea::UM_INT_INC) ? 1 : -1;
            cur = constrain(cur, 0, nSteps - 1);
            cfg.umTelemetrySec = UM_INTERVAL_STEPS[cur];
            ConfigStore::save(cfg);
            meshNode.applyConfig(cfg, getActiveWifiChannel());
            redrawCurrentSettingsView();
            break;
        }
        case HitArea::UM_CH_DEC:
        case HitArea::UM_CH_INC: {
            int ch = (int)cfg.umChannel + ((hit.area == HitArea::UM_CH_INC) ? 1 : -1);
            if (ch < 1) ch = 13;
            if (ch > 13) ch = 1;
            cfg.umChannel = (uint8_t)ch;
            ConfigStore::save(cfg);
            meshNode.applyConfig(cfg, getActiveWifiChannel());
            redrawCurrentSettingsView();
            break;
        }
        case HitArea::UM_SCAN_WIJKS:
            if (meshNode.isEnabled()) {
                meshNode.scanAndRegister();
                ui.setToast("UniversalMesh: Scanning local Wijks...", DashboardUI::COL_CYAN, getWebUrl().c_str());
                redrawCurrentSettingsView();
            } else {
                ui.setToast("Enable UniversalMesh first", DashboardUI::COL_WARN, getWebUrl().c_str());
            }
            break;

        case HitArea::UM_SEND_NOW:
            if (meshNode.isEnabled()) {
                bool ok = meshNode.sendTelemetryNow(cfg.brightness, ha.isConnected());
                ui.setToast(ok ? "UniversalMesh sensor packet ACK!" : "UniversalMesh sensor packet sent (no coord ACK)",
                            ok ? DashboardUI::COL_OK : DashboardUI::COL_WARN,
                            getWebUrl().c_str());
                redrawCurrentSettingsView();
            } else {
                ui.setToast("Enable UniversalMesh first", DashboardUI::COL_WARN, getWebUrl().c_str());
            }
            break;

        // --- On-screen Keyboard ---
        case HitArea::KB_KEY:
            ui.keyboardAppend(hit.keyChar);
            break;
        case HitArea::KB_SPACE:
            ui.keyboardAppend(' ');
            break;
        case HitArea::KB_BKSP:
            ui.keyboardBackspace();
            break;
        case HitArea::KB_CLEAR:
            ui.keyboardClear();
            break;
        case HitArea::KB_SHIFT:
            ui.keyboardToggleShift();
            break;
        case HitArea::KB_SYM:
            ui.keyboardToggleSymbols();
            break;
        case HitArea::KB_CANCEL: {
            kbTarget = KbTarget::NONE;
            SettingsViewData d = buildSettingsData();
            switch (kbReturnView) {
                case ScreenView::SETTINGS_WIFI: ui.drawSettingsWifi(d, wifiScanList, false); break;
                case ScreenView::SETTINGS_HA:   ui.drawSettingsHA(d); break;
                case ScreenView::SETTINGS_UM:   ui.drawSettingsUM(d); break;
                default:                        ui.drawSettingsMenu(d); break;
            }
            break;
        }
        case HitArea::KB_SAVE:
            applyKeyboardSave();
            break;

        // --- Full-screen 112 Emergency Acknowledge / Dismiss ---
        case HitArea::EMERGENCY_DISMISS: {
            ui.clearEmergencyView();
            hw.setBrightness(cfg.brightness);
            SettingsViewData d = buildSettingsData();
            switch (emergencyReturnView) {
                case ScreenView::SETTINGS_MENU: ui.drawSettingsMenu(d); break;
                case ScreenView::SETTINGS_WIFI: ui.drawSettingsWifi(d, wifiScanList, false); break;
                case ScreenView::SETTINGS_HA:   ui.drawSettingsHA(d); break;
                case ScreenView::SETTINGS_UM:   ui.drawSettingsUM(d); break;
                default:                        refreshFullScreen(true); break;
            }
            ui.setToast("112 Emergency alert acknowledged", DashboardUI::COL_WARN, getWebUrl().c_str());
            break;
        }

        default:
            break;
    }
}

static void pollSerialCli() {
    static String line;
    while (Serial.available()) {
        char c = (char)Serial.read();
        if (c == '\r') continue;
        if (c == '\n') {
            line.trim();
            if (line.equalsIgnoreCase("HELP")) {
                Serial.println("Commands: STATUS | WIFI ssid|pass | HA url|token | MESH ON|OFF|SEND|SCAN|TEST112 msg | BRI 0..100 | REBOOT");
            } else if (line.equalsIgnoreCase("STATUS")) {
                MeshStatusSnapshot ms = meshNode.getStatus();
                Serial.printf("WiFi: %s (IP: %s) | AP: %s | HA: %s (%u ent) | Mesh: %s (ch=%u reg=%d TX=%u RX=%u %.1fC) | Bri: %u%% | Heap: %u | PSRAM: %u\n",
                              WiFi.status() == WL_CONNECTED ? cfg.wifiSsid.c_str() : "disconnected",
                              getWebUrl().c_str(),
                              apActive ? "ON" : "OFF",
                              ha.statusMessage().c_str(),
                              (unsigned)ha.states().size(),
                              ms.enabled ? "ON" : "OFF",
                              (unsigned)ms.channel,
                              ms.registered ? 1 : 0,
                              (unsigned)ms.txPackets,
                              (unsigned)ms.rxPackets,
                              ms.cpuTempC,
                              cfg.brightness,
                              (unsigned)ESP.getFreeHeap(),
                              (unsigned)ESP.getFreePsram());
            } else if (line.startsWith("WIFI ")) {
                String arg = line.substring(5);
                int sep = arg.indexOf('|');
                if (sep > 0) {
                    cfg.wifiSsid = arg.substring(0, sep);
                    cfg.wifiPass = arg.substring(sep + 1);
                    cfg.wifiSsid.trim();
                    ConfigStore::save(cfg);
                    Serial.printf("[cli] Saved Wi-Fi '%s', connecting...\n", cfg.wifiSsid.c_str());
                    startWifiConnection();
                } else {
                    Serial.println("[cli] Usage: WIFI ssid|password");
                }
            } else if (line.startsWith("HA ")) {
                String arg = line.substring(3);
                int sep = arg.indexOf('|');
                if (sep > 0) {
                    cfg.haUrl = arg.substring(0, sep);
                    cfg.haToken = arg.substring(sep + 1);
                    cfg.haUrl.trim();
                    cfg.haToken.trim();
                    ConfigStore::save(cfg);
                    Serial.printf("[cli] Saved HA '%s', connecting...\n", cfg.haUrl.c_str());
                    if (WiFi.status() == WL_CONNECTED) {
                        ha.connect(cfg.haUrl, cfg.haToken);
                        haStarted = true;
                    }
                    refreshFullScreen();
                } else {
                    Serial.println("[cli] Usage: HA http://ip:8123|long_lived_token");
                }
            } else if (line.equalsIgnoreCase("MESH ON")) {
                cfg.umEnabled = true;
                ConfigStore::save(cfg);
                meshNode.applyConfig(cfg, getActiveWifiChannel());
                redrawCurrentSettingsView();
            } else if (line.equalsIgnoreCase("MESH OFF")) {
                cfg.umEnabled = false;
                ConfigStore::save(cfg);
                meshNode.applyConfig(cfg, getActiveWifiChannel());
                redrawCurrentSettingsView();
            } else if (line.equalsIgnoreCase("MESH SEND")) {
                meshNode.sendTelemetryNow(cfg.brightness, ha.isConnected());
            } else if (line.equalsIgnoreCase("MESH SCAN")) {
                meshNode.scanAndRegister();
            } else if (line.startsWith("MESH TEST112")) {
                String msg = line.substring(12);
                msg.trim();
                if (msg.isEmpty()) msg = "Test 112 Emergency Alert from Serial CLI";
                showEmergency112Alert("LOCAL-TEST", msg.c_str());
            } else if (line.startsWith("BRI ")) {
                int v = constrain(line.substring(4).toInt(), 0, 100);
                cfg.brightness = (uint8_t)v;
                hw.setBrightness(cfg.brightness);
                ConfigStore::save(cfg);
                Serial.printf("[cli] Brightness set to %d%%\n", v);
            } else if (line.equalsIgnoreCase("REBOOT")) {
                ESP.restart();
            }
            line = "";
        } else if (line.length() < 320) {
            line += c;
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(250);
    Serial.printf("\n=== %s — Home Assistant Dashboard + UniversalMesh ===\n", DISPLAY_BOARD_NAME);
    Serial.printf("[sys] PSRAM: %u bytes free, Heap: %u bytes free\n",
                  (unsigned)ESP.getFreePsram(), (unsigned)ESP.getFreeHeap());

    ConfigStore::begin();
    ConfigStore::load(cfg);

    hw.setBrightness(cfg.brightness);
    hw.begin();
    hw.setBrightness(cfg.brightness);

    ui.begin(&hw.gfx);
    lastActivityMs = millis();

    // UniversalMesh incoming callback (Channel 112 ALWAYS preempts as full-screen Emergency Alert!)
    meshNode.setIncomingCallback([](bool is112, const char *fromMac, const char *ch, const char *text) {
        if (is112) {
            showEmergency112Alert(fromMac, text);
            return;
        }
        char banner[88];
        snprintf(banner, sizeof(banner), "Mesh[%s]: %s", ch, text);
        ui.setToast(banner, DashboardUI::COL_PURPLE, getWebUrl().c_str());
    });

    // Home Assistant callbacks
    ha.setCallbacks(
        [](bool connected, const char *msg) {
            refreshHeader();
            ui.setToast(connected ? "HA Connected!" : (String("HA: ") + msg).c_str(),
                        connected ? DashboardUI::COL_OK : DashboardUI::COL_WARN,
                        getWebUrl().c_str());
            if (ui.currentView() == ScreenView::SETTINGS_HA || ui.currentView() == ScreenView::SETTINGS_MENU) {
                redrawCurrentSettingsView();
            }
        },
        []() {
            if (cfg.pages.size() == 1 && cfg.pages[0].tiles.empty()) {
                ha.autoPopulatePages(cfg.pages);
                ConfigStore::save(cfg);
            }
            refreshFullScreen();
        },
        [](const String &entityId) {
            refreshEntityOnScreen(entityId);
        }
    );

    // Web Configurator callbacks
    WebCallbacks wcb;
    wcb.onWifiSaved = []() {
        startWifiConnection();
    };
    wcb.onDeviceSaved = []() {
        screenDimmed = false;
        lastActivityMs = millis();
        hw.setBrightness(cfg.brightness);
        configTzTime(cfg.tzPosix.c_str(), "pool.ntp.org", "time.nist.gov");
        refreshHeader();
        ui.setToast("Display settings applied", DashboardUI::COL_OK, getWebUrl().c_str());
    };
    wcb.onConnectionSaved = []() {
        if (WiFi.status() == WL_CONNECTED) {
            ha.connect(cfg.haUrl, cfg.haToken);
            haStarted = true;
        }
        refreshFullScreen();
    };
    wcb.onMeshSaved = []() {
        meshNode.applyConfig(cfg, getActiveWifiChannel());
        ui.setToast(cfg.umEnabled ? "UniversalMesh updated (ON)" : "UniversalMesh disabled",
                    cfg.umEnabled ? DashboardUI::COL_OK : DashboardUI::COL_WARN,
                    getWebUrl().c_str());
        if (ui.currentView() == ScreenView::SETTINGS_UM || ui.currentView() == ScreenView::SETTINGS_MENU) {
            redrawCurrentSettingsView();
        }
    };
    wcb.onMeshSendNow = []() {
        return meshNode.sendTelemetryNow(cfg.brightness, ha.isConnected());
    };
    wcb.onMeshScanWijks = []() {
        return meshNode.scanAndRegister();
    };
    wcb.onPagesSaved = [](int pageIndex) {
        if (pageIndex >= 0 && pageIndex < (int)cfg.pages.size()) {
            currentPage = pageIndex;
        }
        refreshFullScreen(true);
    };
    wcb.onAutoFill = []() {
        ha.autoPopulatePages(cfg.pages);
        currentPage = 0;
        ConfigStore::save(cfg);
        refreshFullScreen(true);
    };
    wcb.onTestTap = [](int pageIndex, int slot) {
        if (pageIndex >= 0 && pageIndex < (int)cfg.pages.size()) {
            currentPage = pageIndex;
        }
        handleTileTap(currentPage, slot);
    };
    wcb.getNetworkStatus = []() -> String {
        if (WiFi.status() == WL_CONNECTED) {
            return cfg.wifiSsid + " (" + WiFi.localIP().toString() + ")";
        }
        return String("AP: ") + AP_SSID + " (192.168.4.1)";
    };
    wcb.getCurrentPage = []() { return currentPage; };

    // 1. Start Wi-Fi / AP first (initializes lwIP & radio)
    startWifiConnection();

    // 2. Start HTTP Configurator
    web.begin(&cfg, &ha, &meshNode, wcb);
    if (apActive) {
        web.setCaptivePortal(true, WiFi.softAPIP());
    }

    // 3. Start UniversalMesh Sensor Node (enabled by default!)
    meshNode.applyConfig(cfg, getActiveWifiChannel());

    refreshFullScreen(true);
}

void loop() {
    static bool wasPressed = false;
    static unsigned long lastTapMs = 0;
    static bool prevWifiConnected = false;

    pollSerialCli();
    web.loop();
    meshNode.loop(cfg.brightness, ha.isConnected());

    bool wifiNow = (WiFi.status() == WL_CONNECTED);
    if (wifiNow && !prevWifiConnected) {
        onWifiConnected();
    } else if (!wifiNow && prevWifiConnected) {
        Serial.println("[wifi] Connection lost");
        ha.disconnect();
        haStarted = false;
        refreshHeader();
        ui.setToast("Wi-Fi disconnected, reconnecting...", DashboardUI::COL_ERR);
    }
    prevWifiConnected = wifiNow;

    if (wifiConnecting && !wifiNow && (millis() - wifiConnectStartMs > 18000)) {
        wifiConnecting = false;
        Serial.println("[wifi] STA timeout - enabling fallback AP");
        startAPMode();
    }

    if (wifiNow && haStarted) {
        ha.loop();
    }

    // Update NTP clock in header when minute changes
    if (millis() - lastClockCheckMs >= 5000) {
        lastClockCheckMs = millis();
        String clk = getClockString();
        if (clk != lastClockStr) {
            refreshHeader();
        }
    }

    // Live-refresh UniversalMesh stats while viewing the UniversalMesh settings page
    if (ui.currentView() == ScreenView::SETTINGS_UM && millis() - lastSettingsRefreshMs >= 3000) {
        lastSettingsRefreshMs = millis();
        redrawCurrentSettingsView();
    }

    // Auto-dim check
    if (cfg.dimTimeoutSec > 0 && !screenDimmed) {
        if (millis() - lastActivityMs >= (unsigned long)cfg.dimTimeoutSec * 1000UL) {
            screenDimmed = true;
            hw.setBrightness(10);
        }
    }

    // Capacitive touch polling with clean edge debounce
    TouchPoint pt = hw.readTouch();
    if (pt.touched) {
        if (!wasPressed && (millis() - lastTapMs >= 200)) {
            wasPressed = true;
            lastTapMs = millis();
            handleTouch(pt.x, pt.y);
        }
    } else {
        wasPressed = false;
    }

    delay(8);
}
