#include <Arduino_RouterBridge.h>
#include "ST7793_UnoQ.h"
#include "Touch_UnoQ.h"

ST7793_UnoQ tft;
Touch_UnoQ touch(tft, A2, 8, A3, 9, 120);

// Palette (RGB565)
static constexpr uint16_t COL_BG         = 0x08A5; // Deep slate #0F172A
static constexpr uint16_t COL_BAR        = 0x1947; // Slate #1E293B
static constexpr uint16_t COL_CARD_OFF   = 0x1947; // Slate #1E293B
static constexpr uint16_t COL_BORDER_OFF = 0x320B; // Muted border #334155
static constexpr uint16_t COL_TEXT_MAIN  = 0xFFFF; // White
static constexpr uint16_t COL_TEXT_MUTED = 0x9CF3; // Cool gray
static constexpr uint16_t COL_OK         = 0x266B; // Emerald
static constexpr uint16_t COL_WARN       = 0xFD20; // Amber
static constexpr uint16_t COL_ERR        = 0xF800; // Red

// Layout constants (400x240 landscape)
static constexpr int16_t SCREEN_W = 400;
static constexpr int16_t SCREEN_H = 240;
static constexpr int16_t BAR_H    = 38;
static constexpr int16_t TILE_W   = 122;
static constexpr int16_t TILE_H   = 82;
static constexpr int16_t TILE_X[3] = {8, 139, 270};
static constexpr int16_t TILE_Y[2] = {44, 132};
static constexpr int16_t TOAST_Y  = 220;
static constexpr int16_t TOAST_H  = 20;

// Big finger-friendly nav buttons in the header
static constexpr int16_t PREV_X = 266;
static constexpr int16_t PREV_W = 46;
static constexpr int16_t NEXT_X = 348;
static constexpr int16_t NEXT_W = 46;
static constexpr int16_t NAV_Y  = 4;
static constexpr int16_t NAV_H  = 30;

struct TileState {
    bool defined = false;
    bool active = false;
    uint16_t color = 0xFD20;
    char icon[12] = "";
    char label[20] = "";
    char value[20] = "";
};

static TileState tiles[6];
static uint8_t haStatus = 1; // 0=offline, 1=setup/connecting, 2=connected
static char pageTitle[20] = "Home Assistant";
static char pageStr[10]   = "1/1";
static char clockStr[10]  = "--:--";
static char toastText[48] = "Waiting for Linux bridge...";
static uint16_t toastColor = COL_TEXT_MUTED;
static bool inSetupMode = false;
static bool hostConnected = false;

static void drawIcon(const char *icon, int16_t cx, int16_t cy, uint16_t fg, uint16_t bg) {
    if (strcmp(icon, "light") == 0) {
        tft.fillCircle(cx, cy - 3, 9, fg);
        tft.fillRect(cx - 4, cy + 5, 9, 5, fg);
        tft.drawFastHLine(cx - 3, cy + 12, 7, fg);
        tft.fillCircle(cx - 2, cy - 6, 2, bg);
    } else if (strcmp(icon, "switch") == 0 || strcmp(icon, "power") == 0) {
        tft.drawCircle(cx, cy + 1, 10, fg);
        tft.drawCircle(cx, cy + 1, 9, fg);
        tft.fillRect(cx - 4, cy - 11, 9, 8, bg);
        tft.fillRect(cx - 1, cy - 11, 3, 12, fg);
    } else if (strcmp(icon, "scene") == 0 || strcmp(icon, "star") == 0) {
        tft.fillTriangle(cx, cy - 11, cx - 9, cy + 7, cx + 9, cy + 7, fg);
        tft.fillTriangle(cx, cy + 11, cx - 9, cy - 6, cx + 9, cy - 6, fg);
    } else if (strcmp(icon, "climate") == 0 || strcmp(icon, "temp") == 0) {
        tft.drawRoundRect(cx - 4, cy - 11, 9, 16, 4, fg);
        tft.fillCircle(cx, cy + 7, 6, fg);
        tft.fillRect(cx - 1, cy - 5, 3, 12, fg);
    } else if (strcmp(icon, "media") == 0 || strcmp(icon, "play") == 0) {
        tft.fillTriangle(cx - 7, cy - 10, cx - 7, cy + 10, cx + 10, cy, fg);
    } else if (strcmp(icon, "sensor") == 0 || strcmp(icon, "gauge") == 0) {
        tft.drawCircle(cx, cy + 2, 10, fg);
        tft.fillRect(cx - 10, cy + 6, 21, 8, bg);
        tft.drawLine(cx, cy + 4, cx + 6, cy - 5, fg);
        tft.fillCircle(cx, cy + 4, 2, fg);
    } else if (strcmp(icon, "lock") == 0) {
        tft.drawRoundRect(cx - 6, cy - 10, 12, 11, 5, fg);
        tft.fillRoundRect(cx - 9, cy - 2, 18, 12, 3, fg);
        tft.fillCircle(cx, cy + 4, 2, bg);
    } else if (strcmp(icon, "fan") == 0) {
        tft.fillCircle(cx, cy, 3, fg);
        tft.fillCircle(cx, cy - 8, 4, fg);
        tft.fillCircle(cx, cy + 8, 4, fg);
        tft.fillCircle(cx - 8, cy, 4, fg);
        tft.fillCircle(cx + 8, cy, 4, fg);
    } else {
        tft.fillTriangle(cx, cy - 10, cx - 10, cy, cx + 10, cy, fg);
        tft.fillRect(cx - 7, cy, 15, 10, fg);
        tft.fillRect(cx - 3, cy + 3, 6, 7, bg);
    }
}

static void drawCenteredText(const char *txt, int16_t x, int16_t y, int16_t w, uint8_t size, uint16_t color) {
    int len = (int)strlen(txt);
    int charW = 6 * size;
    int maxChars = w / charW;
    char buf[24];
    if (len > maxChars && maxChars < (int)sizeof(buf)) {
        len = maxChars;
    }
    if (len >= (int)sizeof(buf)) {
        len = sizeof(buf) - 1;
    }
    memcpy(buf, txt, len);
    buf[len] = '\0';

    int16_t textW = len * charW;
    int16_t tx = x + (w - textW) / 2;
    tft.setTextSize(size);
    tft.setTextColor(color);
    tft.setCursor(tx, y);
    tft.print(buf);
}

static void drawHeader(int8_t navHighlight = 0) {
    tft.fillRect(0, 0, SCREEN_W, BAR_H, COL_BAR);
    tft.drawFastHLine(0, BAR_H - 1, SCREEN_W, COL_BORDER_OFF);

    // Status dot
    uint16_t dotCol = (haStatus == 2) ? COL_OK : ((haStatus == 1) ? COL_WARN : COL_ERR);
    tft.fillCircle(14, BAR_H / 2, 6, dotCol);

    // Page title (clamped to fit before clock)
    char shortTitle[14];
    strncpy(shortTitle, pageTitle, sizeof(shortTitle) - 1);
    shortTitle[sizeof(shortTitle) - 1] = '\0';
    tft.setTextSize(2);
    tft.setTextColor(COL_TEXT_MAIN);
    tft.setCursor(26, 11);
    tft.print(shortTitle);

    // Clock
    tft.setTextSize(2);
    tft.setTextColor(ST7793_UnoQ::CYAN);
    tft.setCursor(196, 11);
    tft.print(clockStr);

    // Big < button
    uint16_t prevBg = (navHighlight < 0) ? ST7793_UnoQ::CYAN : COL_BORDER_OFF;
    uint16_t prevFg = (navHighlight < 0) ? ST7793_UnoQ::BLACK : COL_TEXT_MAIN;
    tft.fillRoundRect(PREV_X, NAV_Y, PREV_W, NAV_H, 6, prevBg);
    tft.drawRoundRect(PREV_X, NAV_Y, PREV_W, NAV_H, 6, COL_TEXT_MUTED);
    drawCenteredText("<", PREV_X, NAV_Y + 7, PREV_W, 2, prevFg);

    // Page indicator
    drawCenteredText(pageStr, PREV_X + PREV_W, NAV_Y + 11, NEXT_X - (PREV_X + PREV_W), 1, COL_TEXT_MAIN);

    // Big > button
    uint16_t nextBg = (navHighlight > 0) ? ST7793_UnoQ::CYAN : COL_BORDER_OFF;
    uint16_t nextFg = (navHighlight > 0) ? ST7793_UnoQ::BLACK : COL_TEXT_MAIN;
    tft.fillRoundRect(NEXT_X, NAV_Y, NEXT_W, NAV_H, 6, nextBg);
    tft.drawRoundRect(NEXT_X, NAV_Y, NEXT_W, NAV_H, 6, COL_TEXT_MUTED);
    drawCenteredText(">", NEXT_X, NAV_Y + 7, NEXT_W, 2, nextFg);
}

static void drawToast() {
    tft.fillRect(0, TOAST_Y, SCREEN_W, TOAST_H, COL_BG);
    tft.setTextSize(1);
    tft.setTextColor(toastColor);
    tft.setCursor(10, TOAST_Y + 6);
    tft.print(toastText);
}

static void drawTile(uint8_t slot, bool highlight = false) {
    if (slot >= 6) return;
    int16_t x = TILE_X[slot % 3];
    int16_t y = TILE_Y[slot / 3];
    const TileState &t = tiles[slot];

    if (!t.defined) {
        tft.fillRoundRect(x, y, TILE_W, TILE_H, 10, COL_BG);
        tft.drawRoundRect(x, y, TILE_W, TILE_H, 10, COL_BORDER_OFF);
        return;
    }

    uint16_t bg     = t.active ? t.color : COL_CARD_OFF;
    uint16_t border = highlight ? ST7793_UnoQ::WHITE : (t.active ? ST7793_UnoQ::WHITE : COL_BORDER_OFF);
    uint16_t fgMain = t.active ? ST7793_UnoQ::BLACK : COL_TEXT_MAIN;
    uint16_t fgSub  = t.active ? 0x18E3 : COL_TEXT_MUTED;
    uint16_t iconFg = t.active ? ST7793_UnoQ::BLACK : t.color;

    tft.fillRoundRect(x, y, TILE_W, TILE_H, 10, bg);
    tft.drawRoundRect(x, y, TILE_W, TILE_H, 10, border);
    if (highlight) {
        tft.drawRoundRect(x + 1, y + 1, TILE_W - 2, TILE_H - 2, 9, ST7793_UnoQ::WHITE);
    }

    drawIcon(t.icon, x + TILE_W / 2, y + 21, iconFg, bg);
    drawCenteredText(t.label, x + 4, y + 43, TILE_W - 8, 1, fgMain);
    drawCenteredText(t.value, x + 4, y + 58, TILE_W - 8, 2, fgSub);
}

static void drawAllTiles() {
    tft.fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);
    for (uint8_t i = 0; i < 6; i++) {
        drawTile(i, false);
    }
}

static void drawSetupScreen(const char *webUrl, const char *haUrl) {
    inSetupMode = true;
    tft.fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    tft.fillRoundRect(16, 48, 368, 158, 12, COL_CARD_OFF);
    tft.drawRoundRect(16, 48, 368, 158, 12, ST7793_UnoQ::CYAN);

    drawCenteredText("Connect Home Assistant", 16, 62, 368, 2, ST7793_UnoQ::CYAN);

    tft.setTextSize(1);
    tft.setTextColor(COL_TEXT_MUTED);
    tft.setCursor(32, 96);
    tft.print("1. Open the UNO Q Web Configurator:");

    tft.setTextSize(2);
    tft.setTextColor(ST7793_UnoQ::YELLOW);
    tft.setCursor(32, 114);
    tft.print(webUrl);

    tft.setTextSize(1);
    tft.setTextColor(COL_TEXT_MUTED);
    tft.setCursor(32, 144);
    tft.print("2. Paste your HA Long-Lived Access Token");
    tft.setCursor(32, 158);
    tft.print("   Target HA: ");
    tft.setTextColor(COL_TEXT_MAIN);
    tft.print(haUrl);

    tft.setTextColor(COL_OK);
    tft.setCursor(32, 180);
    tft.print("3. Pick your tiles & hit Save - updates live!");
}

static uint16_t parseHex16(const char *s) {
    if (!s) return COL_WARN;
    if (s[0] == '#') s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    return (uint16_t)strtoul(s, nullptr, 16);
}

static void handleCommand(char *line) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\r' || line[len - 1] == '\n')) {
        line[--len] = '\0';
    }
    if (len == 0) return;

    char *parts[8];
    int n = 0;
    char *p = line;
    parts[n++] = p;
    while (*p && n < 8) {
        if (*p == '|') {
            *p = '\0';
            parts[n++] = p + 1;
        }
        p++;
    }

    const char *cmd = parts[0];
    hostConnected = true;

    if (strcmp(cmd, "PING") == 0) {
        Monitor.println("PONG");
        return;
    }

    if (strcmp(cmd, "HDR") == 0 && n >= 5) {
        haStatus = (uint8_t)atoi(parts[1]);
        strncpy(pageTitle, parts[2], sizeof(pageTitle) - 1);
        pageTitle[sizeof(pageTitle) - 1] = '\0';
        strncpy(pageStr, parts[3], sizeof(pageStr) - 1);
        pageStr[sizeof(pageStr) - 1] = '\0';
        strncpy(clockStr, parts[4], sizeof(clockStr) - 1);
        clockStr[sizeof(clockStr) - 1] = '\0';
        drawHeader(0);
        return;
    }

    if (strcmp(cmd, "CLEAR") == 0) {
        inSetupMode = false;
        for (int i = 0; i < 6; i++) {
            tiles[i].defined = false;
        }
        drawAllTiles();
        return;
    }

    if (strcmp(cmd, "TILE") == 0 && n >= 7) {
        int slot = atoi(parts[1]);
        if (slot < 0 || slot >= 6) return;
        if (inSetupMode) {
            inSetupMode = false;
            drawAllTiles();
        }
        TileState &t = tiles[slot];
        t.defined = (strlen(parts[5]) > 0);
        strncpy(t.icon, parts[2], sizeof(t.icon) - 1);
        t.icon[sizeof(t.icon) - 1] = '\0';
        t.active = (atoi(parts[3]) != 0);
        t.color  = parseHex16(parts[4]);
        strncpy(t.label, parts[5], sizeof(t.label) - 1);
        t.label[sizeof(t.label) - 1] = '\0';
        strncpy(t.value, parts[6], sizeof(t.value) - 1);
        t.value[sizeof(t.value) - 1] = '\0';
        drawTile((uint8_t)slot, false);
        return;
    }

    if (strcmp(cmd, "TOAST") == 0 && n >= 3) {
        toastColor = parseHex16(parts[1]);
        strncpy(toastText, parts[2], sizeof(toastText) - 1);
        toastText[sizeof(toastText) - 1] = '\0';
        drawToast();
        return;
    }

    if (strcmp(cmd, "SETUP") == 0 && n >= 3) {
        drawSetupScreen(parts[1], parts[2]);
        return;
    }
}

static void pollSerialCommands() {
    static char rxBuf[192];
    static size_t rxLen = 0;

    while (Monitor.available()) {
        int c = Monitor.read();
        if (c < 0) break;
        if (c == '\n') {
            rxBuf[rxLen] = '\0';
            handleCommand(rxBuf);
            rxLen = 0;
        } else if (c != '\r' && rxLen + 1 < sizeof(rxBuf)) {
            rxBuf[rxLen++] = (char)c;
        }
    }
}

static void handleTouchAt(int16_t x, int16_t y) {
    char msg[32];

    // Generous top bar hitbox (y <= 44)
    if (y <= BAR_H + 6) {
        if (x >= 250 && x < 330) {
            drawHeader(-1);
            Monitor.println("NAV|PREV");
            delay(80);
            drawHeader(0);
        } else if (x >= 330) {
            drawHeader(1);
            Monitor.println("NAV|NEXT");
            delay(80);
            drawHeader(0);
        } else {
            // Tapping page title/header left side also cycles next page for convenience
            drawHeader(1);
            Monitor.println("NAV|NEXT");
            delay(80);
            drawHeader(0);
        }
        return;
    }

    if (inSetupMode) {
        Monitor.println("TAP|SETUP");
        return;
    }

    // Check 6 tiles
    for (uint8_t i = 0; i < 6; i++) {
        int16_t tx = TILE_X[i % 3];
        int16_t ty = TILE_Y[i / 3];
        if (x >= tx - 3 && x <= tx + TILE_W + 3 && y >= ty - 3 && y <= ty + TILE_H + 3) {
            if (tiles[i].defined) {
                drawTile(i, true);
                snprintf(msg, sizeof(msg), "TAP|%u", (unsigned)i);
                Monitor.println(msg);
                delay(90);
                drawTile(i, false);
            }
            return;
        }
    }
}

void setup() {
    tft.begin();
    tft.setRotation(1); // 400x240 landscape
    tft.fillScreen(COL_BG);
    drawHeader(0);
    drawAllTiles();
    drawToast();

    Bridge.begin();
    Monitor.begin(115200);

    Monitor.println("READY|ST7793|400x240");
}

void loop() {
    static unsigned long lastReady = 0;
    static bool wasPressed = false;
    static unsigned long lastTapMs = 0;

    pollSerialCommands();

    if (!hostConnected && millis() - lastReady >= 2000) {
        lastReady = millis();
        Monitor.println("READY|ST7793|400x240");
    }

    Touch_UnoQ::Point pt = touch.readPoint();
    if (pt.touched) {
        if (!wasPressed && (millis() - lastTapMs >= 220)) {
            wasPressed = true;
            lastTapMs = millis();
            handleTouchAt(pt.x, pt.y);
        }
    } else {
        wasPressed = false;
    }

    delay(15);
}
