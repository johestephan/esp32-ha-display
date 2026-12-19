#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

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
    uint16_t dimTimeoutSec = 0;      // Screen sleep/dim timeout in seconds (0 = never)
    bool sleepTurnOff = false;       // false = dim to 10%, true = backlight OFF (0%)
    bool dndEnabled = false;         // Manual Do Not Disturb toggle
    bool dndSchedule = false;        // Auto-DnD during quiet hours (NTP)
    uint8_t dndStartHour = 22;       // Quiet hours start (0..23)
    uint8_t dndEndHour = 7;          // Quiet hours end (0..23)

    // UniversalMesh sensor node settings (enabled by default)
    bool umEnabled = true;
    String umNodeName = "CrowPanel-7";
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
