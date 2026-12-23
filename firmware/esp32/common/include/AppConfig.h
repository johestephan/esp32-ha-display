#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

#ifndef FW_VERSION
#define FW_VERSION "1.3.2"
#endif
#ifndef DEFAULT_OTA_BIN_NAME
#define DEFAULT_OTA_BIN_NAME "crowpanel_advance_7.bin"
#endif
#ifndef DEFAULT_NODE_NAME
#define DEFAULT_NODE_NAME "CrowPanel-7"
#endif

struct TileConfig {
    String entityId;
    String label;
    String icon;
    String color;
    String cardType = "auto"; // auto, toggle, slider, cover, climate, sensor
};

struct PageConfig {
    String title;
    std::vector<TileConfig> tiles;
};

struct AppConfig {
    String wifiSsid;
    String wifiPass;
    String haUrl = "http://homeassistant.local:8123";
    String haToken;
    String tzPosix = "CET-1CEST,M3.5.0,M10.5.0/3";
    uint8_t brightness = 85;
    uint8_t uiLang = 0;              // UI language: 0 = English, 1 = Simplified Chinese (简体中文)
    uint16_t dimTimeoutSec = 0;      // Screen sleep/dim timeout in seconds (0 = never)
    bool sleepTurnOff = false;       // false = dim to 10%, true = backlight OFF (0%)
    bool dndEnabled = false;         // Manual Do Not Disturb toggle
    bool dndSchedule = false;        // Auto-DnD during quiet hours (NTP)
    uint8_t dndStartHour = 22;       // Quiet hours start (0..23)
    uint8_t dndEndHour = 7;          // Quiet hours end (0..23)

    // Bedroom True-Dark Alarm Clock mode (ideal for Waveshare 3.5" & bedroom panels)
    bool alarmHomeEnabled = false;   // When true, True Dark Alarm Clock is the first screen!
    uint16_t alarmIdleSec = 60;      // Auto-switch to True Dark Night Clock after idle (0=off, default 60s = 1 min)
    bool alarmEnabled = false;       // Daily/weekday alarm armed
    uint8_t alarmHour = 7;           // Alarm hour (0..23)
    uint8_t alarmMinute = 0;         // Alarm minute (0..59)
    uint8_t alarmRepeat = 1;         // 0=Once, 1=Daily, 2=Weekdays (Mon-Fri)
    uint8_t alarmSnoozeMin = 9;      // Snooze duration (1..30 min)
    uint8_t alarmNightBri = 3;       // True Dark clock brightness (1..25%)
    uint8_t alarmColor = 0;          // 0=Deep Red, 1=Dim Amber, 2=Dim Emerald, 3=Dim Gray
    String alarmSensorEntity;        // Optional bedroom temp/humidity HA entity

    // Voice Assistant ("Okay Nabu" on-device wake word + Home Assistant Assist)
    bool voiceEnabled = true;        // Listen for "Okay Nabu" wake word on-device
    bool voiceTtsEnabled = true;     // Play spoken Assist TTS responses & wake chimes
    uint8_t voiceMicGain = 6;        // Digital PDM microphone boost (1..16, default 6x)

    // Web UI Security & OTA Firmware Update settings
    String webUser = "admin";        // HTTP Basic Auth username (default: admin)
    String webPass = "admin";        // HTTP Basic Auth password (default: admin, changeable)
    String otaUrl = "https://github.com/johestephan/esp32-ha-display/releases/latest/download/" DEFAULT_OTA_BIN_NAME;
    String otaTriggerEntity = "input_button.ha_display_ota"; // Optional HA button entity to trigger OTA

    // UniversalMesh sensor node settings (enabled by default)
    bool umEnabled = true;
    String umNodeName = DEFAULT_NODE_NAME;
    uint8_t umChannel = 1;           // Fallback RF Wi-Fi/ESP-NOW channel (1..13)
    uint16_t umTelemetrySec = 60;    // Periodic sensor report interval (10..3600s)
    String umMeshChannel = "1";      // UniversalMesh channel ("1"=Public or custom encrypted name)
    String umSalt;                   // Custom channel encryption salt (lowsecc)
    String umNetworkKey;             // Per-network encryption key / secret (lowsecc)

    std::vector<PageConfig> pages;
};

// PSRAM allocator for ArduinoJson v7 so large HA payloads never exhaust SRAM
struct SpiRamAllocator : ArduinoJson::Allocator {
    void *allocate(size_t size) override {
        void *p = ps_malloc(size);
        return p ? p : malloc(size);
    }
    void deallocate(void *ptr) override {
        free(ptr);
    }
    void *reallocate(void *ptr, size_t newSize) override {
        void *p = ps_realloc(ptr, newSize);
        return p ? p : realloc(ptr, newSize);
    }
};

class ConfigStore {
public:
    static bool begin();
    static bool load(AppConfig &cfg);
    static bool save(const AppConfig &cfg);
    static void ensureValidPages(AppConfig &cfg);
    static String sanitizeAscii(const String &in, size_t maxLen = 24);
    static String colorNameToHex(const String &nameOrHex);
    static void domainDefaults(const String &domain, String &iconOut, String &colorOut);
};
