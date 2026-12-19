#pragma once

#include <Arduino.h>
#include <vector>
#include "DisplayHardware.h"
#include "AppConfig.h"
#include "UniversalMeshNode.h"

struct TileView {
    bool defined = false;
    bool active = false;
    uint16_t color = 0xFD20;
    char icon[16] = "";
    char label[28] = "";
    char value[24] = "";
};

struct WifiScanItem {
    String ssid;
    int32_t rssi = -100;
};

enum class ScreenView : uint8_t {
    DASHBOARD = 0,
    SETUP,
    SETTINGS_MENU,
    SETTINGS_WIFI,
    SETTINGS_HA,
    SETTINGS_UM,
    KEYBOARD,
    EMERGENCY_112
};

enum class HitArea : uint8_t {
    NONE = 0,
    TILE,
    NAV_PREV,
    NAV_NEXT,
    BRIGHTNESS,
    OPEN_SETTINGS,
    SETTINGS_BACK,
    SETUP_TAP,

    // Settings Menu (3 subsettings)
    MENU_WIFI,
    MENU_HA,
    MENU_UM,

    // Set Wi-Fi
    WIFI_EDIT_SSID,
    WIFI_EDIT_PASS,
    WIFI_RECONNECT,
    WIFI_START_AP,
    WIFI_SCAN,
    WIFI_PICK_NET,

    // Set Home Assistant
    HA_EDIT_URL,
    HA_EDIT_TOKEN,
    HA_RECONNECT,
    HA_AUTOFILL,
    HA_GO_DASH,

    // Set UniversalMesh
    UM_TOGGLE,
    UM_EDIT_NAME,
    UM_EDIT_MESH_CH,
    UM_EDIT_SALT,
    UM_EDIT_NETKEY,
    UM_INT_DEC,
    UM_INT_INC,
    UM_CH_DEC,
    UM_CH_INC,
    UM_SCAN_WIJKS,
    UM_SEND_NOW,

    // On-screen Keyboard
    KB_KEY,
    KB_SHIFT,
    KB_SYM,
    KB_SPACE,
    KB_BKSP,
    KB_CLEAR,
    KB_CANCEL,
    KB_SAVE,

    // Full-screen 112 Emergency Alert
    EMERGENCY_DISMISS
};

struct HitResult {
    HitArea area = HitArea::NONE;
    int8_t index = -1; // tile slot or Wi-Fi scan row
    char keyChar = 0;  // character for KB_KEY
};

struct SettingsViewData {
    bool wifiConnected = false;
    bool wifiConnecting = false;
    bool apActive = false;
    String wifiSsid;
    bool hasWifiPass = false;
    String ipStr;
    int32_t rssi = 0;
    uint8_t wifiChannel = 1;
    String webUrl;

    bool haConnected = false;
    String haStatusMsg;
    String haUrl;
    bool hasHaToken = false;
    uint32_t haEntityCount = 0;

    MeshStatusSnapshot mesh;
};

class DashboardUI {
public:
    static constexpr int16_t SCREEN_W = 800;
    static constexpr int16_t SCREEN_H = 480;
    static constexpr int16_t BAR_H    = 64;
    static constexpr int16_t TOAST_Y  = 442;
    static constexpr int16_t TOAST_H  = 38;

    static constexpr uint8_t TILE_COLS  = 4;
    static constexpr uint8_t TILE_ROWS  = 2;
    static constexpr uint8_t TILE_COUNT = TILE_COLS * TILE_ROWS; // 8 tiles per page

    static constexpr int16_t TILE_W = 181;
    static constexpr int16_t TILE_H = 172;
    static constexpr int16_t TILE_X[TILE_COLS] = {17, 212, 407, 602};
    static constexpr int16_t TILE_Y[TILE_ROWS] = {76, 262};

    // Header buttons (Dashboard / Setup)
    static constexpr int16_t SET_X  = 464;
    static constexpr int16_t SET_W  = 50;
    static constexpr int16_t BRI_X  = 522;
    static constexpr int16_t BRI_W  = 50;
    static constexpr int16_t PREV_X = 586;
    static constexpr int16_t PREV_W = 66;
    static constexpr int16_t NEXT_X = 720;
    static constexpr int16_t NEXT_W = 66;
    static constexpr int16_t NAV_Y  = 10;
    static constexpr int16_t NAV_H  = 44;

    // Palette (RGB565) - matches existing TFT_LCD.ino slate theme
    static constexpr uint16_t COL_BG         = 0x08A5; // Deep slate #0F172A
    static constexpr uint16_t COL_BAR        = 0x1947; // Slate #1E293B
    static constexpr uint16_t COL_CARD_OFF   = 0x1947; // Slate #1E293B
    static constexpr uint16_t COL_BORDER_OFF = 0x320B; // Muted border #334155
    static constexpr uint16_t COL_TEXT_MAIN  = 0xFFFF; // White
    static constexpr uint16_t COL_TEXT_MUTED = 0x9CF3; // Cool gray
    static constexpr uint16_t COL_CYAN       = 0x05DF; // Sky cyan
    static constexpr uint16_t COL_OK         = 0x266B; // Emerald
    static constexpr uint16_t COL_WARN       = 0xFD20; // Amber
    static constexpr uint16_t COL_ERR        = 0xF800; // Red
    static constexpr uint16_t COL_PURPLE     = 0xA25F; // Violet
    static constexpr uint16_t COL_YELLOW     = 0xFFE0;

    bool begin(LGFX_Display *gfx);

    ScreenView currentView() const { return _view; }
    bool isInSetupMode() const { return _view == ScreenView::SETUP; }

    void setHeader(uint8_t haStatus, const char *title, const char *pageStr,
                   const char *clockStr, uint8_t brightnessPct);
    void setToast(const char *msg, uint16_t color, const char *rightHint = nullptr);
    void clearTiles();
    void setTile(uint8_t slot, const TileView &tv);

    void drawHeader(int8_t navHighlight = 0);
    void drawTile(uint8_t slot, bool highlight = false);
    void drawAllTiles();
    void drawToast();
    void drawSetupScreen(bool apMode, const char *apSsid, const char *apPass,
                         const char *webUrl, const char *haUrl);

    // Settings pages
    void drawSettingsMenu(const SettingsViewData &data);
    void drawSettingsWifi(const SettingsViewData &data, const std::vector<WifiScanItem> &scanList, bool scanning);
    void drawSettingsHA(const SettingsViewData &data);
    void drawSettingsUM(const SettingsViewData &data);

    // Full-screen 112 Emergency Alert (always preempts any screen)
    void drawEmergency112(const char *fromMac, const char *message, const char *timeStr);
    void clearEmergencyView() { if (_view == ScreenView::EMERGENCY_112) _view = ScreenView::DASHBOARD; }

    // On-screen touch keyboard
    void openKeyboard(const char *prompt, const String &initialValue, bool maskValue);
    void drawKeyboard();
    void keyboardAppend(char c);
    void keyboardBackspace();
    void keyboardClear();
    void keyboardToggleShift();
    void keyboardToggleSymbols();
    const String &keyboardText() const { return _kbText; }

    HitResult hitTest(int16_t x, int16_t y) const;
    static uint16_t parseHex16(const char *s, uint16_t fallback = COL_WARN);

private:
    LGFX_Display *_gfx = nullptr;
    LGFX_Sprite _headerSpr;
    LGFX_Sprite _tileSpr;
    LGFX_Sprite _toastSpr;

    ScreenView _view = ScreenView::DASHBOARD;
    TileView _tiles[TILE_COUNT];
    uint8_t _haStatus = 1;
    uint8_t _brightnessPct = 85;
    char _pageTitle[28] = "Home Assistant";
    char _pageStr[12]   = "1/1";
    char _clockStr[10]  = "--:--";
    char _toastText[88] = "Starting...";
    char _toastRight[40] = "";
    uint16_t _toastColor = COL_TEXT_MUTED;

    // Keyboard state
    char _kbPrompt[40] = "";
    String _kbText;
    bool _kbMask = false;
    bool _kbShift = false;
    bool _kbSym = false;
    uint8_t _wifiScanCount = 0;

    void drawIcon(LovyanGFX &canvas, const char *icon, int16_t cx, int16_t cy,
                  uint16_t fg, uint16_t bg);
    void drawSunIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg);
    void drawGearIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg, uint16_t bg);
    void drawWifiIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg, uint16_t bg);
    void drawMeshIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg);
    void drawButton(int16_t x, int16_t y, int16_t w, int16_t h, const char *label,
                    uint16_t bg, uint16_t fg, uint16_t border, bool bigFont = false);
    void drawBadge(int16_t x, int16_t y, int16_t w, int16_t h, const char *label,
                   uint16_t bg, uint16_t fg);
    void drawSettingsHeader(const char *title);
    const char *kbRowChars(int row) const;
};
