#pragma once

#include <Arduino.h>
#include <vector>
#include "DisplayHardware.h"
#include "AppConfig.h"
#include "I18n.h"
#include "UniversalMeshNode.h"

struct TileView {
    bool defined = false;
    bool active = false;
    bool hasLevel = false;       // Draws inline level/position bar at bottom of tile
    bool hasPopup = false;       // Draws subtle control indicator in top-right
    uint8_t levelPct = 0;        // 0..100
    uint16_t color = 0xFD20;
    char icon[16] = "";
    char label[28] = "";
    char value[24] = "";
    char subBadge[12] = "";      // Optional small badge (e.g. "COOL", "OPEN")
};

struct WifiScanItem {
    String ssid;
    int32_t rssi = -100;
};

enum class ControlKind : uint8_t {
    NONE = 0,
    COVER,    // MotionBlinds / shades: Position slider + optional Tilt + Open/Stop/Close
    CLIMATE,  // Airco / thermostat: Temp slider + -/+ + HVAC modes + Fan + Swing
    SLIDER    // Light (brightness + optional CCT), Fan (%), Number (min..max), Media (vol + transport)
};

struct EntityControlData {
    ControlKind kind = ControlKind::NONE;
    int8_t slot = -1;
    String entityId;
    String domain;
    String title;
    String stateText;
    uint16_t accent = 0x05DF;
    bool active = false;

    // Primary slider (position %, temp C, brightness %, fan %, volume %, number val)
    String primaryLabel;
    float primaryVal = 0.0f;
    float primaryMin = 0.0f;
    float primaryMax = 100.0f;
    float primaryStep = 1.0f;
    String primaryUnit = "%";

    // Optional secondary slider (cover tilt %, light color temp K)
    bool hasSecondary = false;
    String secondaryLabel;
    float secondaryVal = 0.0f;
    float secondaryMin = 0.0f;
    float secondaryMax = 100.0f;
    String secondaryUnit;

    // Climate specifics
    bool hasCurrentTemp = false;
    float currentTemp = 0.0f;
    bool hasHumidity = false;
    float currentHumidity = 0.0f;
    std::vector<String> hvacModes;
    String activeHvacMode;
    String fanMode;
    std::vector<String> fanModes;
    String swingMode;
    std::vector<String> swingModes;
};

struct TileConfigEntityItem {
    String entityId;
    String friendlyName;
    String state;
};

struct TileConfigViewData {
    int8_t slot = 0;
    TileConfig tile;
    String domainFilter = "all"; // all, light, cover, climate, switch, sensor
    int listPage = 0;
    int totalMatches = 0;
    std::vector<TileConfigEntityItem> visibleEntities; // up to 5 rows on current page
};

enum class ScreenView : uint8_t {
    DASHBOARD = 0,
    SETUP,
    SETTINGS_MENU,
    SETTINGS_WIFI,
    SETTINGS_HA,
    SETTINGS_UM,
    SETTINGS_DEVICE,
    KEYBOARD,
    EMERGENCY_112,
    ENTITY_CONTROL,
    TILE_CONFIG,
    VOICE_ASSIST,
    SYNCING,
    OTA_PROGRESS,
    ALARM_CLOCK,
    ALARM_SETUP,
    ALARM_RINGING
};

enum class HitArea : uint8_t {
    NONE = 0,
    TILE,
    TILE_EMPTY,
    NAV_PREV,
    NAV_NEXT,
    BRIGHTNESS,
    OPEN_SETTINGS,
    OPEN_CLOCK,
    VOICE_MIC,
    SETTINGS_BACK,
    SETUP_TAP,

    // Voice Assistant Overlay
    VOICE_DONE_OR_RETRY,
    VOICE_CANCEL,
    OTA_DISMISS,

    // True Dark Bedroom Alarm Clock, Setup & Ringing
    ALM_OPEN_DASH,
    ALM_OPEN_SETUP,
    ALM_TOGGLE_ARM,
    ALM_CYCLE_DIM,
    ALM_SET_BACK,
    ALM_SET_TOGGLE,
    ALM_SET_HOME_TOGGLE,
    ALM_SET_HOUR_DEC,
    ALM_SET_HOUR_INC,
    ALM_SET_MIN_DEC,
    ALM_SET_MIN_INC,
    ALM_SET_REPEAT,
    ALM_SET_COLOR,
    ALM_SET_BRI_DEC,
    ALM_SET_BRI_INC,
    ALM_SET_TEST_RING,
    ALM_RING_SNOOZE,
    ALM_RING_STOP,

    // Settings Menu (4 subsettings)
    MENU_WIFI,
    MENU_HA,
    MENU_UM,
    MENU_DEVICE,

    // Device Settings (Brightness, Sleep, DnD)
    DEV_BRI_SLIDER,
    DEV_BRI_DEC,
    DEV_BRI_INC,
    DEV_SLEEP_DEC,
    DEV_SLEEP_INC,
    DEV_SLEEP_MODE,
    DEV_SLEEP_NOW,
    DEV_REBOOT,
    DEV_DND_TOGGLE,
    DEV_DND_SCHED,
    DEV_DND_START_DEC,
    DEV_DND_START_INC,
    DEV_DND_END_DEC,
    DEV_DND_END_INC,
    DEV_VOICE_TOGGLE,
    DEV_VOICE_TTS,
    DEV_VOICE_GAIN,
    DEV_VOICE_TEST,
    DEV_LANG_TOGGLE,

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
    EMERGENCY_DISMISS,

    // Interactive Entity Control Modal (Cover / Climate / Slider)
    CTRL_CLOSE,
    CTRL_OPEN_CONFIG,
    CTRL_SLIDER1,
    CTRL_SLIDER2,
    CTRL_DEC,
    CTRL_INC,
    CTRL_BTN_A,       // Cover: Open  | Slider: Toggle/Power | Media: Prev
    CTRL_BTN_B,       // Cover: Stop  | Media: Play/Pause
    CTRL_BTN_C,       // Cover: Close | Media: Next
    CTRL_HVAC_MODE,   // index = mode index in hvacModes
    CTRL_FAN_CYCLE,
    CTRL_SWING_CYCLE,

    // On-screen Tile Configurator
    TCFG_CLOSE,
    TCFG_SAVE,
    TCFG_CLEAR,
    TCFG_EDIT_LABEL,
    TCFG_CYCLE_CARD,
    TCFG_CYCLE_ICON,
    TCFG_PICK_COLOR,  // index = 0..6
    TCFG_FILTER,      // index = 0..5 (all, light, cover, climate, switch, sensor)
    TCFG_PICK_ENTITY, // index = 0..4
    TCFG_PAGE_PREV,
    TCFG_PAGE_NEXT
};

struct HitResult {
    HitArea area = HitArea::NONE;
    int8_t index = -1;
    char keyChar = 0;
    float sliderFrac = 0.0f; // 0.0..1.0 for slider drags/taps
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

    // Device settings
    uint8_t brightness = 85;
    uint16_t dimTimeoutSec = 0;
    bool sleepTurnOff = false;
    bool dndEnabled = false;
    bool dndSchedule = false;
    bool dndActiveNow = false;
    uint8_t dndStartHour = 22;
    uint8_t dndEndHour = 7;

    // Voice ("Okay Nabu") settings
    bool voiceEnabled = true;
    bool voiceTtsEnabled = true;
    uint8_t voiceMicGain = 6;
    bool voiceModelReady = false;
    bool voiceMicSignalOk = true;
};

struct AlarmClockViewData {
    String timeStr = "--:--";
    String dateStr;
    String sensorText;
    bool alarmHomeEnabled = false;
    bool alarmEnabled = false;
    bool snoozeActive = false;
    uint8_t alarmHour = 7;
    uint8_t alarmMinute = 0;
    uint8_t snoozeHour = 7;
    uint8_t snoozeMinute = 9;
    uint8_t repeatMode = 1; // 0=Once, 1=Daily, 2=Weekdays
    uint8_t snoozeMin = 9;
    uint8_t nightBri = 3;
    uint8_t colorMode = 0;  // 0=Deep Red, 1=Dim Amber, 2=Dim Emerald, 3=Dim Gray
    bool wifiConnected = false;
    bool dndActive = false;
};
struct VoiceOverlayData {
    uint8_t stateCode = 0; // 1=LISTENING, 2=PROCESSING, 3=SPEAKING, 4=DONE, 5=ERROR
    uint8_t micLevelPct = 0;
    bool micSignalOk = true;
    String statusLine;
    String transcript;
    String responseText;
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
    static constexpr uint8_t TILE_COUNT = TILE_COLS * TILE_ROWS;

    static constexpr int16_t TILE_W = 181;
    static constexpr int16_t TILE_H = 172;
    static constexpr int16_t TILE_X[TILE_COLS] = {17, 212, 407, 602};
    static constexpr int16_t TILE_Y[TILE_ROWS] = {76, 262};

    // Header buttons (Dashboard / Setup)
    static constexpr int16_t MIC_X  = 422;
    static constexpr int16_t MIC_W  = 44;
    static constexpr int16_t SET_X  = 474;
    static constexpr int16_t SET_W  = 44;
    static constexpr int16_t BRI_X  = 526;
    static constexpr int16_t BRI_W  = 44;
    static constexpr int16_t PREV_X = 586;
    static constexpr int16_t PREV_W = 66;
    static constexpr int16_t NEXT_X = 720;
    static constexpr int16_t NEXT_W = 66;
    static constexpr int16_t NAV_Y  = 10;
    static constexpr int16_t NAV_H  = 44;

    // Palette (RGB565)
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
    void setLanguage(UiLang lang) { _lang = lang; }
    UiLang language() const { return _lang; }

    ScreenView currentView() const { return _view; }
    bool isInSetupMode() const { return _view == ScreenView::SETUP; }

    void setHeader(uint8_t haStatus, const char *title, const char *pageStr,
                   const char *clockStr, uint8_t brightnessPct,
                   bool wifiConnected = false, int32_t wifiRssi = -100, bool dndActive = false,
                   uint8_t voiceHeaderState = 1);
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
    void drawSettingsDevice(const SettingsViewData &data);
    void redrawDeviceBrightnessOnly(uint8_t brightnessPct);

    // Full-screen 112 Emergency Alert (always preempts any screen)
    void drawEmergency112(const char *fromMac, const char *message, const char *timeStr);
    void clearEmergencyView() { if (_view == ScreenView::EMERGENCY_112) _view = ScreenView::DASHBOARD; }

    // Interactive Entity Control Modal (MotionBlinds / Airco / Dimmer / Slider)
    void drawEntityControl(const EntityControlData &data);
    void redrawControlSliderOnly(const EntityControlData &data, bool secondary);

    // On-screen Tile Configurator
    void drawTileConfig(const TileConfigViewData &data);

    // Voice Assistant ("Okay Nabu" + Home Assistant Assist) Overlay
    void drawVoiceOverlay(const VoiceOverlayData &data);
    void redrawVoiceLevelOnly(uint8_t levelPct, uint16_t barColor);

    // Non-blocking Home Assistant Syncing & OTA Firmware Update progress overlays
    void drawSyncingScreen(size_t scanned, size_t kept, const char *subtitle = nullptr);
    void drawOtaProgress(uint8_t pct, const char *status, bool isError = false);

    // True Dark Bedroom Alarm Clock, On-Screen Setup & Ringing views
    void drawAlarmClock(const AlarmClockViewData &data);
    void drawAlarmSetup(const AlarmClockViewData &data);
    void redrawAlarmNightBriOnly(uint8_t nightBri);
    void drawAlarmRinging(const AlarmClockViewData &data);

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
    UiLang _lang = UiLang::EN;
    TileView _tiles[TILE_COUNT];
    uint8_t _haStatus = 1;
    uint8_t _brightnessPct = 85;
    bool _wifiConnected = false;
    int32_t _wifiRssi = -100;
    bool _dndActive = false;
    uint8_t _voiceHdrState = 1; // 0=off, 1=armed("Okay Nabu"), 2=listening, 3=warn(no mic/DnD)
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

    // Cached geometry state for Entity Control & Tile Config hit testing
    ControlKind _ctrlKind = ControlKind::NONE;
    bool _ctrlHasSecondary = false;
    bool _ctrlIsMedia = false;
    uint8_t _ctrlHvacCount = 0;
    bool _ctrlHasFan = false;
    bool _ctrlHasSwing = false;
    uint8_t _tcfgEntityCount = 0;

    void drawIcon(LovyanGFX &canvas, const char *icon, int16_t cx, int16_t cy,
                  uint16_t fg, uint16_t bg);
    void drawSunIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg);
    void drawGearIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg, uint16_t bg);
    void drawWifiIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg, uint16_t bg);
    void drawMiniWifiIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, bool connected, int32_t rssi);
    void drawMoonIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, int16_t r, uint16_t fg, uint16_t bg);
    void drawMicIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg, bool muted = false);
    void drawMeshIcon(LovyanGFX &canvas, int16_t cx, int16_t cy, uint16_t fg);
    void drawSliderBar(int16_t x, int16_t y, int16_t w, int16_t h, float frac,
                       uint16_t fillCol, const char *leftLbl, const char *rightVal);
    void drawClippedText(LovyanGFX &canvas, const char *txt, int16_t x, int16_t y,
                         int16_t maxW, textdatum_t datum, uint16_t color);
    void drawButton(int16_t x, int16_t y, int16_t w, int16_t h, const char *label,
                    uint16_t bg, uint16_t fg, uint16_t border, bool bigFont = false);
    void drawBadge(int16_t x, int16_t y, int16_t w, int16_t h, const char *label,
                   uint16_t bg, uint16_t fg);
    void drawSettingsHeader(const char *title, const char *rightBtn = nullptr);
    const char *kbRowChars(int row) const;
};
