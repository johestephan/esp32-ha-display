#include "AppConfig.h"
#include <LittleFS.h>

static constexpr const char *CONFIG_FILE = "/config.json";
static constexpr const char *CONFIG_TMP  = "/config.tmp";

bool ConfigStore::begin() {
    if (!LittleFS.begin(true)) {
        Serial.println("[cfg] LittleFS mount failed!");
        return false;
    }
    Serial.printf("[cfg] LittleFS mounted (%u / %u bytes used)\n",
                  (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
    return true;
}

void ConfigStore::ensureValidPages(AppConfig &cfg) {
    if (cfg.pages.empty()) {
        PageConfig p;
        p.title = "Home";
        cfg.pages.push_back(p);
    }
    if (cfg.haUrl.isEmpty()) {
        cfg.haUrl = "http://homeassistant.local:8123";
    }
    if (cfg.tzPosix.isEmpty()) {
        cfg.tzPosix = "CET-1CEST,M3.5.0,M10.5.0/3";
    }
    if (cfg.brightness > 100) {
        cfg.brightness = 85;
    }
    if (cfg.dndStartHour > 23) cfg.dndStartHour = 22;
    if (cfg.dndEndHour > 23)   cfg.dndEndHour = 7;
    if (cfg.alarmHour > 23)    cfg.alarmHour = 7;
    if (cfg.alarmMinute > 59)  cfg.alarmMinute = 0;
    if (cfg.alarmRepeat > 2)   cfg.alarmRepeat = 1;
    if (cfg.alarmSnoozeMin < 1 || cfg.alarmSnoozeMin > 30) cfg.alarmSnoozeMin = 9;
    if (cfg.alarmNightBri < 1 || cfg.alarmNightBri > 30)   cfg.alarmNightBri = 3;
    if (cfg.alarmColor > 3)    cfg.alarmColor = 0;
    if (cfg.voiceMicGain < 1 || cfg.voiceMicGain > 16) cfg.voiceMicGain = 6;
    if (cfg.webUser.isEmpty()) cfg.webUser = "admin";
    if (cfg.webPass.isEmpty()) cfg.webPass = "admin";
    if (cfg.otaUrl.isEmpty()) {
        cfg.otaUrl = "https://github.com/johestephan/esp32-ha-display/releases/latest/download/crowpanel_advance_7.bin";
    }
    if (cfg.otaTriggerEntity.isEmpty()) {
        cfg.otaTriggerEntity = "input_button.ha_display_ota";
    }
    if (cfg.umNodeName.isEmpty()) {
        cfg.umNodeName = "CrowPanel-7";
    }
    if (cfg.umChannel < 1 || cfg.umChannel > 13) {
        cfg.umChannel = 1;
    }
    if (cfg.umTelemetrySec < 10 || cfg.umTelemetrySec > 3600) {
        cfg.umTelemetrySec = 60;
    }
    if (cfg.umMeshChannel.isEmpty()) {
        cfg.umMeshChannel = "1";
    }
}

bool ConfigStore::load(AppConfig &cfg) {
    cfg = AppConfig{};
    if (!LittleFS.exists(CONFIG_FILE)) {
        ensureValidPages(cfg);
        save(cfg);
        return true;
    }

    File f = LittleFS.open(CONFIG_FILE, "r");
    if (!f) {
        ensureValidPages(cfg);
        return false;
    }

    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);
    DeserializationError err = deserializeJson(doc, f);
    f.close();

    if (err) {
        Serial.printf("[cfg] JSON parse error: %s\n", err.c_str());
        ensureValidPages(cfg);
        return false;
    }

    cfg.wifiSsid      = doc["wifi_ssid"] | "";
    cfg.wifiPass      = doc["wifi_pass"] | "";
    cfg.haUrl         = doc["ha_url"]    | "http://homeassistant.local:8123";
    cfg.haToken       = doc["ha_token"]  | "";
    cfg.tzPosix       = doc["tz_posix"]  | "CET-1CEST,M3.5.0,M10.5.0/3";
    cfg.brightness      = doc["brightness"] | 85;
    cfg.uiLang          = doc["ui_lang"] | 0;
    cfg.dimTimeoutSec   = doc["dim_timeout"] | 0;
    cfg.sleepTurnOff    = doc["sleep_off"] | false;
    cfg.dndEnabled      = doc["dnd_enabled"] | false;
    cfg.dndSchedule     = doc["dnd_schedule"] | false;
    cfg.dndStartHour    = doc["dnd_start_h"] | 22;
    cfg.dndEndHour      = doc["dnd_end_h"] | 7;
    cfg.alarmHomeEnabled = doc["alarm_home"] | false;
    cfg.alarmIdleSec    = doc["alarm_idle_sec"] | 60;
    cfg.alarmEnabled    = doc["alarm_enabled"] | false;
    cfg.alarmHour       = doc["alarm_hour"] | 7;
    cfg.alarmMinute     = doc["alarm_min"] | 0;
    cfg.alarmRepeat     = doc["alarm_repeat"] | 1;
    cfg.alarmSnoozeMin  = doc["alarm_snooze"] | 9;
    cfg.alarmNightBri   = doc["alarm_night_bri"] | 3;
    cfg.alarmColor      = doc["alarm_color"] | 0;
    cfg.alarmSensorEntity = doc["alarm_sensor"] | "";
    cfg.voiceEnabled    = doc["voice_enabled"] | true;
    cfg.voiceTtsEnabled = doc["voice_tts"] | true;
    cfg.voiceMicGain    = doc["voice_gain"] | 6;
    cfg.webUser         = doc["web_user"] | "admin";
    cfg.webPass         = doc["web_pass"] | "admin";
    cfg.otaUrl          = doc["ota_url"] | ("https://github.com/johestephan/esp32-ha-display/releases/latest/download/" DEFAULT_OTA_BIN_NAME);
    cfg.otaTriggerEntity = doc["ota_trigger_entity"] | "input_button.ha_display_ota";
    cfg.umEnabled       = doc["um_enabled"] | true;
    cfg.umNodeName      = doc["um_node_name"] | DEFAULT_NODE_NAME;
    cfg.umChannel       = doc["um_channel"] | 1;
    cfg.umTelemetrySec  = doc["um_telemetry_sec"] | 60;
    cfg.umMeshChannel   = doc["um_mesh_ch"] | (doc["um_custom_ch"] | "1");
    cfg.umSalt          = doc["um_salt"] | (doc["um_custom_salt"] | "");
    cfg.umNetworkKey    = doc["um_net_key"] | "";

    cfg.pages.clear();
    JsonArray pagesArr = doc["pages"].as<JsonArray>();
    if (!pagesArr.isNull()) {
        for (JsonObject pObj : pagesArr) {
            PageConfig pc;
            pc.title = pObj["title"] | "Home";
            JsonArray tilesArr = pObj["tiles"].as<JsonArray>();
            if (!tilesArr.isNull()) {
                for (JsonObject tObj : tilesArr) {
                    if (pc.tiles.size() >= 8) break;
                    TileConfig tc;
                    tc.entityId = tObj["entity_id"] | "";
                    tc.label    = tObj["label"]     | "";
                    tc.icon     = tObj["icon"]      | "";
                    tc.color    = tObj["color"]     | "";
                    tc.cardType = tObj["card_type"] | "auto";
                    pc.tiles.push_back(tc);
                }
            }
            cfg.pages.push_back(pc);
        }
    }

    ensureValidPages(cfg);
    return true;
}

bool ConfigStore::save(const AppConfig &cfg) {
    SpiRamAllocator alloc;
    JsonDocument doc(&alloc);

    doc["wifi_ssid"]   = cfg.wifiSsid;
    doc["wifi_pass"]   = cfg.wifiPass;
    doc["ha_url"]      = cfg.haUrl;
    doc["ha_token"]    = cfg.haToken;
    doc["tz_posix"]    = cfg.tzPosix;
    doc["brightness"]       = cfg.brightness;
    doc["ui_lang"]          = cfg.uiLang;
    doc["dim_timeout"]      = cfg.dimTimeoutSec;
    doc["sleep_off"]        = cfg.sleepTurnOff;
    doc["dnd_enabled"]      = cfg.dndEnabled;
    doc["dnd_schedule"]     = cfg.dndSchedule;
    doc["dnd_start_h"]      = cfg.dndStartHour;
    doc["dnd_end_h"]        = cfg.dndEndHour;
    doc["alarm_home"]       = cfg.alarmHomeEnabled;
    doc["alarm_idle_sec"]   = cfg.alarmIdleSec;
    doc["alarm_enabled"]    = cfg.alarmEnabled;
    doc["alarm_hour"]       = cfg.alarmHour;
    doc["alarm_min"]        = cfg.alarmMinute;
    doc["alarm_repeat"]     = cfg.alarmRepeat;
    doc["alarm_snooze"]     = cfg.alarmSnoozeMin;
    doc["alarm_night_bri"]  = cfg.alarmNightBri;
    doc["alarm_color"]      = cfg.alarmColor;
    doc["alarm_sensor"]     = cfg.alarmSensorEntity;
    doc["voice_enabled"]    = cfg.voiceEnabled;
    doc["voice_tts"]        = cfg.voiceTtsEnabled;
    doc["voice_gain"]       = cfg.voiceMicGain;
    doc["web_user"]         = cfg.webUser;
    doc["web_pass"]         = cfg.webPass;
    doc["ota_url"]          = cfg.otaUrl;
    doc["ota_trigger_entity"] = cfg.otaTriggerEntity;
    doc["um_enabled"]       = cfg.umEnabled;
    doc["um_node_name"]     = cfg.umNodeName;
    doc["um_channel"]       = cfg.umChannel;
    doc["um_telemetry_sec"] = cfg.umTelemetrySec;
    doc["um_mesh_ch"]       = cfg.umMeshChannel;
    doc["um_salt"]          = cfg.umSalt;
    doc["um_net_key"]       = cfg.umNetworkKey;

    JsonArray pagesArr = doc["pages"].to<JsonArray>();
    for (const auto &p : cfg.pages) {
        JsonObject pObj = pagesArr.add<JsonObject>();
        pObj["title"] = p.title;
        JsonArray tilesArr = pObj["tiles"].to<JsonArray>();
        for (size_t i = 0; i < p.tiles.size() && i < 8; i++) {
            const auto &t = p.tiles[i];
            JsonObject tObj = tilesArr.add<JsonObject>();
            tObj["entity_id"] = t.entityId;
            tObj["label"]     = t.label;
            tObj["icon"]      = t.icon;
            tObj["color"]     = t.color;
            tObj["card_type"] = t.cardType.isEmpty() ? "auto" : t.cardType;
        }
    }

    File f = LittleFS.open(CONFIG_TMP, "w");
    if (!f) {
        Serial.println("[cfg] Failed to open temp file for writing");
        return false;
    }
    serializeJson(doc, f);
    f.flush();
    f.close();

    if (LittleFS.exists(CONFIG_FILE)) {
        LittleFS.remove(CONFIG_FILE);
    }
    if (!LittleFS.rename(CONFIG_TMP, CONFIG_FILE)) {
        Serial.println("[cfg] Failed to rename config file");
        return false;
    }
    return true;
}

String ConfigStore::sanitizeAscii(const String &in, size_t maxLen) {
    String s = in;
    // Common UTF-8 replacements for crisp ASCII bitmap/vector fonts
    s.replace("\xC2\xB0", "");     // °
    s.replace("\xE2\x80\x94", "-"); // —
    s.replace("\xE2\x80\x93", "-"); // –
    s.replace("\xE2\x80\x99", "'"); // ’
    s.replace("\xE2\x80\x9C", "\"");// “
    s.replace("\xE2\x80\x9D", "\"");// ”
    s.replace("\xC3\xA4", "ae");   // ä
    s.replace("\xC3\xB6", "oe");   // ö
    s.replace("\xC3\xBC", "ue");   // ü
    s.replace("\xC3\x84", "Ae");   // Ä
    s.replace("\xC3\x96", "Oe");   // Ö
    s.replace("\xC3\x9C", "Ue");   // Ü
    s.replace("\xC3\x9F", "ss");   // ß
    s.replace("|", "/");
    s.replace("\n", " ");
    s.replace("\r", "");

    String out;
    out.reserve(min(s.length(), maxLen));
    for (size_t i = 0; i < s.length(); i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= 32 && c < 127) {
            out += (char)c;
        }
    }
    out.trim();
    if (out.length() > maxLen) {
        out = out.substring(0, maxLen);
    }
    return out;
}

String ConfigStore::colorNameToHex(const String &nameOrHex) {
    if (nameOrHex == "amber")  return "FD20";
    if (nameOrHex == "cyan")   return "05DF";
    if (nameOrHex == "green")  return "266B";
    if (nameOrHex == "purple") return "A25F";
    if (nameOrHex == "red")    return "F986";
    if (nameOrHex == "blue")   return "3B5F";
    if (nameOrHex == "pink")   return "F8B2";
    if (nameOrHex == "white")  return "FFFF";
    return nameOrHex;
}

void ConfigStore::domainDefaults(const String &domain, String &iconOut, String &colorOut) {
    if (domain == "light")         { iconOut = "light";   colorOut = "FD20"; return; }
    if (domain == "switch")        { iconOut = "switch";  colorOut = "05DF"; return; }
    if (domain == "input_boolean") { iconOut = "switch";  colorOut = "05DF"; return; }
    if (domain == "scene")         { iconOut = "scene";   colorOut = "A25F"; return; }
    if (domain == "script")        { iconOut = "scene";   colorOut = "A25F"; return; }
    if (domain == "button")        { iconOut = "power";   colorOut = "A25F"; return; }
    if (domain == "input_button")  { iconOut = "power";   colorOut = "A25F"; return; }
    if (domain == "climate")       { iconOut = "climate"; colorOut = "266B"; return; }
    if (domain == "fan")           { iconOut = "fan";     colorOut = "05DF"; return; }
    if (domain == "media_player")  { iconOut = "media";   colorOut = "3B5F"; return; }
    if (domain == "lock")          { iconOut = "lock";    colorOut = "F986"; return; }
    if (domain == "cover")         { iconOut = "cover";   colorOut = "3B5F"; return; }
    if (domain == "number")        { iconOut = "sensor";  colorOut = "05DF"; return; }
    if (domain == "input_number")  { iconOut = "sensor";  colorOut = "05DF"; return; }
    if (domain == "sensor")        { iconOut = "sensor";  colorOut = "05DF"; return; }
    if (domain == "binary_sensor") { iconOut = "sensor";  colorOut = "266B"; return; }
    if (domain == "weather")       { iconOut = "temp";    colorOut = "05DF"; return; }
    iconOut = "home";
    colorOut = "05DF";
}
