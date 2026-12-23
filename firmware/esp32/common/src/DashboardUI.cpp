#include "DashboardUI.h"
#include <cstring>
#include <cstdlib>

bool DashboardUI::begin(LGFX_Display *gfx) {
    _gfx = gfx;
    if (!_gfx) return false;

    auto depth = _gfx->getColorDepth();
    _headerSpr.setPsram(true);
    _headerSpr.setColorDepth(depth);
    _headerSpr.createSprite(SCREEN_W, BAR_H);

    _tileSpr.setPsram(true);
    _tileSpr.setColorDepth(depth);
    _tileSpr.createSprite(TILE_W, TILE_H);

    _toastSpr.setPsram(true);
    _toastSpr.setColorDepth(depth);
    _toastSpr.createSprite(SCREEN_W, TOAST_H);

    _gfx->fillScreen(COL_BG);
    _view = ScreenView::DASHBOARD;
    drawHeader(0);
    drawAllTiles();
    drawToast();
    return true;
}

uint16_t DashboardUI::parseHex16(const char *s, uint16_t fallback) {
    if (!s || !*s) return fallback;
    if (s[0] == '#') s++;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    char *end = nullptr;
    unsigned long v = strtoul(s, &end, 16);
    if (end == s) return fallback;
    return (uint16_t)v;
}

void DashboardUI::setHeader(uint8_t haStatus, const char *title, const char *pageStr,
                            const char *clockStr, uint8_t brightnessPct,
                            bool wifiConnected, int32_t wifiRssi, bool dndActive,
                            uint8_t voiceHeaderState) {
    _haStatus = haStatus;
    _brightnessPct = brightnessPct;
    _wifiConnected = wifiConnected;
    _wifiRssi = wifiRssi;
    _dndActive = dndActive;
    _voiceHdrState = voiceHeaderState;
    if (title) {
        strncpy(_pageTitle, title, sizeof(_pageTitle) - 1);
        _pageTitle[sizeof(_pageTitle) - 1] = '\0';
    }
    if (pageStr) {
        strncpy(_pageStr, pageStr, sizeof(_pageStr) - 1);
        _pageStr[sizeof(_pageStr) - 1] = '\0';
    }
    if (clockStr) {
        strncpy(_clockStr, clockStr, sizeof(_clockStr) - 1);
        _clockStr[sizeof(_clockStr) - 1] = '\0';
    }
    if (_view == ScreenView::DASHBOARD || _view == ScreenView::SETUP) {
        drawHeader(0);
    } else if (_view == ScreenView::SETTINGS_MENU) {
        drawSettingsHeader(tr(_lang, "Settings", "设置"), tr(_lang, "ALARM ONLY", "仅闹钟"));
    } else if (_view == ScreenView::SETTINGS_WIFI) {
        drawSettingsHeader(tr(_lang, "Set Wi-Fi", "Wi-Fi 设置"));
    } else if (_view == ScreenView::SETTINGS_HA) {
        drawSettingsHeader(tr(_lang, "Set Home Assistant", "Home Assistant 设置"));
    } else if (_view == ScreenView::SETTINGS_UM) {
        drawSettingsHeader(tr(_lang, "Set UniversalMesh", "UniversalMesh 设置"));
    } else if (_view == ScreenView::SETTINGS_DEVICE) {
        drawSettingsHeader(tr(_lang, "Device Settings", "设备设置"), tr(_lang, "中文", "EN"));
    }
}

void DashboardUI::setToast(const char *msg, uint16_t color, const char *rightHint) {
    _toastColor = color;
    if (msg) {
        strncpy(_toastText, msg, sizeof(_toastText) - 1);
        _toastText[sizeof(_toastText) - 1] = '\0';
    }
    if (rightHint) {
        strncpy(_toastRight, rightHint, sizeof(_toastRight) - 1);
        _toastRight[sizeof(_toastRight) - 1] = '\0';
    }
    if (_view != ScreenView::KEYBOARD && _view != ScreenView::EMERGENCY_112) {
        drawToast();
    }
}

void DashboardUI::clearTiles() {
    _view = ScreenView::DASHBOARD;
    for (uint8_t i = 0; i < TILE_COUNT; i++) {
        _tiles[i] = TileView{};
    }
    drawHeader(0);
    drawAllTiles();
    drawToast();
}

void DashboardUI::setTile(uint8_t slot, const TileView &tv) {
    if (slot >= TILE_COUNT) return;
    _tiles[slot] = tv;
    if (_view == ScreenView::DASHBOARD) {
        drawTile(slot, false);
    }
}

void DashboardUI::drawSunIcon(LovyanGFX &c, int16_t cx, int16_t cy, uint16_t fg) {
    c.fillCircle(cx, cy, 5, fg);
    const int8_t dx[8] = {0, 7, 10, 7, 0, -7, -10, -7};
    const int8_t dy[8] = {-10, -7, 0, 7, 10, 7, 0, -7};
    for (int i = 0; i < 8; i++) {
        c.drawLine(cx + dx[i] * 7 / 10, cy + dy[i] * 7 / 10, cx + dx[i], cy + dy[i], fg);
    }
}

void DashboardUI::drawGearIcon(LovyanGFX &c, int16_t cx, int16_t cy, uint16_t fg, uint16_t bg) {
    // 8 gear teeth + outer ring + center hole
    const int8_t dx[8] = {0, 8, 11, 8, 0, -8, -11, -8};
    const int8_t dy[8] = {-11, -8, 0, 8, 11, 8, 0, -8};
    for (int i = 0; i < 8; i++) {
        c.fillCircle(cx + dx[i], cy + dy[i], 3, fg);
    }
    c.fillCircle(cx, cy, 9, fg);
    c.fillCircle(cx, cy, 4, bg);
}

void DashboardUI::drawWifiIcon(LovyanGFX &c, int16_t cx, int16_t cy, uint16_t fg, uint16_t bg) {
    c.fillCircle(cx, cy + 16, 4, fg);
    c.drawArc(cx, cy + 16, 11, 14, 225, 315, fg);
    c.drawArc(cx, cy + 16, 20, 23, 225, 315, fg);
    c.drawArc(cx, cy + 16, 29, 32, 225, 315, fg);
    (void)bg;
}

void DashboardUI::drawMiniWifiIcon(LovyanGFX &c, int16_t cx, int16_t cy, bool connected, int32_t rssi) {
    int16_t baseY = cy + 9;
    if (!connected) {
        c.fillCircle(cx, baseY, 2, COL_ERR);
        c.drawArc(cx, baseY, 6, 8, 225, 315, COL_BORDER_OFF);
        c.drawArc(cx, baseY, 11, 13, 225, 315, COL_BORDER_OFF);
        c.drawArc(cx, baseY, 16, 18, 225, 315, COL_BORDER_OFF);
        c.drawWideLine(cx - 12, cy - 9, cx + 12, cy + 11, 2, COL_ERR);
        return;
    }
    int bars = (rssi > -62) ? 3 : ((rssi > -75) ? 2 : 1);
    uint16_t col = (bars == 3) ? COL_OK : ((bars == 2) ? COL_CYAN : COL_WARN);
    c.fillCircle(cx, baseY, 2, col);
    c.drawArc(cx, baseY, 6,  8,  225, 315, (bars >= 1) ? col : COL_BORDER_OFF);
    c.drawArc(cx, baseY, 11, 13, 225, 315, (bars >= 2) ? col : COL_BORDER_OFF);
    c.drawArc(cx, baseY, 16, 18, 225, 315, (bars >= 3) ? col : COL_BORDER_OFF);
}

void DashboardUI::drawMoonIcon(LovyanGFX &c, int16_t cx, int16_t cy, int16_t r, uint16_t fg, uint16_t bg) {
    c.fillCircle(cx, cy, r, fg);
    c.fillCircle(cx + (r * 45) / 100, cy - (r * 25) / 100, (r * 82) / 100, bg);
}

void DashboardUI::drawMicIcon(LovyanGFX &c, int16_t cx, int16_t cy, uint16_t fg, bool muted) {
    // Capsule body
    c.fillRoundRect(cx - 5, cy - 12, 10, 15, 5, fg);
    // U-cradle
    c.drawArc(cx, cy - 2, 8, 9, 0, 180, fg);
    // Stand & base
    c.fillRect(cx - 1, cy + 7, 2, 5, fg);
    c.fillRect(cx - 6, cy + 11, 12, 2, fg);
    if (muted) {
        c.drawWideLine(cx - 10, cy - 10, cx + 10, cy + 10, 2, COL_ERR);
    }
}

void DashboardUI::drawMeshIcon(LovyanGFX &c, int16_t cx, int16_t cy, uint16_t fg) {
    int16_t x0 = cx,      y0 = cy - 18;
    int16_t x1 = cx - 20, y1 = cy + 12;
    int16_t x2 = cx + 20, y2 = cy + 12;
    int16_t x3 = cx,      y3 = cy + 2;

    c.drawWideLine(x0, y0, x1, y1, 2, fg);
    c.drawWideLine(x0, y0, x2, y2, 2, fg);
    c.drawWideLine(x1, y1, x2, y2, 2, fg);
    c.drawWideLine(x0, y0, x3, y3, 2, fg);
    c.drawWideLine(x1, y1, x3, y3, 2, fg);
    c.drawWideLine(x2, y2, x3, y3, 2, fg);

    c.fillCircle(x0, y0, 6, fg);
    c.fillCircle(x1, y1, 6, fg);
    c.fillCircle(x2, y2, 6, fg);
    c.fillCircle(x3, y3, 5, TFT_WHITE);
}

void DashboardUI::drawIcon(LovyanGFX &c, const char *icon, int16_t cx, int16_t cy,
                           uint16_t fg, uint16_t bg) {
    if (strcmp(icon, "light") == 0) {
        c.fillCircle(cx, cy - 6, 17, fg);
        c.fillRoundRect(cx - 8, cy + 9, 17, 10, 3, fg);
        c.fillRect(cx - 6, cy + 21, 13, 3, fg);
        c.fillCircle(cx - 5, cy - 11, 4, bg);
    } else if (strcmp(icon, "switch") == 0 || strcmp(icon, "power") == 0) {
        c.fillCircle(cx, cy + 2, 19, fg);
        c.fillCircle(cx, cy + 2, 14, bg);
        c.fillRect(cx - 8, cy - 20, 17, 15, bg);
        c.fillRoundRect(cx - 3, cy - 20, 6, 22, 2, fg);
    } else if (strcmp(icon, "scene") == 0 || strcmp(icon, "star") == 0) {
        c.fillTriangle(cx, cy - 21, cx - 17, cy + 12, cx + 17, cy + 12, fg);
        c.fillTriangle(cx, cy + 21, cx - 17, cy - 12, cx + 17, cy - 12, fg);
    } else if (strcmp(icon, "climate") == 0 || strcmp(icon, "temp") == 0) {
        c.fillRoundRect(cx - 8, cy - 21, 16, 30, 8, fg);
        c.fillRoundRect(cx - 4, cy - 17, 8, 22, 4, bg);
        c.fillCircle(cx, cy + 12, 11, fg);
        c.fillRect(cx - 3, cy - 8, 6, 20, fg);
    } else if (strcmp(icon, "media") == 0 || strcmp(icon, "play") == 0) {
        c.fillTriangle(cx - 13, cy - 19, cx - 13, cy + 19, cx + 19, cy, fg);
    } else if (strcmp(icon, "sensor") == 0 || strcmp(icon, "gauge") == 0) {
        c.fillCircle(cx, cy + 4, 19, fg);
        c.fillCircle(cx, cy + 4, 14, bg);
        c.fillRect(cx - 20, cy + 11, 41, 14, bg);
        c.drawWideLine(cx, cy + 6, cx + 11, cy - 9, 3, fg);
        c.fillCircle(cx, cy + 6, 4, fg);
    } else if (strcmp(icon, "lock") == 0) {
        c.fillRoundRect(cx - 12, cy - 20, 24, 22, 10, fg);
        c.fillRoundRect(cx - 7, cy - 15, 14, 15, 6, bg);
        c.fillRoundRect(cx - 17, cy - 3, 34, 23, 5, fg);
        c.fillCircle(cx, cy + 8, 4, bg);
    } else if (strcmp(icon, "cover") == 0 || strcmp(icon, "blinds") == 0) {
        // Window frame + horizontal slats (MotionBlinds)
        c.drawRoundRect(cx - 18, cy - 19, 36, 38, 4, fg);
        c.fillRect(cx - 18, cy - 19, 36, 7, fg);
        c.fillRect(cx - 14, cy - 8, 28, 4, fg);
        c.fillRect(cx - 14, cy - 1, 28, 4, fg);
        c.fillRect(cx - 14, cy + 6, 28, 4, fg);
        c.drawFastVLine(cx + 10, cy - 12, 26, fg);
        c.fillCircle(cx + 10, cy + 14, 3, fg);
    } else if (strcmp(icon, "fan") == 0) {
        c.fillCircle(cx, cy, 5, fg);
        c.fillCircle(cx, cy - 14, 8, fg);
        c.fillCircle(cx, cy + 14, 8, fg);
        c.fillCircle(cx - 14, cy, 8, fg);
        c.fillCircle(cx + 14, cy, 8, fg);
        c.fillCircle(cx, cy, 3, bg);
    } else {
        c.fillTriangle(cx, cy - 20, cx - 21, cy, cx + 21, cy, fg);
        c.fillRoundRect(cx - 14, cy - 1, 28, 20, 2, fg);
        c.fillRoundRect(cx - 5, cy + 5, 10, 14, 2, bg);
    }
}

void DashboardUI::drawClippedText(LovyanGFX &canvas, const char *txt, int16_t x, int16_t y,
                                  int16_t maxW, textdatum_t datum, uint16_t color) {
    if (!txt) return;
    char buf[128];
    strncpy(buf, txt, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    if (maxW > 12 && canvas.textWidth(buf) > maxW) {
        size_t len = strlen(buf);
        while (len > 1) {
            len--;
            buf[len] = '\0';
            char cand[132];
            snprintf(cand, sizeof(cand), "%s..", buf);
            if (canvas.textWidth(cand) <= maxW) {
                strncpy(buf, cand, sizeof(buf) - 1);
                buf[sizeof(buf) - 1] = '\0';
                break;
            }
        }
    }
    canvas.setTextDatum(datum);
    canvas.setTextColor(color);
    canvas.drawString(buf, x, y);
}

static bool hasUtf8NonAscii(const char *s) {
    if (!s) return false;
    while (*s) {
        if ((uint8_t)(*s) >= 0x80) return true;
        s++;
    }
    return false;
}

void DashboardUI::drawButton(int16_t x, int16_t y, int16_t w, int16_t h, const char *label,
                             uint16_t bg, uint16_t fg, uint16_t border, bool bigFont) {
    _gfx->fillRoundRect(x, y, w, h, 10, bg);
    _gfx->drawRoundRect(x, y, w, h, 10, border);
    int16_t maxW = w - 10;
    if (hasUtf8NonAscii(label)) {
        _gfx->setFont(&fonts::efontCN_16);
    } else {
        const lgfx::IFont *f = bigFont ? (const lgfx::IFont *)&fonts::FreeSansBold12pt7b
                                       : (const lgfx::IFont *)&fonts::FreeSansBold9pt7b;
        _gfx->setFont(f);
        if (bigFont && _gfx->textWidth(label) > maxW) {
            _gfx->setFont(&fonts::FreeSansBold9pt7b);
        }
        if (_gfx->textWidth(label) > maxW) {
            _gfx->setFont(&fonts::FreeSans9pt7b);
        }
        if (_gfx->textWidth(label) > maxW) {
            _gfx->setFont(&fonts::Font2);
        }
    }
    drawClippedText(*_gfx, label, x + w / 2, y + h / 2, maxW, middle_center, fg);
}

void DashboardUI::drawBadge(int16_t x, int16_t y, int16_t w, int16_t h, const char *label,
                            uint16_t bg, uint16_t fg) {
    _gfx->fillRoundRect(x, y, w, h, h / 2, bg);
    int16_t maxW = w - 12;
    if (hasUtf8NonAscii(label)) {
        _gfx->setFont(&fonts::efontCN_16);
    } else {
        _gfx->setFont(&fonts::FreeSansBold9pt7b);
        if (_gfx->textWidth(label) > maxW) {
            _gfx->setFont(&fonts::FreeSans9pt7b);
        }
        if (_gfx->textWidth(label) > maxW) {
            _gfx->setFont(&fonts::Font2);
        }
    }
    drawClippedText(*_gfx, label, x + w / 2, y + h / 2, maxW, middle_center, fg);
}

void DashboardUI::drawHeader(int8_t navHighlight) {
    if (!_gfx) return;
    _headerSpr.fillScreen(COL_BAR);
    _headerSpr.drawFastHLine(0, BAR_H - 1, SCREEN_W, COL_BORDER_OFF);
    _headerSpr.drawFastHLine(0, BAR_H - 2, SCREEN_W, COL_BORDER_OFF);

    // Status dot
    uint16_t dotCol = (_haStatus == 2) ? COL_OK : ((_haStatus == 1) ? COL_WARN : COL_ERR);
    _headerSpr.fillCircle(22, BAR_H / 2, 8, dotCol);

    // Page title (clipped cleanly before clock at x=246)
    _headerSpr.setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(_headerSpr, _pageTitle, 40, BAR_H / 2, 198, middle_left, COL_TEXT_MAIN);

    // Clock (center-left at x=298)
    _headerSpr.setFont(&fonts::FreeSansBold18pt7b);
    _headerSpr.setTextDatum(middle_center);
    _headerSpr.setTextColor(COL_CYAN);
    _headerSpr.drawString(_clockStr, 298, BAR_H / 2 + 1);

    // Live Wi-Fi signal indicator + optional DnD moon indicator
    drawMiniWifiIcon(_headerSpr, _dndActive ? 368 : 384, BAR_H / 2 + 1, _wifiConnected, _wifiRssi);
    if (_dndActive) {
        drawMoonIcon(_headerSpr, 400, BAR_H / 2, 9, COL_PURPLE, COL_BAR);
    }

    // Microphone ("Okay Nabu" / Push-to-Talk) button
#if 1
    if (DisplayHardware::HAS_AUDIO) {
        uint16_t micBg = (_voiceHdrState == 2) ? COL_OK : ((navHighlight == 4) ? COL_CYAN : COL_BG);
        uint16_t micFg = (_voiceHdrState == 2) ? TFT_BLACK
                       : ((_voiceHdrState == 1) ? COL_OK
                       : ((_voiceHdrState == 3) ? COL_WARN : COL_TEXT_MUTED));
        uint16_t micBorder = (_voiceHdrState == 1 || _voiceHdrState == 2) ? COL_OK : COL_BORDER_OFF;
        _headerSpr.fillRoundRect(MIC_X, NAV_Y, MIC_W, NAV_H, 10, micBg);
        _headerSpr.drawRoundRect(MIC_X, NAV_Y, MIC_W, NAV_H, 10, micBorder);
        drawMicIcon(_headerSpr, MIC_X + MIC_W / 2, NAV_Y + NAV_H / 2, micFg, _voiceHdrState == 0);
    }
#endif

    // Settings gear button
    uint16_t setBg = (navHighlight == 3) ? COL_CYAN : COL_BG;
    uint16_t setFg = (navHighlight == 3) ? TFT_BLACK : COL_TEXT_MAIN;
    _headerSpr.fillRoundRect(SET_X, NAV_Y, SET_W, NAV_H, 10, setBg);
    _headerSpr.drawRoundRect(SET_X, NAV_Y, SET_W, NAV_H, 10, COL_BORDER_OFF);
    drawGearIcon(_headerSpr, SET_X + SET_W / 2, NAV_Y + NAV_H / 2, setFg, setBg);

    // Brightness sun button
    uint16_t briBg = (navHighlight == 2) ? COL_CYAN : COL_BG;
    uint16_t briFg = (navHighlight == 2) ? TFT_BLACK : COL_WARN;
    _headerSpr.fillRoundRect(BRI_X, NAV_Y, BRI_W, NAV_H, 10, briBg);
    _headerSpr.drawRoundRect(BRI_X, NAV_Y, BRI_W, NAV_H, 10, COL_BORDER_OFF);
    drawSunIcon(_headerSpr, BRI_X + BRI_W / 2, NAV_Y + NAV_H / 2, briFg);

    // < Prev button
    uint16_t prevBg = (navHighlight < 0) ? COL_CYAN : COL_BORDER_OFF;
    uint16_t prevFg = (navHighlight < 0) ? TFT_BLACK : COL_TEXT_MAIN;
    _headerSpr.fillRoundRect(PREV_X, NAV_Y, PREV_W, NAV_H, 10, prevBg);
    _headerSpr.drawRoundRect(PREV_X, NAV_Y, PREV_W, NAV_H, 10, COL_TEXT_MUTED);
    _headerSpr.setFont(&fonts::FreeSansBold12pt7b);
    _headerSpr.setTextDatum(middle_center);
    _headerSpr.setTextColor(prevFg);
    _headerSpr.drawString("<", PREV_X + PREV_W / 2, NAV_Y + NAV_H / 2);

    // Page indicator
    _headerSpr.setFont(&fonts::FreeSansBold9pt7b);
    _headerSpr.setTextColor(COL_TEXT_MAIN);
    _headerSpr.drawString(_pageStr, (PREV_X + PREV_W + NEXT_X) / 2, NAV_Y + NAV_H / 2);

    // > Next button
    uint16_t nextBg = (navHighlight == 1) ? COL_CYAN : COL_BORDER_OFF;
    uint16_t nextFg = (navHighlight == 1) ? TFT_BLACK : COL_TEXT_MAIN;
    _headerSpr.fillRoundRect(NEXT_X, NAV_Y, NEXT_W, NAV_H, 10, nextBg);
    _headerSpr.drawRoundRect(NEXT_X, NAV_Y, NEXT_W, NAV_H, 10, COL_TEXT_MUTED);
    _headerSpr.setFont(&fonts::FreeSansBold12pt7b);
    _headerSpr.setTextColor(nextFg);
    _headerSpr.drawString(">", NEXT_X + NEXT_W / 2, NAV_Y + NAV_H / 2);

    _headerSpr.pushSprite(_gfx, 0, 0);
}

void DashboardUI::drawSettingsHeader(const char *title, const char *rightBtn) {
    if (!_gfx) return;
    _headerSpr.fillScreen(COL_BAR);
    _headerSpr.drawFastHLine(0, BAR_H - 1, SCREEN_W, COL_BORDER_OFF);
    _headerSpr.drawFastHLine(0, BAR_H - 2, SCREEN_W, COL_BORDER_OFF);

    // Back button
    _headerSpr.fillRoundRect(14, 10, 120, 44, 10, COL_BORDER_OFF);
    _headerSpr.drawRoundRect(14, 10, 120, 44, 10, COL_TEXT_MUTED);
    _headerSpr.setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                              : (const lgfx::IFont *)&fonts::FreeSansBold12pt7b);
    _headerSpr.setTextDatum(middle_center);
    _headerSpr.setTextColor(COL_TEXT_MAIN);
    _headerSpr.drawString(tr(_lang, "< Back", "< 返回"), 74, 32);

    // Centered Title (clipped between Back and right button/clock)
    _headerSpr.setFont(hasUtf8NonAscii(title) ? (const lgfx::IFont *)&fonts::efontCN_16
                                              : (const lgfx::IFont *)&fonts::FreeSansBold12pt7b);
    drawClippedText(_headerSpr, title, SCREEN_W / 2, 32, 480, middle_center, COL_CYAN);

    if (rightBtn && *rightBtn) {
        _headerSpr.fillRoundRect(SCREEN_W - 134, 10, 120, 44, 10, COL_BORDER_OFF);
        _headerSpr.drawRoundRect(SCREEN_W - 134, 10, 120, 44, 10, COL_CYAN);
        _headerSpr.setFont(hasUtf8NonAscii(rightBtn) ? (const lgfx::IFont *)&fonts::efontCN_16
                                                     : (const lgfx::IFont *)&fonts::FreeSansBold9pt7b);
        _headerSpr.setTextDatum(middle_center);
        _headerSpr.setTextColor(COL_CYAN);
        _headerSpr.drawString(rightBtn, SCREEN_W - 74, 32);
    } else {
        _headerSpr.setFont(&fonts::FreeSansBold12pt7b);
        _headerSpr.setTextDatum(middle_right);
        _headerSpr.setTextColor(COL_TEXT_MUTED);
        _headerSpr.drawString(_clockStr, SCREEN_W - 20, 32);
    }

    _headerSpr.pushSprite(_gfx, 0, 0);
}

void DashboardUI::drawSliderBar(int16_t x, int16_t y, int16_t w, int16_t h, float frac,
                                uint16_t fillCol, const char *leftLbl, const char *rightVal) {
    if (!_gfx) return;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;

    int16_t r = h / 2;
    _gfx->fillRoundRect(x, y, w, h, r, COL_BG);
    _gfx->drawRoundRect(x, y, w, h, r, COL_BORDER_OFF);

    int16_t innerW = w - 8;
    int16_t fillW = (int16_t)roundf(innerW * frac);
    if (fillW > 8) {
        _gfx->fillRoundRect(x + 4, y + 4, fillW, h - 8, (h - 8) / 2, fillCol);
    }

    // Thumb knob
    int16_t thumbX = x + 4 + constrain(fillW, 12, innerW - 12);
    _gfx->fillCircle(thumbX, y + h / 2, (h - 14) / 2, TFT_WHITE);

    if (leftLbl && *leftLbl) {
        _gfx->setFont(&fonts::FreeSansBold9pt7b);
        _gfx->setTextDatum(middle_left);
        _gfx->setTextColor(frac > 0.35f ? TFT_BLACK : COL_TEXT_MAIN);
        _gfx->drawString(leftLbl, x + 22, y + h / 2);
    }
    if (rightVal && *rightVal) {
        _gfx->setFont(&fonts::FreeSansBold12pt7b);
        _gfx->setTextDatum(middle_right);
        _gfx->setTextColor(frac > 0.82f ? TFT_BLACK : COL_TEXT_MAIN);
        _gfx->drawString(rightVal, x + w - 22, y + h / 2);
    }
}

void DashboardUI::drawTile(uint8_t slot, bool highlight) {
    if (!_gfx || slot >= TILE_COUNT) return;
    int16_t x = TILE_X[slot % TILE_COLS];
    int16_t y = TILE_Y[slot / TILE_COLS];
    const TileView &t = _tiles[slot];

    _tileSpr.fillScreen(COL_BG);

    if (!t.defined) {
        _tileSpr.fillRoundRect(0, 0, TILE_W, TILE_H, 14, COL_BG);
        _tileSpr.drawRoundRect(0, 0, TILE_W, TILE_H, 14, COL_BORDER_OFF);
        // Subtle "+" hint to tap and add/configure a tile right on screen
        _tileSpr.fillRect(TILE_W / 2 - 12, TILE_H / 2 - 2, 25, 4, COL_BORDER_OFF);
        _tileSpr.fillRect(TILE_W / 2 - 2, TILE_H / 2 - 12, 4, 25, COL_BORDER_OFF);
        _tileSpr.pushSprite(_gfx, x, y);
        return;
    }

    uint16_t bg     = t.active ? t.color : COL_CARD_OFF;
    uint16_t border = highlight ? TFT_WHITE : (t.active ? TFT_WHITE : COL_BORDER_OFF);
    uint16_t fgMain = t.active ? TFT_BLACK : COL_TEXT_MAIN;
    uint16_t fgSub  = t.active ? 0x18E3 : COL_TEXT_MUTED;
    uint16_t iconFg = t.active ? TFT_BLACK : t.color;

    _tileSpr.fillRoundRect(0, 0, TILE_W, TILE_H, 14, bg);
    _tileSpr.drawRoundRect(0, 0, TILE_W, TILE_H, 14, border);
    if (highlight || t.active) {
        _tileSpr.drawRoundRect(1, 1, TILE_W - 2, TILE_H - 2, 13, border);
    }

    // Subtle slider/popup dots indicator in top-right for interactive cards (blinds/airco/dimmers)
    if (t.hasPopup) {
        uint16_t dotCol = t.active ? 0x2104 : COL_TEXT_MUTED;
        _tileSpr.fillCircle(TILE_W - 24, 14, 2, dotCol);
        _tileSpr.fillCircle(TILE_W - 17, 14, 2, dotCol);
        _tileSpr.fillCircle(TILE_W - 10, 14, 2, dotCol);
    }

    // Optional small mode badge in top-left (e.g. COOL, HEAT, OPEN)
    if (t.subBadge[0] != '\0') {
        _tileSpr.setFont(&fonts::Font0);
        _tileSpr.setTextDatum(top_left);
        _tileSpr.setTextColor(t.active ? 0x18E3 : COL_TEXT_MUTED);
        _tileSpr.drawString(t.subBadge, 11, 10);
    }

    drawIcon(_tileSpr, t.icon, TILE_W / 2, t.hasLevel ? 42 : 46, iconFg, bg);

    _tileSpr.setFont(&fonts::FreeSans9pt7b);
    _tileSpr.setTextDatum(middle_center);
    _tileSpr.setTextColor(fgMain);
    char lbl[20];
    strncpy(lbl, t.label, sizeof(lbl) - 1);
    lbl[sizeof(lbl) - 1] = '\0';
    while (strlen(lbl) > 3 && _tileSpr.textWidth(lbl) > TILE_W - 14) {
        lbl[strlen(lbl) - 1] = '\0';
    }
    _tileSpr.drawString(lbl, TILE_W / 2, t.hasLevel ? 88 : 97);

    _tileSpr.setFont(&fonts::FreeSansBold18pt7b);
    if (_tileSpr.textWidth(t.value) > TILE_W - 16) {
        _tileSpr.setFont(&fonts::FreeSansBold12pt7b);
    }
    if (_tileSpr.textWidth(t.value) > TILE_W - 16) {
        _tileSpr.setFont(&fonts::FreeSansBold9pt7b);
    }
    _tileSpr.setTextColor(t.active ? fgSub : COL_TEXT_MAIN);
    _tileSpr.drawString(t.value, TILE_W / 2, t.hasLevel ? 122 : 136);

    // Inline slider/level progress bar at bottom of card (MotionBlinds, Dimmers, Airco, Fans)
    if (t.hasLevel) {
        int16_t bx = 14, by = TILE_H - 22, bw = TILE_W - 28, bh = 10;
        uint16_t trackCol = t.active ? 0x2104 : COL_BG;
        uint16_t barCol   = t.active ? TFT_WHITE : t.color;
        _tileSpr.fillRoundRect(bx, by, bw, bh, 5, trackCol);
        int16_t fw = (int16_t)((bw * constrain((int)t.levelPct, 0, 100)) / 100);
        if (fw > 4) {
            _tileSpr.fillRoundRect(bx, by, fw, bh, 5, barCol);
        }
    }

    _tileSpr.pushSprite(_gfx, x, y);
}

void DashboardUI::drawAllTiles() {
    if (!_gfx) return;
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);
    for (uint8_t i = 0; i < TILE_COUNT; i++) {
        drawTile(i, false);
    }
}

void DashboardUI::drawToast() {
    if (!_gfx) return;
    _toastSpr.fillScreen(COL_BG);
    _toastSpr.drawFastHLine(0, 0, SCREEN_W, COL_BORDER_OFF);

    _toastSpr.setFont(&fonts::FreeSans9pt7b);
    int16_t rightW = 0;
    if (_toastRight[0] != '\0') {
        drawClippedText(_toastSpr, _toastRight, SCREEN_W - 18, TOAST_H / 2 + 1, 280, middle_right, COL_TEXT_MUTED);
        rightW = min((int16_t)280, (int16_t)_toastSpr.textWidth(_toastRight)) + 20;
    }
    int16_t maxLeftW = SCREEN_W - 36 - rightW;
    _toastSpr.setFont(hasUtf8NonAscii(_toastText) ? (const lgfx::IFont *)&fonts::efontCN_16
                                                 : (const lgfx::IFont *)&fonts::FreeSans9pt7b);
    drawClippedText(_toastSpr, _toastText, 18, TOAST_H / 2 + 1, maxLeftW, middle_left, _toastColor);

    _toastSpr.pushSprite(_gfx, 0, TOAST_Y);
}

void DashboardUI::drawSetupScreen(bool apMode, const char *apSsid, const char *apPass,
                                  const char *webUrl, const char *haUrl) {
    if (!_gfx) return;
    _view = ScreenView::SETUP;
    drawHeader(0);
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    const int16_t cx = 44, cy = 84, cw = 712, ch = 338;
    _gfx->fillRoundRect(cx, cy, cw, ch, 18, COL_CARD_OFF);
    _gfx->drawRoundRect(cx, cy, cw, ch, 18, COL_CYAN);
    _gfx->drawRoundRect(cx + 1, cy + 1, cw - 2, ch - 2, 17, COL_CYAN);

    _gfx->setFont(&fonts::FreeSansBold18pt7b);
    drawClippedText(*_gfx, apMode ? "Wi-Fi & Home Assistant Setup" : "Connect Home Assistant",
                    SCREEN_W / 2, cy + 44, cw - 40, middle_center, COL_CYAN);

    const int16_t maxBodyW = cw - 68;
    if (apMode) {
        _gfx->setFont(&fonts::FreeSans12pt7b);
        drawClippedText(*_gfx, "1. Join setup Wi-Fi (or tap Gear icon above):", cx + 34, cy + 104, maxBodyW, middle_left, COL_TEXT_MUTED);

        char wifiLine[80];
        snprintf(wifiLine, sizeof(wifiLine), "SSID: %s   |   Pass: %s", apSsid, apPass);
        _gfx->setFont(&fonts::FreeSansBold12pt7b);
        drawClippedText(*_gfx, wifiLine, cx + 48, cy + 144, maxBodyW - 14, middle_left, COL_YELLOW);

        _gfx->setFont(&fonts::FreeSans12pt7b);
        drawClippedText(*_gfx, "2. Open the built-in Web Configurator:", cx + 34, cy + 196, maxBodyW, middle_left, COL_TEXT_MUTED);

        _gfx->setFont(&fonts::FreeSansBold18pt7b);
        drawClippedText(*_gfx, webUrl, cx + 48, cy + 238, maxBodyW - 14, middle_left, COL_CYAN);

        _gfx->setFont(&fonts::FreeSans12pt7b);
        drawClippedText(*_gfx, "3. Or tap the Gear icon to configure on screen!", cx + 34, cy + 294, maxBodyW, middle_left, COL_OK);
    } else {
        _gfx->setFont(&fonts::FreeSans12pt7b);
        drawClippedText(*_gfx, "1. Open the Web Configurator in your browser:", cx + 34, cy + 104, maxBodyW, middle_left, COL_TEXT_MUTED);

        _gfx->setFont(&fonts::FreeSansBold18pt7b);
        drawClippedText(*_gfx, webUrl, cx + 48, cy + 148, maxBodyW - 14, middle_left, COL_YELLOW);

        _gfx->setFont(&fonts::FreeSans12pt7b);
        drawClippedText(*_gfx, "2. Paste your HA Long-Lived Access Token", cx + 34, cy + 202, maxBodyW, middle_left, COL_TEXT_MUTED);

        char targetLine[96];
        snprintf(targetLine, sizeof(targetLine), "    Target HA: %s", haUrl ? haUrl : "");
        drawClippedText(*_gfx, targetLine, cx + 34, cy + 238, maxBodyW, middle_left, COL_TEXT_MAIN);

        drawClippedText(*_gfx, "3. Auto-fill tiles or tap Gear for Wi-Fi / Mesh!", cx + 34, cy + 292, maxBodyW, middle_left, COL_OK);
    }
    drawToast();
}

// ============================================================================
// Settings Main Menu (2x2 Grid: Wi-Fi, Home Assistant, UniversalMesh, Device Settings)
// ============================================================================
static String formatSleepShort(uint16_t sec, bool turnOff) {
    if (sec == 0) return "Sleep: Off";
    char b[28];
    if (sec < 60) snprintf(b, sizeof(b), "Sleep: %us (%s)", (unsigned)sec, turnOff ? "Off" : "Dim");
    else snprintf(b, sizeof(b), "Sleep: %um (%s)", (unsigned)(sec / 60), turnOff ? "Off" : "Dim");
    return String(b);
}

void DashboardUI::drawSettingsMenu(const SettingsViewData &d) {
    if (!_gfx) return;
    _view = ScreenView::SETTINGS_MENU;
    drawSettingsHeader(tr(_lang, "Settings", "设置"), tr(_lang, "ALARM ONLY", "仅闹钟"));
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    const int16_t cardW = 370;
    const int16_t cardH = 162;
    const int16_t cx[2] = {22, 408};
    const int16_t cy[2] = {80, 258};
    const int16_t textXOffset = 104;
    const int16_t textMaxW = cardW - textXOffset - 16;

    // --- Card 0 (Top-Left): Set Wi-Fi ---
    _gfx->fillRoundRect(cx[0], cy[0], cardW, cardH, 16, COL_CARD_OFF);
    _gfx->drawRoundRect(cx[0], cy[0], cardW, cardH, 16, d.wifiConnected ? COL_OK : COL_CYAN);
    drawWifiIcon(*_gfx, cx[0] + 52, cy[0] + 68, d.wifiConnected ? COL_OK : COL_CYAN, COL_CARD_OFF);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, "Set Wi-Fi", cx[0] + textXOffset, cy[0] + 32, 130, middle_left, COL_TEXT_MAIN);
    drawBadge(cx[0] + cardW - 128, cy[0] + 18, 114, 28,
              d.wifiConnected ? "Connected" : (d.wifiConnecting ? "Joining" : "AP Mode"),
              d.wifiConnected ? 0x12A5 : 0x71A0,
              d.wifiConnected ? COL_OK : COL_YELLOW);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    String wSsid = d.wifiSsid.isEmpty() ? "SSID: (not set)" : ("SSID: " + ConfigStore::sanitizeAscii(d.wifiSsid, 24));
    drawClippedText(*_gfx, wSsid.c_str(), cx[0] + textXOffset, cy[0] + 74, textMaxW, middle_left, COL_TEXT_MAIN);
    drawClippedText(*_gfx, ("IP: " + d.ipStr).c_str(), cx[0] + textXOffset, cy[0] + 102, textMaxW, middle_left, COL_TEXT_MUTED);
    char sig[36];
    if (d.wifiConnected) snprintf(sig, sizeof(sig), "Ch %u  |  %d dBm", (unsigned)d.wifiChannel, (int)d.rssi);
    else snprintf(sig, sizeof(sig), "Tap to scan & join Wi-Fi");
    drawClippedText(*_gfx, sig, cx[0] + textXOffset, cy[0] + 130, textMaxW, middle_left, COL_CYAN);

    // --- Card 1 (Top-Right): Set Home Assistant ---
    _gfx->fillRoundRect(cx[1], cy[0], cardW, cardH, 16, COL_CARD_OFF);
    _gfx->drawRoundRect(cx[1], cy[0], cardW, cardH, 16, d.haConnected ? COL_OK : COL_WARN);
    drawIcon(*_gfx, "home", cx[1] + 52, cy[0] + 80, d.haConnected ? COL_OK : COL_WARN, COL_CARD_OFF);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, "Home Assist", cx[1] + textXOffset, cy[0] + 32, 146, middle_left, COL_TEXT_MAIN);
    drawBadge(cx[1] + cardW - 120, cy[0] + 18, 106, 28,
              d.haConnected ? "Online" : (d.hasHaToken ? "Offline" : "Setup"),
              d.haConnected ? 0x12A5 : 0x71A0,
              d.haConnected ? COL_OK : COL_YELLOW);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    String shortUrl = ConfigStore::sanitizeAscii(d.haUrl, 36);
    drawClippedText(*_gfx, shortUrl.c_str(), cx[1] + textXOffset, cy[0] + 74, textMaxW, middle_left, COL_TEXT_MAIN);
    char entLine[36];
    if (d.haConnected) snprintf(entLine, sizeof(entLine), "%u entities synced", (unsigned)d.haEntityCount);
    else snprintf(entLine, sizeof(entLine), "Token: %s", d.hasHaToken ? "Saved" : "Not set");
    drawClippedText(*_gfx, entLine, cx[1] + textXOffset, cy[0] + 102, textMaxW, middle_left, COL_TEXT_MUTED);
    drawClippedText(*_gfx, "URL, token & auto-fill", cx[1] + textXOffset, cy[0] + 130, textMaxW, middle_left, COL_CYAN);

    // --- Card 2 (Bottom-Left): Set UniversalMesh ---
    _gfx->fillRoundRect(cx[0], cy[1], cardW, cardH, 16, COL_CARD_OFF);
    _gfx->drawRoundRect(cx[0], cy[1], cardW, cardH, 16, d.mesh.enabled ? COL_PURPLE : COL_BORDER_OFF);
    drawMeshIcon(*_gfx, cx[0] + 52, cy[1] + 82, d.mesh.enabled ? COL_PURPLE : COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, "UniversalMesh", cx[0] + textXOffset, cy[1] + 32, 160, middle_left, COL_TEXT_MAIN);
    drawBadge(cx[0] + cardW - 102, cy[1] + 18, 88, 28,
              d.mesh.enabled ? (d.mesh.registered ? "Joined" : "ON") : "OFF",
              d.mesh.enabled ? 0x12A5 : COL_BORDER_OFF,
              d.mesh.enabled ? COL_OK : COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    char meshLine1[40], meshLine2[40];
    snprintf(meshLine1, sizeof(meshLine1), "%s  |  Ch: %s", d.mesh.nodeName, d.mesh.meshChannel);
    snprintf(meshLine2, sizeof(meshLine2), "RF %u  |  TX:%u  RX:%u", (unsigned)d.mesh.channel,
             (unsigned)d.mesh.txPackets, (unsigned)d.mesh.rxPackets);
    drawClippedText(*_gfx, meshLine1, cx[0] + textXOffset, cy[1] + 74, textMaxW, middle_left, COL_TEXT_MAIN);
    drawClippedText(*_gfx, meshLine2, cx[0] + textXOffset, cy[1] + 102, textMaxW, middle_left, COL_TEXT_MUTED);
    drawClippedText(*_gfx, d.mesh.encrypted ? "Encryption: lowsecc" : "Channel 1 + 112 Alerts",
                    cx[0] + textXOffset, cy[1] + 130, textMaxW, middle_left, COL_PURPLE);

    // --- Card 3 (Bottom-Right): Device Settings (Brightness, Sleep, DnD) ---
    _gfx->fillRoundRect(cx[1], cy[1], cardW, cardH, 16, COL_CARD_OFF);
    _gfx->drawRoundRect(cx[1], cy[1], cardW, cardH, 16, d.dndActiveNow ? COL_PURPLE : COL_WARN);
    drawSunIcon(*_gfx, cx[1] + 44, cy[1] + 70, COL_WARN);
    drawMoonIcon(*_gfx, cx[1] + 66, cy[1] + 96, 12, d.dndActiveNow ? COL_PURPLE : COL_CYAN, COL_CARD_OFF);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, "Device", cx[1] + textXOffset, cy[1] + 32, 120, middle_left, COL_TEXT_MAIN);
    drawBadge(cx[1] + cardW - 118, cy[1] + 18, 104, 28,
              d.dndActiveNow ? "DnD ON" : "Active",
              d.dndActiveNow ? 0x4810 : 0x12A5,
              d.dndActiveNow ? COL_YELLOW : COL_OK);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    char devLine1[36], devLine3[40];
    snprintf(devLine1, sizeof(devLine1), "Brightness: %u%%", (unsigned)d.brightness);
    String devLine2 = formatSleepShort(d.dimTimeoutSec, d.sleepTurnOff);
    if (d.dndEnabled) snprintf(devLine3, sizeof(devLine3), "DnD: Manual ON");
    else if (d.dndSchedule) snprintf(devLine3, sizeof(devLine3), "DnD: Auto %02u:00-%02u:00",
                                     (unsigned)d.dndStartHour, (unsigned)d.dndEndHour);
    else snprintf(devLine3, sizeof(devLine3), "DnD: Off");
    drawClippedText(*_gfx, devLine1, cx[1] + textXOffset, cy[1] + 74, textMaxW, middle_left, COL_TEXT_MAIN);
    drawClippedText(*_gfx, devLine2.c_str(), cx[1] + textXOffset, cy[1] + 102, textMaxW, middle_left, COL_TEXT_MUTED);
    drawClippedText(*_gfx, devLine3, cx[1] + textXOffset, cy[1] + 130, textMaxW, middle_left,
                    d.dndActiveNow ? COL_YELLOW : COL_CYAN);

    drawToast();
}

// ============================================================================
// Subsetting 1: Set Wi-Fi
// ============================================================================
void DashboardUI::drawSettingsWifi(const SettingsViewData &d,
                                   const std::vector<WifiScanItem> &scanList,
                                   bool scanning) {
    if (!_gfx) return;
    _view = ScreenView::SETTINGS_WIFI;
    drawSettingsHeader("Set Wi-Fi");
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    // Left Card: Current Wi-Fi Config
    _gfx->fillRoundRect(20, 80, 372, 344, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(20, 80, 372, 344, 14, COL_BORDER_OFF);

    drawBadge(36, 94, 140, 30,
              d.wifiConnected ? "Connected" : (d.wifiConnecting ? "Connecting" : "AP Mode"),
              d.wifiConnected ? 0x12A5 : 0x71A0,
              d.wifiConnected ? COL_OK : COL_YELLOW);

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString("SSID", 36, 146);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    String ssidShown = d.wifiSsid.isEmpty() ? "(not set)" : ConfigStore::sanitizeAscii(d.wifiSsid, 28);
    drawClippedText(*_gfx, ssidShown.c_str(), 36, 170, 236, middle_left, COL_TEXT_MAIN);
    drawButton(284, 144, 92, 38, "Edit", COL_CYAN, TFT_BLACK, COL_CYAN);

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString("Password", 36, 206);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    _gfx->setTextColor(COL_TEXT_MAIN);
    _gfx->drawString(d.hasWifiPass ? "********" : "(empty)", 36, 230);
    drawButton(284, 204, 92, 38, "Edit", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);

    _gfx->drawFastHLine(36, 260, 340, COL_BORDER_OFF);

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    char line1[48], line2[48];
    snprintf(line1, sizeof(line1), "IP: %s", d.ipStr.c_str());
    snprintf(line2, sizeof(line2), "Channel: %u   |   RSSI: %d dBm",
             (unsigned)d.wifiChannel, d.wifiConnected ? (int)d.rssi : 0);
    _gfx->drawString(line1, 36, 286);
    _gfx->drawString(line2, 36, 316);

    drawButton(36, 356, 162, 50, "Reconnect", COL_OK, TFT_BLACK, COL_OK);
    drawButton(214, 356, 162, 50, "Start AP", COL_BORDER_OFF, COL_YELLOW, COL_WARN);

    // Right Card: Nearby Wi-Fi Networks Scanner
    _gfx->fillRoundRect(408, 80, 372, 344, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(408, 80, 372, 344, 14, COL_BORDER_OFF);

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    _gfx->setTextColor(COL_TEXT_MAIN);
    _gfx->drawString("Nearby Wi-Fi", 424, 110);
    drawButton(668, 92, 96, 38, scanning ? "..." : "Scan", COL_CYAN, TFT_BLACK, COL_CYAN);

    _wifiScanCount = (uint8_t)min((size_t)5, scanList.size());
    if (scanning) {
        _gfx->setTextDatum(middle_center);
        _gfx->setFont(&fonts::FreeSans12pt7b);
        _gfx->setTextColor(COL_WARN);
        _gfx->drawString("Scanning networks...", 594, 260);
    } else if (_wifiScanCount == 0) {
        _gfx->setTextDatum(middle_center);
        _gfx->setFont(&fonts::FreeSans9pt7b);
        _gfx->setTextColor(COL_TEXT_MUTED);
        _gfx->drawString("Tap 'Scan' to list nearby Wi-Fi", 594, 240);
        _gfx->drawString("Tap any network to enter password", 594, 270);
    } else {
        for (uint8_t i = 0; i < _wifiScanCount; i++) {
            int16_t ry = 144 + i * 54;
            _gfx->fillRoundRect(424, ry, 340, 44, 8, COL_BG);
            _gfx->drawRoundRect(424, ry, 340, 44, 8, COL_BORDER_OFF);

            _gfx->setFont(&fonts::FreeSansBold9pt7b);
            String nm = ConfigStore::sanitizeAscii(scanList[i].ssid, 28);
            drawClippedText(*_gfx, nm.c_str(), 438, ry + 22, 224, middle_left, COL_TEXT_MAIN);

            char rssiBuf[16];
            snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", (int)scanList[i].rssi);
            _gfx->setFont(&fonts::FreeSans9pt7b);
            _gfx->setTextDatum(middle_right);
            _gfx->setTextColor(scanList[i].rssi > -65 ? COL_OK : COL_WARN);
            _gfx->drawString(rssiBuf, 752, ry + 22);
        }
    }

    drawToast();
}

// ============================================================================
// Subsetting 2: Set Home Assistant
// ============================================================================
void DashboardUI::drawSettingsHA(const SettingsViewData &d) {
    if (!_gfx) return;
    _view = ScreenView::SETTINGS_HA;
    drawSettingsHeader("Set Home Assistant");
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    _gfx->fillRoundRect(28, 82, 744, 340, 16, COL_CARD_OFF);
    _gfx->drawRoundRect(28, 82, 744, 340, 16, COL_BORDER_OFF);

    char badgeTxt[40];
    if (d.haConnected) {
        snprintf(badgeTxt, sizeof(badgeTxt), "Connected (%u entities)", (unsigned)d.haEntityCount);
    } else {
        strncpy(badgeTxt, d.haStatusMsg.c_str(), sizeof(badgeTxt) - 1);
        badgeTxt[sizeof(badgeTxt) - 1] = '\0';
    }
    drawBadge(48, 98, 280, 32, badgeTxt,
              d.haConnected ? 0x12A5 : 0x71A0,
              d.haConnected ? COL_OK : COL_YELLOW);

    // HA URL row
    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString("Home Assistant URL:", 48, 160);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    String uShown = ConfigStore::sanitizeAscii(d.haUrl, 48);
    drawClippedText(*_gfx, uShown.c_str(), 48, 190, 526, middle_left, COL_TEXT_MAIN);
    drawButton(590, 152, 160, 48, "Edit URL", COL_CYAN, TFT_BLACK, COL_CYAN);

    // Token row
    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString("Long-Lived Access Token:", 48, 232);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    _gfx->setTextColor(d.hasHaToken ? COL_OK : COL_WARN);
    _gfx->drawString(d.hasHaToken ? "Saved (configured)" : "Not set yet", 48, 262);
    drawButton(590, 224, 160, 48, "Edit Token", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);

    // Browser helper hint
    _gfx->drawFastHLine(48, 294, 704, COL_BORDER_OFF);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    char tip[96];
    snprintf(tip, sizeof(tip), "Tip: Paste long HA tokens & edit tiles at %s", d.webUrl.c_str());
    drawClippedText(*_gfx, tip, 48, 318, 704, middle_left, COL_CYAN);

    // Action buttons
    drawButton(48,  348, 218, 54, "Reconnect HA", COL_OK, TFT_BLACK, COL_OK);
    drawButton(291, 348, 218, 54, "Auto-Fill Tiles", COL_CYAN, TFT_BLACK, COL_CYAN);
    drawButton(534, 348, 218, 54, "Dashboard", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);

    drawToast();
}

// ============================================================================
// Subsetting 3: Set UniversalMesh (Sensor Node)
// ============================================================================
void DashboardUI::drawSettingsUM(const SettingsViewData &d) {
    if (!_gfx) return;
    _view = ScreenView::SETTINGS_UM;
    drawSettingsHeader("Set UniversalMesh");
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    // Top Enable/Disable Toggle Banner (x=20..780, y=76..144)
    _gfx->fillRoundRect(20, 76, 760, 68, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(20, 76, 760, 68, 14, d.mesh.enabled ? COL_OK : COL_BORDER_OFF);

    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, "UniversalMesh Sensor Node", 38, 98, 550, middle_left, COL_TEXT_MAIN);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "ESP-NOW sensor node & Wijk client", 38, 124, 550, middle_left, COL_TEXT_MUTED);

    drawButton(614, 88, 148, 44,
               d.mesh.enabled ? "ON" : "OFF",
               d.mesh.enabled ? COL_OK : COL_BORDER_OFF,
               d.mesh.enabled ? TFT_BLACK : COL_TEXT_MUTED,
               d.mesh.enabled ? TFT_WHITE : COL_TEXT_MUTED,
               true);

    // Left Card: Live Sensor Node Status (x=20..392, w=372; inner x=34..378, maxW=344)
    _gfx->fillRoundRect(20, 158, 372, 268, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(20, 158, 372, 268, 14, COL_BORDER_OFF);

    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, "Node Status", 34, 180, 184, middle_left, COL_PURPLE);

    drawBadge(230, 166, 148, 28,
              !d.mesh.enabled ? "Disabled" : (d.mesh.registered ? "Wijk Joined" : "Scanning..."),
              !d.mesh.enabled ? COL_BORDER_OFF : (d.mesh.registered ? 0x12A5 : 0x71A0),
              !d.mesh.enabled ? COL_TEXT_MUTED : (d.mesh.registered ? COL_OK : COL_YELLOW));

    _gfx->setFont(&fonts::FreeSans9pt7b);
    const int16_t leftMaxW = 342;
    char b1[64], b2[64], b3[64], b4[64], b5[64], b6[64], b7[64];
    snprintf(b1, sizeof(b1), "MAC: %s", d.mesh.localMac);
    snprintf(b2, sizeof(b2), "Wijk: %s",
             d.mesh.homeWijkName[0] ? d.mesh.homeWijkName : d.mesh.homeWijkMac);
    snprintf(b3, sizeof(b3), "Mesh Ch: %s (0x%04X)",
             d.mesh.meshChannel, (unsigned)d.mesh.channelHash);
    const char *encLabel = !d.mesh.encrypted
                               ? "Public (Ch 1)"
                               : ((d.mesh.hasSalt && d.mesh.hasNetworkKey)
                                      ? "lowsecc (Key+Salt)"
                                      : (d.mesh.hasNetworkKey ? "lowsecc (Key)"
                                                              : (d.mesh.hasSalt ? "lowsecc (Salt)" : "lowsecc (Default)")));
    snprintf(b4, sizeof(b4), "Enc: %s", encLabel);
    snprintf(b5, sizeof(b5), "RF Ch: %u  |  CPU: %.1f C",
             (unsigned)d.mesh.channel, d.mesh.cpuTempC);
    snprintf(b6, sizeof(b6), "TX:%u  RX:%u  Fwd:%u  112:%u",
             (unsigned)d.mesh.txPackets, (unsigned)d.mesh.rxPackets,
             (unsigned)d.mesh.forwarded, (unsigned)d.mesh.emergency112);
    if (d.mesh.lastTxAgeSec >= 0) {
        snprintf(b7, sizeof(b7), "Sensor #%u: %s (%ds ago)",
                 (unsigned)d.mesh.sensorTxCount,
                 d.mesh.lastTxOk ? "ACK" : "sent",
                 (int)d.mesh.lastTxAgeSec);
    } else {
        snprintf(b7, sizeof(b7), "Last RX: %s",
                 d.mesh.lastRxMsg[0] ? ConfigStore::sanitizeAscii(d.mesh.lastRxMsg, 30).c_str() : "(none)");
    }

    drawClippedText(*_gfx, b1, 34, 214, leftMaxW, middle_left, COL_TEXT_MAIN);
    drawClippedText(*_gfx, b2, 34, 242, leftMaxW, middle_left, COL_TEXT_MAIN);
    drawClippedText(*_gfx, b3, 34, 270, leftMaxW, middle_left, COL_CYAN);
    drawClippedText(*_gfx, b4, 34, 298, leftMaxW, middle_left, d.mesh.encrypted ? COL_OK : COL_WARN);
    drawClippedText(*_gfx, b5, 34, 326, leftMaxW, middle_left, COL_TEXT_MAIN);
    drawClippedText(*_gfx, b6, 34, 354, leftMaxW, middle_left, COL_TEXT_MAIN);
    drawClippedText(*_gfx, b7, 34, 386, leftMaxW, middle_left, d.mesh.lastTxOk ? COL_OK : COL_TEXT_MUTED);

    // Right Card: Node Parameters, Channel & Encryption Controls (x=408..780, w=372; inner x=420..766)
    _gfx->fillRoundRect(408, 158, 372, 268, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(408, 158, 372, 268, 14, COL_BORDER_OFF);

    // Row 1: Node Name (y=168..204)
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Node:", 420, 186, 56, middle_left, COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, ConfigStore::sanitizeAscii(d.mesh.nodeName, 22).c_str(), 478, 186, 194, middle_left, COL_TEXT_MAIN);
    drawButton(682, 168, 84, 36, "Edit", COL_CYAN, TFT_BLACK, COL_CYAN);

    // Row 2: Mesh Channel (y=212..248)
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Mesh Ch:", 420, 230, 82, middle_left, COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, ConfigStore::sanitizeAscii(d.mesh.meshChannel, 22).c_str(), 506, 230, 166, middle_left, COL_CYAN);
    drawButton(682, 212, 84, 36, "Edit", COL_CYAN, TFT_BLACK, COL_CYAN);

    // Row 3: Encryption (Salt & Network Key, y=256..292)
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Crypto:", 420, 274, 70, middle_left, COL_TEXT_MUTED);
    drawButton(496, 256, 130, 36, d.mesh.hasSalt ? "Salt *" : "Set Salt",
               d.mesh.hasSalt ? 0x12A5 : COL_BORDER_OFF,
               d.mesh.hasSalt ? COL_OK : COL_TEXT_MAIN,
               d.mesh.hasSalt ? COL_OK : COL_TEXT_MUTED);
    drawButton(636, 256, 130, 36, d.mesh.hasNetworkKey ? "Key *" : "Set Key",
               d.mesh.hasNetworkKey ? 0x12A5 : COL_BORDER_OFF,
               d.mesh.hasNetworkKey ? COL_OK : COL_TEXT_MAIN,
               d.mesh.hasNetworkKey ? COL_OK : COL_TEXT_MUTED);

    // Row 4: Sensor Interval & Fallback RF Channel (y=304..340, strictly inside x=420..766)
    char intStr[16], chStr[16];
    snprintf(intStr, sizeof(intStr), "%us", (unsigned)d.mesh.intervalSec);
    snprintf(chStr, sizeof(chStr), "RF%u", (unsigned)d.mesh.channel);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Int:", 420, 322, 32, middle_left, COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, intStr, 452, 322, 48, middle_left, COL_TEXT_MAIN);
    drawButton(504, 304, 38, 36, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    drawButton(546, 304, 38, 36, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, chStr, 598, 322, 68, middle_left, COL_TEXT_MAIN);
    drawButton(680, 304, 38, 36, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    drawButton(724, 304, 42, 36, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

    // Row 5: Actions (y=358..410, x=420..766)
    drawButton(420, 358, 168, 52, "Scan Wijks",
               d.mesh.enabled ? COL_CYAN : COL_BORDER_OFF,
               d.mesh.enabled ? TFT_BLACK : COL_TEXT_MUTED,
               d.mesh.enabled ? COL_CYAN : COL_BORDER_OFF);
    drawButton(598, 358, 168, 52, "Send Sensor",
               d.mesh.enabled ? COL_OK : COL_BORDER_OFF,
               d.mesh.enabled ? TFT_BLACK : COL_TEXT_MUTED,
               d.mesh.enabled ? COL_OK : COL_BORDER_OFF);

    drawToast();
}

// ============================================================================
// Subsetting 4: Device Settings (Brightness, Voice/Nabu, Sleep, DnD)
// ============================================================================
void DashboardUI::redrawDeviceBrightnessOnly(uint8_t brightnessPct) {
    if (!_gfx) return;
    char briVal[16];
    snprintf(briVal, sizeof(briVal), "%u%%", (unsigned)brightnessPct);
    float frac = constrain((float)(brightnessPct - 5) / 95.0f, 0.0f, 1.0f);
    drawSliderBar(38, 104, 594, 48, frac, COL_WARN, "Brightness", briVal);
}

void DashboardUI::drawSettingsDevice(const SettingsViewData &d) {
    if (!_gfx) return;
    _view = ScreenView::SETTINGS_DEVICE;
    drawSettingsHeader(tr(_lang, "Device Settings", "设备设置"), tr(_lang, "中文", "EN"));
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    // Top Card: Display Brightness (x=20..780, y=72..164, h=92)
    _gfx->fillRoundRect(20, 72, 760, 92, 12, COL_CARD_OFF);
    _gfx->drawRoundRect(20, 72, 760, 92, 12, COL_BORDER_OFF);
    _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                         : (const lgfx::IFont *)&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, tr(_lang, "Display Brightness (drag slider or tap - / +)", "屏幕亮度 (拖动滑块或点击 - / +)"),
                    38, 89, 680, middle_left, COL_WARN);
    redrawDeviceBrightnessOnly(d.brightness);
    drawButton(646, 104, 54, 48, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    drawButton(710, 104, 54, 48, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

    // Middle Card: "Okay Nabu" Voice Assistant (shown only on boards with HAS_AUDIO == true)
    // On audio-less boards (e.g. Waveshare 7B), show clean Quick Language & Bedroom Alarm controls!
    _gfx->fillRoundRect(20, 172, 760, 60, 12, COL_CARD_OFF);
    if (DisplayHardware::HAS_AUDIO) {
        _gfx->drawRoundRect(20, 172, 760, 60, 12, d.voiceEnabled ? COL_OK : COL_BORDER_OFF);
        drawMicIcon(*_gfx, 42, 202, d.voiceEnabled ? COL_OK : COL_TEXT_MUTED, !d.voiceEnabled);
        _gfx->setFont(&fonts::FreeSansBold9pt7b);
        const char *vLbl = !d.voiceMicSignalOk ? "Nabu (Check S1/S0!)" : "Okay Nabu Voice";
        drawClippedText(*_gfx, vLbl, 62, 202, 178, middle_left, !d.voiceMicSignalOk ? COL_WARN : COL_OK);

        drawButton(246, 182, 146, 40,
                   d.voiceEnabled ? "Wake: ON" : "Wake: OFF",
                   d.voiceEnabled ? COL_OK : COL_BORDER_OFF,
                   d.voiceEnabled ? TFT_BLACK : COL_TEXT_MUTED,
                   d.voiceEnabled ? COL_OK : COL_BORDER_OFF);

        drawButton(402, 182, 134, 40,
                   d.voiceTtsEnabled ? "TTS: ON" : "TTS: OFF",
                   d.voiceTtsEnabled ? 0x12A5 : COL_BG,
                   d.voiceTtsEnabled ? COL_CYAN : COL_TEXT_MUTED,
                   d.voiceTtsEnabled ? COL_CYAN : COL_BORDER_OFF);

        char gainLbl[24];
        snprintf(gainLbl, sizeof(gainLbl), "Gain: %ux", (unsigned)d.voiceMicGain);
        drawButton(546, 182, 110, 40, gainLbl, COL_BG, COL_TEXT_MAIN, COL_BORDER_OFF);
        drawButton(666, 182, 100, 40, "Speak", COL_CYAN, TFT_BLACK, COL_CYAN);
    } else {
        _gfx->drawRoundRect(20, 172, 760, 60, 12, COL_BORDER_OFF);
        _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                             : (const lgfx::IFont *)&fonts::FreeSansBold9pt7b);
        drawClippedText(*_gfx, tr(_lang, "Quick Options (No Onboard Audio)", "快捷选项 (无板载音频)"),
                        38, 202, 300, middle_left, COL_TEXT_MUTED);
        drawButton(362, 182, 190, 40,
                   tr(_lang, "Language: English", "语言: 简体中文"),
                   COL_BG, COL_CYAN, COL_CYAN);
        drawButton(564, 182, 200, 40,
                   tr(_lang, "Alarm Clock Setup", "闹钟与夜间设置"),
                   COL_BG, COL_OK, COL_OK);
    }

    // Bottom-Left Card: Screen Sleep & Power (x=20..392, y=240..434, h=194)
    _gfx->fillRoundRect(20, 240, 372, 194, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(20, 240, 372, 194, 14, COL_BORDER_OFF);

    _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                         : (const lgfx::IFont *)&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, tr(_lang, "Screen Sleep", "屏幕休眠"), 36, 262, 180, middle_left, COL_CYAN);
    char slpBadge[20];
    if (d.dimTimeoutSec == 0) snprintf(slpBadge, sizeof(slpBadge), "Never");
    else if (d.dimTimeoutSec < 60) snprintf(slpBadge, sizeof(slpBadge), "%us", (unsigned)d.dimTimeoutSec);
    else snprintf(slpBadge, sizeof(slpBadge), "%u min", (unsigned)(d.dimTimeoutSec / 60));
    drawBadge(266, 249, 110, 26, slpBadge,
              d.dimTimeoutSec > 0 ? 0x12A5 : COL_BORDER_OFF,
              d.dimTimeoutSec > 0 ? COL_OK : COL_TEXT_MUTED);

    // Timeout stepper row (y=286..322)
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Timeout:", 36, 304, 86, middle_left, COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, slpBadge, 128, 304, 92, middle_left, COL_TEXT_MAIN);
    drawButton(242, 286, 60, 36, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    drawButton(312, 286, 64, 36, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

    // Sleep mode toggle row (y=330..366)
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Sleep Mode:", 36, 348, 118, middle_left, COL_TEXT_MUTED);
    drawButton(176, 330, 200, 36,
               d.sleepTurnOff ? "Screen Off (0%)" : "Dim Screen (10%)",
               d.sleepTurnOff ? 0x4810 : COL_BG,
               d.sleepTurnOff ? COL_YELLOW : COL_CYAN,
               d.sleepTurnOff ? COL_WARN : COL_BORDER_OFF);

    // Quick Sleep Now & Reboot buttons (y=378..422)
    drawButton(36,  378, 164, 44, "Sleep Now", COL_CYAN, TFT_BLACK, COL_CYAN);
    drawButton(212, 378, 164, 44, "Reboot",    COL_BORDER_OFF, COL_ERR, COL_ERR);

    // Bottom-Right Card: Do Not Disturb (x=408..780, y=240..434, h=194)
    _gfx->fillRoundRect(408, 240, 372, 194, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(408, 240, 372, 194, 14, d.dndActiveNow ? COL_PURPLE : COL_BORDER_OFF);

    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(*_gfx, "Do Not Disturb", 422, 262, 200, middle_left, COL_PURPLE);
    drawButton(656, 247, 110, 34,
               d.dndEnabled ? "ON" : "OFF",
               d.dndEnabled ? COL_PURPLE : COL_BORDER_OFF,
               d.dndEnabled ? TFT_WHITE : COL_TEXT_MUTED,
               d.dndEnabled ? TFT_WHITE : COL_TEXT_MUTED,
               true);

    // Auto Schedule toggle (y=292..328)
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Quiet Schedule:", 422, 310, 142, middle_left, COL_TEXT_MUTED);
    drawButton(576, 292, 190, 36,
               d.dndSchedule ? "Schedule: ON" : "Schedule: OFF",
               d.dndSchedule ? 0x12A5 : COL_BG,
               d.dndSchedule ? COL_OK : COL_TEXT_MUTED,
               d.dndSchedule ? COL_OK : COL_BORDER_OFF);

    // Start & End Hour steppers (y=346..420)
    char sHour[12], eHour[12];
    snprintf(sHour, sizeof(sHour), "%02u:00", (unsigned)d.dndStartHour);
    snprintf(eHour, sizeof(eHour), "%02u:00", (unsigned)d.dndEndHour);

    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "From:", 422, 354, 56, middle_left, COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, sHour, 482, 354, 62, middle_left, COL_TEXT_MAIN);
    drawButton(422, 376, 74, 42, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    drawButton(506, 376, 74, 42, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "To:", 604, 354, 38, middle_left, COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, eHour, 646, 354, 62, middle_left, COL_TEXT_MAIN);
    drawButton(604, 376, 74, 42, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    drawButton(690, 376, 76, 42, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

    drawToast();
}

// ============================================================================
// Full-Screen 112 Emergency Alert Overlay
// ============================================================================
void DashboardUI::drawEmergency112(const char *fromMac, const char *message, const char *timeStr) {
    if (!_gfx) return;
    _view = ScreenView::EMERGENCY_112;

    const uint16_t COL_EMG_BG   = 0x9800; // Deep crimson
    const uint16_t COL_EMG_CARD = 0x5800; // Dark red card

    _gfx->fillScreen(COL_EMG_BG);
    // High-visibility warning border
    for (int i = 0; i < 6; i++) {
        _gfx->drawRect(i, i, SCREEN_W - 2 * i, SCREEN_H - 2 * i, (i < 3) ? COL_YELLOW : TFT_WHITE);
    }

    // Warning triangle icon + 112 EMERGENCY title
    int16_t tx = 132, ty = 64;
    _gfx->fillTriangle(tx, ty - 28, tx - 30, ty + 24, tx + 30, ty + 24, COL_YELLOW);
    _gfx->fillRect(tx - 4, ty - 12, 8, 18, TFT_BLACK);
    _gfx->fillCircle(tx, ty + 14, 4, TFT_BLACK);

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSansBold24pt7b);
    _gfx->setTextColor(TFT_WHITE);
    _gfx->drawString("112 EMERGENCY", 184, 66);

    // Metadata strip (sender MAC + clock)
    char meta[80];
    snprintf(meta, sizeof(meta), "UniversalMesh Ch 112   |   From: %s   |   Time: %s",
             (fromMac && *fromMac) ? fromMac : "Unknown",
             (timeStr && *timeStr) ? timeStr : "--:--");
    _gfx->setTextDatum(middle_center);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    _gfx->setTextColor(COL_YELLOW);
    _gfx->drawString(meta, SCREEN_W / 2, 114);

    // Message box with simple word wrapping
    _gfx->fillRoundRect(34, 138, 732, 232, 16, COL_EMG_CARD);
    _gfx->drawRoundRect(34, 138, 732, 232, 16, COL_YELLOW);
    _gfx->drawRoundRect(35, 139, 730, 230, 15, COL_YELLOW);

    String clean = ConfigStore::sanitizeAscii(message ? String(message) : String("EMERGENCY ALERT"), 220);
    if (clean.isEmpty()) clean = "EMERGENCY ALERT";

    _gfx->setFont(clean.length() <= 64 ? (const lgfx::IFont *)&fonts::FreeSansBold18pt7b
                                       : (const lgfx::IFont *)&fonts::FreeSansBold12pt7b);
    int16_t lineH = (clean.length() <= 64) ? 44 : 32;
    int16_t maxW = 684;

    // Word-wrap into lines
    std::vector<String> lines;
    String curLine;
    int pos = 0;
    while (pos < (int)clean.length()) {
        int nextSp = clean.indexOf(' ', pos);
        if (nextSp < 0) nextSp = clean.length();
        String word = clean.substring(pos, nextSp);
        String cand = curLine.isEmpty() ? word : (curLine + " " + word);
        if (_gfx->textWidth(cand.c_str()) > maxW && !curLine.isEmpty()) {
            lines.push_back(curLine);
            curLine = word;
        } else {
            curLine = cand;
        }
        pos = nextSp + 1;
        if (lines.size() >= 5) break;
    }
    if (!curLine.isEmpty() && lines.size() < 6) {
        lines.push_back(curLine);
    }

    int16_t totalH = (int16_t)lines.size() * lineH;
    int16_t startY = 138 + (232 - totalH) / 2 + lineH / 2;
    _gfx->setTextDatum(middle_center);
    _gfx->setTextColor(TFT_WHITE);
    for (size_t i = 0; i < lines.size(); i++) {
        _gfx->drawString(lines[i].c_str(), SCREEN_W / 2, startY + (int16_t)i * lineH);
    }

    // Big Acknowledge / Dismiss button
    drawButton(220, 390, 360, 64, "ACKNOWLEDGE / DISMISS", COL_YELLOW, TFT_BLACK, TFT_WHITE, true);
}

// ============================================================================
// Interactive Entity Control Modal (MotionBlinds / Airco / Dimmer / Slider)
// ============================================================================
static String formatSliderVal(float val, float step, const String &unit) {
    char buf[24];
    if (step < 0.99f && fabsf(val - roundf(val)) > 0.05f) {
        snprintf(buf, sizeof(buf), "%.1f%s", val, unit.c_str());
    } else {
        snprintf(buf, sizeof(buf), "%d%s", (int)roundf(val), unit.c_str());
    }
    return String(buf);
}

static uint16_t hvacModeColor(const String &mode) {
    if (mode == "cool")      return DashboardUI::COL_CYAN;
    if (mode == "heat")      return DashboardUI::COL_WARN;
    if (mode == "heat_cool" || mode == "auto") return DashboardUI::COL_OK;
    if (mode == "dry")       return DashboardUI::COL_PURPLE;
    if (mode == "fan_only")  return 0x3B5F;
    return DashboardUI::COL_BORDER_OFF;
}

static const char *hvacModeLabel(const String &mode) {
    if (mode == "off")       return "OFF";
    if (mode == "cool")      return "COOL";
    if (mode == "heat")      return "HEAT";
    if (mode == "heat_cool") return "AUTO";
    if (mode == "auto")      return "AUTO";
    if (mode == "dry")       return "DRY";
    if (mode == "fan_only")  return "FAN";
    return mode.c_str();
}

void DashboardUI::redrawControlSliderOnly(const EntityControlData &d, bool secondary) {
    if (!_gfx) return;
    if (!secondary) {
        float span = (d.primaryMax > d.primaryMin) ? (d.primaryMax - d.primaryMin) : 100.0f;
        float frac = (d.primaryVal - d.primaryMin) / span;
        String valStr = formatSliderVal(d.primaryVal, d.primaryStep, d.primaryUnit);
        int16_t sy = (d.kind == ControlKind::CLIMATE) ? 186 : 196;
        drawSliderBar(44, sy, 712, 58, frac, d.accent, d.primaryLabel.c_str(), valStr.c_str());

        // Also update the big value readout above the slider
        if (d.kind == ControlKind::CLIMATE) {
            _gfx->fillRoundRect(250, 88, 300, 74, 12, COL_CARD_OFF);
            _gfx->setTextDatum(middle_center);
            _gfx->setFont(&fonts::FreeSansBold24pt7b);
            _gfx->setTextColor(d.active ? d.accent : COL_TEXT_MAIN);
            _gfx->drawString(valStr.c_str(), 400, 125);
        } else {
            _gfx->fillRoundRect(240, 88, 320, 78, 12, COL_CARD_OFF);
            _gfx->setTextDatum(middle_center);
            _gfx->setFont(&fonts::FreeSansBold24pt7b);
            _gfx->setTextColor(d.active ? d.accent : COL_TEXT_MAIN);
            _gfx->drawString(valStr.c_str(), 400, 127);
        }
    } else if (d.hasSecondary) {
        float span = (d.secondaryMax > d.secondaryMin) ? (d.secondaryMax - d.secondaryMin) : 100.0f;
        float frac = (d.secondaryVal - d.secondaryMin) / span;
        String valStr = formatSliderVal(d.secondaryVal, 1.0f, d.secondaryUnit);
        drawSliderBar(44, 272, 712, 54, frac, COL_WARN, d.secondaryLabel.c_str(), valStr.c_str());
    }
}

void DashboardUI::drawEntityControl(const EntityControlData &d) {
    if (!_gfx) return;
    _view = ScreenView::ENTITY_CONTROL;
    _ctrlKind = d.kind;
    _ctrlHasSecondary = d.hasSecondary;
    _ctrlIsMedia = (d.domain == "media_player");
    _ctrlHvacCount = (uint8_t)min((size_t)6, d.hvacModes.size());
    _ctrlHasFan = !d.fanModes.empty();
    _ctrlHasSwing = !d.swingModes.empty();

    String hdrTitle = ConfigStore::sanitizeAscii(d.title, 26);
    drawSettingsHeader(hdrTitle.c_str(), "Config");
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    // Main control card container
    _gfx->fillRoundRect(22, 76, 756, 352, 18, COL_CARD_OFF);
    _gfx->drawRoundRect(22, 76, 756, 352, 18, d.active ? d.accent : COL_BORDER_OFF);

    if (d.kind == ControlKind::CLIMATE) {
        // --- CLIMATE / AIRCO CONTROL ---
        // Left: current room temp & humidity
        _gfx->setTextDatum(middle_left);
        _gfx->setFont(&fonts::FreeSans9pt7b);
        _gfx->setTextColor(COL_TEXT_MUTED);
        _gfx->drawString("Room", 46, 102);
        char curBuf[32];
        if (d.hasCurrentTemp) snprintf(curBuf, sizeof(curBuf), "%.1fC", d.currentTemp);
        else snprintf(curBuf, sizeof(curBuf), "--");
        _gfx->setFont(&fonts::FreeSansBold18pt7b);
        _gfx->setTextColor(COL_TEXT_MAIN);
        _gfx->drawString(curBuf, 46, 136);
        if (d.hasHumidity) {
            char humBuf[24];
            snprintf(humBuf, sizeof(humBuf), "Hum: %.0f%%", d.currentHumidity);
            _gfx->setFont(&fonts::FreeSans9pt7b);
            _gfx->setTextColor(COL_CYAN);
            _gfx->drawString(humBuf, 46, 166);
        }

        // Center: Target Temperature + big - / + buttons
        drawButton(176, 98, 66, 56, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
        drawButton(558, 98, 66, 56, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

        // Right: Active mode pill
        String stUpper = d.stateText;
        stUpper.toUpperCase();
        drawBadge(640, 106, 118, 38, stUpper.c_str(),
                  d.active ? hvacModeColor(d.activeHvacMode) : COL_BORDER_OFF,
                  d.active ? TFT_BLACK : COL_TEXT_MAIN);

        // Temperature Slider
        redrawControlSliderOnly(d, false);

        // HVAC Modes Row (y = 264, h = 52)
        if (_ctrlHvacCount > 0) {
            int16_t gap = 10;
            int16_t totalW = 712;
            int16_t bw = (totalW - (_ctrlHvacCount - 1) * gap) / _ctrlHvacCount;
            for (uint8_t i = 0; i < _ctrlHvacCount; i++) {
                int16_t bx = 44 + i * (bw + gap);
                bool isSel = (d.hvacModes[i] == d.activeHvacMode);
                uint16_t mCol = hvacModeColor(d.hvacModes[i]);
                drawButton(bx, 264, bw, 54, hvacModeLabel(d.hvacModes[i]),
                           isSel ? mCol : COL_BG,
                           isSel ? (d.hvacModes[i] == "off" ? COL_TEXT_MAIN : TFT_BLACK) : COL_TEXT_MAIN,
                           isSel ? TFT_WHITE : COL_BORDER_OFF, false);
            }
        }

        // Bottom row: Fan Mode + Swing Mode selectors (y = 336, h = 64)
        if (_ctrlHasFan) {
            String fLbl = "Fan: " + (d.fanMode.isEmpty() ? String("auto") : d.fanMode);
            drawButton(44, 336, _ctrlHasSwing ? 346 : 712, 64,
                       ConfigStore::sanitizeAscii(fLbl, 24).c_str(),
                       COL_BG, COL_CYAN, COL_BORDER_OFF, true);
        }
        if (_ctrlHasSwing) {
            String sLbl = "Swing: " + (d.swingMode.isEmpty() ? String("off") : d.swingMode);
            drawButton(_ctrlHasFan ? 410 : 44, 336, _ctrlHasFan ? 346 : 712, 64,
                       ConfigStore::sanitizeAscii(sLbl, 24).c_str(),
                       COL_BG, COL_WARN, COL_BORDER_OFF, true);
        }
    } else if (d.kind == ControlKind::COVER) {
        // --- COVER / MOTIONBLINDS CONTROL ---
        drawButton(156, 98, 72, 58, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
        drawButton(572, 98, 72, 58, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

        redrawControlSliderOnly(d, false);
        if (d.hasSecondary) {
            redrawControlSliderOnly(d, true);
        }

        // Open / Stop / Close tactile buttons (y = 342, h = 66)
        drawButton(44,  342, 224, 66, "OPEN (100%)",  COL_OK,         TFT_BLACK,     COL_OK,         true);
        drawButton(288, 342, 224, 66, "STOP",         COL_WARN,       TFT_BLACK,     COL_WARN,       true);
        drawButton(532, 342, 224, 66, "CLOSE (0%)",   COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    } else {
        // --- SLIDER CONTROL (Light Dimmer / Fan / Number / Media Player) ---
        drawButton(156, 98, 72, 58, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
        drawButton(572, 98, 72, 58, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

        redrawControlSliderOnly(d, false);
        if (d.hasSecondary) {
            redrawControlSliderOnly(d, true);
        }

        if (_ctrlIsMedia) {
            drawButton(44,  342, 224, 66, "<< PREV",     COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
            drawButton(288, 342, 224, 66, d.active ? "PAUSE" : "PLAY", COL_CYAN, TFT_BLACK, COL_CYAN, true);
            drawButton(532, 342, 224, 66, "NEXT >>",     COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
        } else if (d.domain == "light" || d.domain == "fan") {
            drawButton(210, 342, 380, 66,
                       d.active ? "TURN OFF" : "TURN ON",
                       d.active ? COL_BORDER_OFF : COL_OK,
                       d.active ? COL_WARN : TFT_BLACK,
                       d.active ? COL_WARN : COL_OK,
                       true);
        }
    }

    drawToast();
}

// ============================================================================
// On-Screen Tile Configurator (Touch & Configure any Slot)
// ============================================================================
static const uint16_t SWATCH_RGB[7] = {0xFD20, 0x05DF, 0x266B, 0xA25F, 0x3B5F, 0xF986, 0xF8B2};
static const char *SWATCH_HEX[7]    = {"FD20", "05DF", "266B", "A25F", "3B5F", "F986", "F8B2"};
static const char *FILTER_KEYS[6]   = {"all", "light", "cover", "climate", "switch", "sensor"};
static const char *FILTER_LBLS[6]   = {"All", "Light", "Blind", "AC", "Sw", "Sens"};

void DashboardUI::drawTileConfig(const TileConfigViewData &d) {
    if (!_gfx) return;
    _view = ScreenView::TILE_CONFIG;
    _tcfgEntityCount = (uint8_t)min((size_t)5, d.visibleEntities.size());

    char hdr[32];
    snprintf(hdr, sizeof(hdr), "Configure Tile %d", (int)d.slot + 1);
    drawSettingsHeader(hdr, "Save");
    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    // Left Card: Tile properties
    _gfx->fillRoundRect(18, 76, 366, 354, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(18, 76, 366, 354, 14, COL_BORDER_OFF);

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString("Entity:", 32, 98);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    String eidShown = d.tile.entityId.isEmpty() ? "(tap entity on right)" : ConfigStore::sanitizeAscii(d.tile.entityId, 38);
    drawClippedText(*_gfx, eidShown.c_str(), 32, 122, 338, middle_left, COL_CYAN);

    // Label row
    _gfx->setFont(&fonts::FreeSans9pt7b);
    drawClippedText(*_gfx, "Label:", 32, 162, 60, middle_left, COL_TEXT_MUTED);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    String lblShown = d.tile.label.isEmpty() ? "(auto)" : ConfigStore::sanitizeAscii(d.tile.label, 24);
    drawClippedText(*_gfx, lblShown.c_str(), 94, 162, 182, middle_left, COL_TEXT_MAIN);
    drawButton(284, 144, 86, 36, "Edit", COL_CYAN, TFT_BLACK, COL_CYAN);

    // Card Type & Icon cycle buttons
    String ctLbl = "Card: " + (d.tile.cardType.isEmpty() ? String("auto") : d.tile.cardType);
    String icLbl = "Icon: " + (d.tile.icon.isEmpty() ? String("auto") : d.tile.icon);
    drawButton(32,  196, 162, 44, ctLbl.c_str(), COL_BG, COL_CYAN, COL_BORDER_OFF);
    drawButton(208, 196, 162, 44, icLbl.c_str(), COL_BG, COL_TEXT_MAIN, COL_BORDER_OFF);

    // Color swatches (7 circles/buttons)
    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString("Accent Color:", 32, 264);
    String curCol = ConfigStore::colorNameToHex(d.tile.color);
    curCol.toUpperCase();
    for (int i = 0; i < 7; i++) {
        int16_t sx = 32 + i * 49;
        bool sel = (curCol == SWATCH_HEX[i]);
        _gfx->fillRoundRect(sx, 282, 42, 42, 10, SWATCH_RGB[i]);
        if (sel) {
            _gfx->drawRoundRect(sx - 2, 280, 46, 46, 12, TFT_WHITE);
            _gfx->drawRoundRect(sx - 1, 281, 44, 44, 11, TFT_WHITE);
        }
    }

    // Clear & Save buttons
    drawButton(32,  354, 160, 56, "Clear Tile", COL_BORDER_OFF, COL_ERR, COL_ERR);
    drawButton(208, 354, 162, 56, "Save Tile",  COL_OK,         TFT_BLACK, COL_OK);

    // Right Card: Live Home Assistant Entity Picker
    _gfx->fillRoundRect(400, 76, 382, 354, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(400, 76, 382, 354, 14, COL_BORDER_OFF);

    // 6 Domain Filter Tabs (y = 88, h = 34)
    for (int i = 0; i < 6; i++) {
        int16_t fx = 410 + i * 61;
        bool active = (d.domainFilter == FILTER_KEYS[i]);
        drawButton(fx, 86, 56, 34, FILTER_LBLS[i],
                   active ? COL_CYAN : COL_BG,
                   active ? TFT_BLACK : COL_TEXT_MUTED,
                   active ? COL_CYAN : COL_BORDER_OFF);
    }

    // 5 Entity rows (y = 130 + i * 48)
    if (_tcfgEntityCount == 0) {
        _gfx->setTextDatum(middle_center);
        _gfx->setFont(&fonts::FreeSans9pt7b);
        _gfx->setTextColor(COL_TEXT_MUTED);
        _gfx->drawString("No matching HA entities", 591, 246);
    } else {
        for (uint8_t i = 0; i < _tcfgEntityCount; i++) {
            int16_t ry = 130 + i * 48;
            bool sel = (d.visibleEntities[i].entityId == d.tile.entityId);
            _gfx->fillRoundRect(412, ry, 358, 42, 8, sel ? 0x12A5 : COL_BG);
            _gfx->drawRoundRect(412, ry, 358, 42, 8, sel ? COL_OK : COL_BORDER_OFF);

            _gfx->setFont(&fonts::FreeSansBold9pt7b);
            String nm = ConfigStore::sanitizeAscii(d.visibleEntities[i].friendlyName, 28);
            drawClippedText(*_gfx, nm.c_str(), 422, ry + 14, 244, middle_left, COL_TEXT_MAIN);

            _gfx->setFont(&fonts::Font0);
            String idSmall = ConfigStore::sanitizeAscii(d.visibleEntities[i].entityId, 42);
            drawClippedText(*_gfx, idSmall.c_str(), 422, ry + 31, 244, middle_left, COL_TEXT_MUTED);

            _gfx->setFont(&fonts::FreeSans9pt7b);
            String stShort = ConfigStore::sanitizeAscii(d.visibleEntities[i].state, 10);
            drawClippedText(*_gfx, stShort.c_str(), 760, ry + 21, 86, middle_right, COL_CYAN);
        }
    }

    // List pagination bar (y = 378, h = 40)
    int totalPages = max(1, (d.totalMatches + 4) / 5);
    char pgBuf[24];
    snprintf(pgBuf, sizeof(pgBuf), "%d / %d (%d)", d.listPage + 1, totalPages, d.totalMatches);
    drawButton(412, 378, 86, 40, "< Prev", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);
    _gfx->setTextDatum(middle_center);
    _gfx->setFont(&fonts::FreeSans9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString(pgBuf, 591, 398);
    drawButton(684, 378, 86, 40, "Next >", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);

    drawToast();
}

// ============================================================================
// Voice Assistant Overlay ("Okay Nabu" + Home Assistant Assist)
// ============================================================================
void DashboardUI::redrawVoiceLevelOnly(uint8_t levelPct, uint16_t barColor) {
    if (!_gfx || _view != ScreenView::VOICE_ASSIST) return;
    int16_t bx = 48, by = 132, bw = 704, bh = 26;
    _gfx->fillRoundRect(bx, by, bw, bh, 13, COL_BG);
    _gfx->drawRoundRect(bx, by, bw, bh, 13, COL_BORDER_OFF);
    int16_t innerW = bw - 8;
    int16_t fillW = (int16_t)(((int32_t)innerW * constrain((int)levelPct, 0, 100)) / 100);
    if (fillW > 8) {
        _gfx->fillRoundRect(bx + 4, by + 4, fillW, bh - 8, 9, barColor);
    }
}

void DashboardUI::drawVoiceOverlay(const VoiceOverlayData &v) {
    if (!_gfx) return;
    _view = ScreenView::VOICE_ASSIST;

    uint16_t accent = COL_OK;
    const char *badgeTxt = "LISTENING";
    if (v.stateCode == 2)      { accent = COL_CYAN;   badgeTxt = "THINKING"; }
    else if (v.stateCode == 3) { accent = COL_PURPLE; badgeTxt = "SPEAKING"; }
    else if (v.stateCode == 4) { accent = COL_OK;     badgeTxt = "DONE"; }
    else if (v.stateCode == 5) { accent = COL_ERR;    badgeTxt = "ERROR"; }

    // Top bar
    _headerSpr.fillScreen(COL_BAR);
    _headerSpr.drawFastHLine(0, BAR_H - 1, SCREEN_W, accent);
    _headerSpr.drawFastHLine(0, BAR_H - 2, SCREEN_W, accent);
    _headerSpr.fillCircle(34, BAR_H / 2, 18, accent);
    drawMicIcon(_headerSpr, 34, BAR_H / 2, (v.stateCode == 5 || v.stateCode == 3) ? TFT_WHITE : TFT_BLACK, false);
    _headerSpr.setFont(&fonts::FreeSansBold12pt7b);
    drawClippedText(_headerSpr, "Home Assistant Assist  -  \"Okay Nabu\"", 64, BAR_H / 2, 540, middle_left, COL_TEXT_MAIN);

    _headerSpr.fillRoundRect(634, 14, 146, 36, 10, accent);
    _headerSpr.setFont(&fonts::FreeSansBold9pt7b);
    _headerSpr.setTextDatum(middle_center);
    _headerSpr.setTextColor((v.stateCode == 5 || v.stateCode == 3) ? TFT_WHITE : TFT_BLACK);
    _headerSpr.drawString(badgeTxt, 707, 32);
    _headerSpr.pushSprite(_gfx, 0, 0);

    _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);

    // 1. Status & Microphone Level Card (y=76..170)
    _gfx->fillRoundRect(28, 76, 744, 94, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(28, 76, 744, 94, 14, accent);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    String stClean = ConfigStore::sanitizeAscii(v.statusLine, 64);
    drawClippedText(*_gfx, stClean.c_str(), 48, 104, 704, middle_left,
                    !v.micSignalOk ? COL_WARN : COL_TEXT_MAIN);
    redrawVoiceLevelOnly(v.stateCode == 1 ? max((uint8_t)4, v.micLevelPct) : (v.stateCode == 3 ? 65 : 0), accent);

    // 2. "You said" Card (y=180..264)
    _gfx->fillRoundRect(28, 180, 744, 84, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(28, 180, 744, 84, 14, COL_BORDER_OFF);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, "YOU SAID:", 48, 202, 200, middle_left, COL_CYAN);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    String trClean = v.transcript.isEmpty()
                         ? String(v.stateCode == 1 ? "..." : "(no speech transcribed)")
                         : ("\"" + ConfigStore::sanitizeAscii(v.transcript, 74) + "\"");
    drawClippedText(*_gfx, trClean.c_str(), 48, 236, 704, middle_left,
                    v.transcript.isEmpty() ? COL_TEXT_MUTED : COL_TEXT_MAIN);

    // 3. "Home Assistant" Reply Card (y=274..372)
    _gfx->fillRoundRect(28, 274, 744, 98, 14, COL_CARD_OFF);
    _gfx->drawRoundRect(28, 274, 744, 98, 14, COL_BORDER_OFF);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, "HOME ASSISTANT:", 48, 296, 240, middle_left, COL_OK);

    String repClean = ConfigStore::sanitizeAscii(v.responseText, 140);
    if (repClean.isEmpty()) {
        _gfx->setFont(&fonts::FreeSans9pt7b);
        drawClippedText(*_gfx, v.stateCode <= 2 ? "Waiting for response..." : "",
                        48, 330, 704, middle_left, COL_TEXT_MUTED);
    } else {
        _gfx->setFont(&fonts::FreeSansBold12pt7b);
        if (_gfx->textWidth(repClean.c_str()) <= 700) {
            drawClippedText(*_gfx, repClean.c_str(), 48, 332, 704, middle_left, COL_TEXT_MAIN);
        } else {
            // 2-line wrap
            int splitAt = min((int)repClean.length(), 54);
            int sp = repClean.lastIndexOf(' ', splitAt);
            if (sp > 20) splitAt = sp;
            String l1 = repClean.substring(0, splitAt);
            String l2 = repClean.substring(splitAt);
            l2.trim();
            _gfx->setFont(&fonts::FreeSansBold9pt7b);
            drawClippedText(*_gfx, l1.c_str(), 48, 322, 704, middle_left, COL_TEXT_MAIN);
            drawClippedText(*_gfx, l2.c_str(), 48, 348, 704, middle_left, COL_TEXT_MAIN);
        }
    }

    // 4. Bottom Action Buttons (y=382..434)
    if (v.stateCode == 1) {
        drawButton(140, 382, 240, 50, "Done / Send", COL_OK, TFT_BLACK, COL_OK, true);
        drawButton(420, 382, 240, 50, "Cancel",      COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    } else {
        drawButton(140, 382, 240, 50, "Speak Again", COL_CYAN, TFT_BLACK, COL_CYAN, true);
        drawButton(420, 382, 240, 50, "Close",       COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    }

    drawToast();
}

// ============================================================================
// Home Assistant Syncing & OTA Update Screens
// ============================================================================
void DashboardUI::drawSyncingScreen(size_t scanned, size_t kept, const char *subtitle) {
    if (!_gfx) return;
    bool firstFrame = (_view != ScreenView::SYNCING);
    _view = ScreenView::SYNCING;

    if (firstFrame) {
        drawHeader(0);
        _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, COL_BG);
        _gfx->fillRoundRect(110, 126, 580, 232, 16, COL_CARD_OFF);
        _gfx->drawRoundRect(110, 126, 580, 232, 16, COL_CYAN);

        _gfx->setTextDatum(middle_center);
        _gfx->setFont(&fonts::FreeSansBold18pt7b);
        _gfx->setTextColor(COL_CYAN);
        _gfx->drawString("Syncing Home Assistant...", SCREEN_W / 2, 174);

        _gfx->setFont(&fonts::FreeSans9pt7b);
        _gfx->setTextColor(COL_WARN);
        _gfx->drawString(subtitle && *subtitle ? subtitle : "Please wait before tapping tiles", SCREEN_W / 2, 214);
    }

    // Update progress bar & counter cleanly without full-screen flicker
    int16_t bx = 156, by = 248, bw = 488, bh = 26;
    _gfx->fillRoundRect(bx, by, bw, bh, 13, COL_BG);
    _gfx->drawRoundRect(bx, by, bw, bh, 13, COL_BORDER_OFF);
    // Smooth indeterminate sweep while scanning unknown total count
    int16_t sweepW = 136;
    int16_t sweepX = bx + 4 + (int16_t)((scanned * 9U) % (unsigned)(bw - sweepW - 8));
    _gfx->fillRoundRect(sweepX, by + 4, sweepW, bh - 8, 9, COL_OK);

    _gfx->fillRect(130, 290, 540, 44, COL_CARD_OFF);
    char stats[72];
    if (scanned == 0) {
        snprintf(stats, sizeof(stats), "Connecting to /api/states...");
    } else {
        snprintf(stats, sizeof(stats), "Scanned %u entities   |   Kept %u smart-home items",
                 (unsigned)scanned, (unsigned)kept);
    }
    _gfx->setTextDatum(middle_center);
    _gfx->setFont(&fonts::FreeSansBold9pt7b);
    _gfx->setTextColor(COL_TEXT_MAIN);
    _gfx->drawString(stats, SCREEN_W / 2, 312);
}

void DashboardUI::drawOtaProgress(uint8_t pct, const char *status, bool isError) {
    if (!_gfx) return;
    bool firstFrame = (_view != ScreenView::OTA_PROGRESS);
    _view = ScreenView::OTA_PROGRESS;

    uint16_t accent = isError ? COL_ERR : (pct >= 100 ? COL_OK : COL_CYAN);
    if (firstFrame || isError) {
        _gfx->fillScreen(COL_BG);
        _gfx->fillRoundRect(70, 74, 660, 332, 18, COL_CARD_OFF);
        _gfx->drawRoundRect(70, 74, 660, 332, 18, accent);
        _gfx->drawRoundRect(71, 75, 658, 330, 17, accent);

        _gfx->setTextDatum(middle_center);
        _gfx->setFont(&fonts::FreeSansBold18pt7b);
        _gfx->setTextColor(accent);
        _gfx->drawString(isError ? "OTA Update Failed" : "Firmware Update (OTA)", SCREEN_W / 2, 126);

        _gfx->setFont(&fonts::FreeSans9pt7b);
        _gfx->setTextColor(COL_TEXT_MUTED);
        _gfx->drawString("Installed v" FW_VERSION "   |   Do not unplug power during update", SCREEN_W / 2, 164);
    }

    // Progress bar (y=204..248)
    int16_t bx = 116, by = 204, bw = 568, bh = 44;
    _gfx->fillRoundRect(bx, by, bw, bh, 14, COL_BG);
    _gfx->drawRoundRect(bx, by, bw, bh, 14, COL_BORDER_OFF);
    int16_t fillW = (int16_t)(((int32_t)(bw - 8) * constrain((int)pct, 0, 100)) / 100);
    if (fillW > 8) {
        _gfx->fillRoundRect(bx + 4, by + 4, fillW, bh - 8, 10, accent);
    }
    char pctTxt[16];
    snprintf(pctTxt, sizeof(pctTxt), "%u%%", (unsigned)constrain((int)pct, 0, 100));
    _gfx->setTextDatum(middle_center);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    _gfx->setTextColor(pct > 54 ? TFT_BLACK : COL_TEXT_MAIN);
    _gfx->drawString(pctTxt, SCREEN_W / 2, by + bh / 2);

    // Status message line
    _gfx->fillRect(96, 266, 608, 44, COL_CARD_OFF);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    String clean = ConfigStore::sanitizeAscii(status ? String(status) : String(""), 58);
    drawClippedText(*_gfx, clean.c_str(), SCREEN_W / 2, 288, 600, middle_center,
                    isError ? COL_WARN : COL_TEXT_MAIN);

    if (isError) {
        drawButton(280, 330, 240, 54, "Back to Dashboard", COL_BORDER_OFF, COL_TEXT_MAIN, COL_CYAN, true);
    }
}

// ============================================================================
// True Dark Bedroom Alarm Clock, Setup & Ringing Screens
// ============================================================================
static void alarmNightPalette(uint8_t colorMode, uint16_t &fg, uint16_t &dim, uint16_t &border) {
    switch (colorMode) {
        case 1:  fg = 0x9260; dim = 0x5140; border = 0x30C0; break; // Dim Amber
        case 2:  fg = 0x03E2; dim = 0x0221; border = 0x0140; break; // Dim Emerald
        case 3:  fg = 0x73AE; dim = 0x4228; border = 0x2945; break; // Dim Stealth Gray
        default: fg = 0x9800; dim = 0x5000; border = 0x3000; break; // Deep Red (best for sleep)
    }
}

static const char *alarmRepeatLabel(uint8_t r) {
    if (r == 0) return "ONCE";
    if (r == 2) return "MON-FRI";
    return "DAILY";
}

static const char *alarmColorLabel(uint8_t c) {
    if (c == 1) return "Amber";
    if (c == 2) return "Emerald";
    if (c == 3) return "Gray";
    return "Deep Red";
}

void DashboardUI::drawAlarmClock(const AlarmClockViewData &d) {
    if (!_gfx) return;
    bool entering = (_view != ScreenView::ALARM_CLOCK);
    _view = ScreenView::ALARM_CLOCK;

    uint16_t fg, dim, border;
    alarmNightPalette(d.colorMode, fg, dim, border);

    // Clear full screen only when entering to avoid full-frame flash on ticks/toggles
    if (entering) {
        _gfx->fillScreen(TFT_BLACK);
    } else {
        _gfx->fillRect(SCREEN_W - 110, 6, 102, 32, TFT_BLACK);
        _gfx->fillRect(40, 88, SCREEN_W - 80, 152, TFT_BLACK);
        _gfx->fillRect(60, 248, SCREEN_W - 120, 48, TFT_BLACK);
    }

    // Tiny subtle top-right status dot (Wi-Fi / DnD) in dim palette
    if (!d.wifiConnected) {
        _gfx->setTextDatum(top_right);
        _gfx->setFont(&fonts::Font0);
        _gfx->setTextColor(dim);
        _gfx->drawString("OFFLINE", SCREEN_W - 18, 12);
    } else if (d.dndActive) {
        drawMoonIcon(*_gfx, SCREEN_W - 26, 22, 8, dim, TFT_BLACK);
    }

    // Giant centered True Dark clock (HH:MM)
    _gfx->setTextDatum(middle_center);
    _gfx->setFont(&fonts::FreeSansBold24pt7b);
    _gfx->setTextSize(3.0f, 3.0f);
    _gfx->setTextColor(fg);
    _gfx->drawString(d.timeStr.c_str(), SCREEN_W / 2, 168);
    _gfx->setTextSize(1.0f, 1.0f);

    // Subtle date + optional bedroom sensor reading
    String sub = d.dateStr;
    if (!d.sensorText.isEmpty()) {
        if (!sub.isEmpty()) sub += "   |   ";
        sub += ConfigStore::sanitizeAscii(d.sensorText, 24);
    }
    if (!sub.isEmpty()) {
        _gfx->setFont(&fonts::FreeSansBold12pt7b);
        _gfx->setTextColor(dim);
        _gfx->drawString(sub.c_str(), SCREEN_W / 2, 272);
    }

    // Interactive Alarm Status Pill (y=312..366) — tap to toggle armed ON/OFF!
    char almTxt[40];
    if (d.snoozeActive) {
        snprintf(almTxt, sizeof(almTxt), "SNOOZED  ->  %02u:%02u", (unsigned)d.snoozeHour, (unsigned)d.snoozeMinute);
    } else if (d.alarmEnabled) {
        snprintf(almTxt, sizeof(almTxt), "ALARM  %02u:%02u  (%s)",
                 (unsigned)d.alarmHour, (unsigned)d.alarmMinute, alarmRepeatLabel(d.repeatMode));
    } else {
        snprintf(almTxt, sizeof(almTxt), "ALARM OFF  (%02u:%02u)",
                 (unsigned)d.alarmHour, (unsigned)d.alarmMinute);
    }
    _gfx->fillRoundRect(200, 312, 400, 52, 14, TFT_BLACK);
    _gfx->drawRoundRect(200, 312, 400, 52, 14, (d.alarmEnabled || d.snoozeActive) ? fg : border);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    _gfx->setTextColor((d.alarmEnabled || d.snoozeActive) ? fg : dim);
    _gfx->drawString(almTxt, SCREEN_W / 2, 338);

    // Subtle gesture hint in ultra-dim color
    _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                         : (const lgfx::IFont *)&fonts::Font0);
    _gfx->setTextDatum(middle_center);
    _gfx->setTextColor(border);
    _gfx->drawString(tr(_lang, "Double-tap or swipe for tiles", "双击或滑动返回主页"), SCREEN_W / 2, 386);

    // Ultra-dim bottom bar buttons (pure black fill + faint border, zero glare!)
    char briBtn[24];
    if (d.nightBri == 0) snprintf(briBtn, sizeof(briBtn), "Night: OFF");
    else snprintf(briBtn, sizeof(briBtn), "Night: %u%%", (unsigned)d.nightBri);

    drawButton(28,  408, 210, 50, tr(_lang, "Dashboard",   "主页"),     TFT_BLACK, dim, border);
    drawButton(295, 408, 210, 50, tr(_lang, "Alarm Setup", "闹钟设置"), TFT_BLACK, dim, border);
    drawButton(562, 408, 210, 50, briBtn,                               TFT_BLACK, dim, border);
}

void DashboardUI::drawAlarmSetup(const AlarmClockViewData &d) {
    if (!_gfx) return;
    bool entering = (_view != ScreenView::ALARM_SETUP);
    _view = ScreenView::ALARM_SETUP;

    if (entering) {
        drawSettingsHeader("Alarm Clock Setup", d.alarmEnabled ? "ARMED" : "OFF");
        _gfx->fillRect(0, BAR_H, SCREEN_W, TOAST_Y - BAR_H, TFT_BLACK);
    } else {
        // Update only the top-right status badge without wiping the whole screen!
        _gfx->fillRoundRect(SCREEN_W - 134, 10, 120, 44, 10, COL_BORDER_OFF);
        _gfx->drawRoundRect(SCREEN_W - 134, 10, 120, 44, 10, d.alarmEnabled ? COL_OK : COL_CYAN);
        _gfx->setFont(&fonts::FreeSansBold9pt7b);
        _gfx->setTextDatum(middle_center);
        _gfx->setTextColor(d.alarmEnabled ? COL_OK : COL_CYAN);
        _gfx->drawString(d.alarmEnabled ? "ARMED" : "OFF", SCREEN_W - 74, 32);
    }

    // Left Card: Alarm Time & Arm Toggle (x=22..406, y=78..424)
    if (entering) {
        _gfx->fillRoundRect(22, 78, 384, 346, 14, 0x0841);
    } else {
        _gfx->fillRect(42, 126, 344, 80, 0x0841); // Clear old HH:MM digits cleanly in place
    }
    _gfx->drawRoundRect(22, 78, 384, 346, 14, d.alarmEnabled ? COL_OK : COL_BORDER_OFF);

    _gfx->setTextDatum(middle_center);
    _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                         : (const lgfx::IFont *)&fonts::FreeSansBold9pt7b);
    _gfx->setTextColor(COL_TEXT_MUTED);
    _gfx->drawString(tr(_lang, "ALARM TIME", "闹钟时间"), 214, 102);

    char hh[6], mm[6];
    snprintf(hh, sizeof(hh), "%02u", (unsigned)d.alarmHour);
    snprintf(mm, sizeof(mm), "%02u", (unsigned)d.alarmMinute);

    _gfx->setFont(&fonts::FreeSansBold24pt7b);
    _gfx->setTextColor(d.alarmEnabled ? COL_CYAN : COL_TEXT_MUTED);
    _gfx->drawString(hh, 128, 166);
    _gfx->drawString(":", 214, 162);
    _gfx->drawString(mm, 300, 166);

    // Hour & Minute steppers
    drawButton(46,  212, 74, 48, "-1h", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);
    drawButton(132, 212, 74, 48, "+1h", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);
    drawButton(222, 212, 74, 48, "-5m", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);
    drawButton(308, 212, 74, 48, "+5m", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);

    // Big Arm ON/OFF & Repeat buttons
    drawButton(46,  280, 336, 56,
               d.alarmEnabled ? tr(_lang, "ALARM: ON", "闹钟: 开启") : tr(_lang, "ALARM: OFF", "闹钟: 关闭"),
               d.alarmEnabled ? COL_OK : COL_BORDER_OFF,
               d.alarmEnabled ? TFT_BLACK : COL_TEXT_MAIN,
               d.alarmEnabled ? COL_OK : COL_TEXT_MUTED, true);

    char repLbl[40];
    snprintf(repLbl, sizeof(repLbl), "%s: %s", tr(_lang, "Repeat", "重复"), alarmRepeatLabel(d.repeatMode));
    drawButton(46, 352, 336, 52, repLbl, COL_BG, COL_CYAN, COL_BORDER_OFF);

    // Right Card: Bedroom True-Dark Options (x=422..778, y=78..424)
    if (entering) {
        _gfx->fillRoundRect(422, 78, 356, 346, 14, 0x0841);
    }
    _gfx->drawRoundRect(422, 78, 356, 346, 14, COL_BORDER_OFF);

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                         : (const lgfx::IFont *)&fonts::FreeSansBold12pt7b);
    _gfx->setTextColor(COL_WARN);
    _gfx->drawString(tr(_lang, "Bedroom Night Mode", "卧室夜间模式"), 442, 106);

    // Alarm Only (Screen 1) toggle
    drawButton(442, 134, 316, 52,
               d.alarmHomeEnabled ? tr(_lang, "Alarm Only (Screen 1): ON", "仅闹钟模式: 开启")
                                  : tr(_lang, "Alarm Only (Screen 1): OFF", "仅闹钟模式: 关闭"),
               d.alarmHomeEnabled ? 0x12A5 : COL_BG,
               d.alarmHomeEnabled ? COL_OK : COL_TEXT_MUTED,
               d.alarmHomeEnabled ? COL_OK : COL_BORDER_OFF);

    // Night Color selector
    char colLbl[32];
    snprintf(colLbl, sizeof(colLbl), "Night Color: %s", alarmColorLabel(d.colorMode));
    uint16_t pFg, pDim, pBrd;
    alarmNightPalette(d.colorMode, pFg, pDim, pBrd);
    drawButton(442, 202, 316, 52, colLbl, TFT_BLACK, pFg, pFg);

    // Night Brightness (1%..25%) — clear old label rect so width shrinks cleanly
    char briLbl[32];
    snprintf(briLbl, sizeof(briLbl), "%s: %u%%", tr(_lang, "Night Glow", "夜间亮度"), (unsigned)d.nightBri);
    _gfx->fillRect(436, 274, 174, 40, 0x0841);
    _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                         : (const lgfx::IFont *)&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, briLbl, 442, 294, 166, middle_left, COL_TEXT_MAIN);
    drawButton(614, 270, 68, 48, "-", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);
    drawButton(690, 270, 68, 48, "+", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED, true);

    // Test Ring & Done buttons
    drawButton(442, 352, 152, 52, tr(_lang, "Test Ring", "测试闹铃"), COL_WARN, TFT_BLACK, COL_WARN);
    drawButton(606, 352, 152, 52, tr(_lang, "Night Clock", "夜间时钟"), COL_CYAN, TFT_BLACK, COL_CYAN);

    if (entering) {
        drawToast();
    }
}

void DashboardUI::redrawAlarmNightBriOnly(uint8_t nightBri) {
    if (!_gfx || _view != ScreenView::ALARM_SETUP) return;
    char briLbl[32];
    snprintf(briLbl, sizeof(briLbl), "%s: %u%%", tr(_lang, "Night Glow", "夜间亮度"), (unsigned)nightBri);
    _gfx->fillRect(436, 274, 174, 40, 0x0841);
    _gfx->setFont(_lang == UiLang::ZH_CN ? (const lgfx::IFont *)&fonts::efontCN_16
                                         : (const lgfx::IFont *)&fonts::FreeSansBold9pt7b);
    drawClippedText(*_gfx, briLbl, 442, 294, 166, middle_left, COL_TEXT_MAIN);
}

void DashboardUI::drawAlarmRinging(const AlarmClockViewData &d) {
    if (!_gfx) return;
    _view = ScreenView::ALARM_RINGING;

    _gfx->fillScreen(0x2080); // Deep warm sunrise amber-black
    for (int i = 0; i < 6; i++) {
        _gfx->drawRect(i, i, SCREEN_W - 2 * i, SCREEN_H - 2 * i, (i < 3) ? COL_WARN : COL_YELLOW);
    }

    _gfx->setTextDatum(middle_center);
    _gfx->setFont(&fonts::FreeSansBold18pt7b);
    _gfx->setTextColor(COL_YELLOW);
    _gfx->drawString("ALARM  RINGING", SCREEN_W / 2, 66);

    _gfx->setFont(&fonts::FreeSansBold24pt7b);
    _gfx->setTextSize(2.5f, 2.5f);
    _gfx->setTextColor(TFT_WHITE);
    _gfx->drawString(d.timeStr.c_str(), SCREEN_W / 2, 178);
    _gfx->setTextSize(1.0f, 1.0f);

    if (!d.dateStr.isEmpty()) {
        _gfx->setFont(&fonts::FreeSansBold12pt7b);
        _gfx->setTextColor(COL_WARN);
        _gfx->drawString(d.dateStr.c_str(), SCREEN_W / 2, 270);
    }

    char snzLbl[28];
    snprintf(snzLbl, sizeof(snzLbl), "SNOOZE (%um)", (unsigned)d.snoozeMin);
    drawButton(48,  326, 336, 108, snzLbl,       COL_CYAN, TFT_BLACK, TFT_WHITE, true);
    drawButton(416, 326, 336, 108, "STOP ALARM", COL_OK,   TFT_BLACK, TFT_WHITE, true);
}

// ============================================================================
// On-Screen Touch Keyboard (800x480)
// ============================================================================
const char *DashboardUI::kbRowChars(int row) const {
    if (_kbSym) {
        if (row == 0) return "1234567890";
        if (row == 1) return "@#$_&-+()/";
        return "*\"':;!?.,=";
    }
    if (_kbShift) {
        if (row == 0) return "QWERTYUIOP";
        if (row == 1) return "ASDFGHJKL:";
        return "ZXCVBNM.-_";
    }
    if (row == 0) return "qwertyuiop";
    if (row == 1) return "asdfghjkl:";
    return "zxcvbnm.-_";
}

void DashboardUI::openKeyboard(const char *prompt, const String &initialValue, bool maskValue) {
    _view = ScreenView::KEYBOARD;
    strncpy(_kbPrompt, prompt ? prompt : "Edit Text", sizeof(_kbPrompt) - 1);
    _kbPrompt[sizeof(_kbPrompt) - 1] = '\0';
    _kbText = initialValue;
    _kbMask = maskValue;
    _kbShift = false;
    _kbSym = false;
    drawKeyboard();
}

void DashboardUI::keyboardAppend(char c) {
    if (_kbText.length() < 240) {
        _kbText += c;
        drawKeyboard();
    }
}

void DashboardUI::keyboardBackspace() {
    if (_kbText.length() > 0) {
        _kbText.remove(_kbText.length() - 1);
        drawKeyboard();
    }
}

void DashboardUI::keyboardClear() {
    _kbText = "";
    drawKeyboard();
}

void DashboardUI::keyboardToggleShift() {
    _kbShift = !_kbShift;
    drawKeyboard();
}

void DashboardUI::keyboardToggleSymbols() {
    _kbSym = !_kbSym;
    drawKeyboard();
}

void DashboardUI::drawKeyboard() {
    if (!_gfx) return;
    _gfx->fillScreen(COL_BG);

    // Top bar
    _gfx->fillRect(0, 0, SCREEN_W, 64, COL_BAR);
    _gfx->drawFastHLine(0, 63, SCREEN_W, COL_BORDER_OFF);
    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    _gfx->setTextColor(COL_CYAN);
    _gfx->drawString(_kbPrompt, 20, 32);

    drawButton(554, 10, 110, 44, "Cancel", COL_BORDER_OFF, COL_TEXT_MAIN, COL_TEXT_MUTED);
    drawButton(676, 10, 110, 44, "Save", COL_OK, TFT_BLACK, COL_OK);

    // Input box
    _gfx->fillRoundRect(16, 76, 768, 56, 10, COL_CARD_OFF);
    _gfx->drawRoundRect(16, 76, 768, 56, 10, COL_CYAN);

    String shown;
    if (_kbMask) {
        for (size_t i = 0; i < _kbText.length(); i++) shown += '*';
    } else {
        shown = _kbText;
    }
    if (shown.length() > 42) {
        shown = "..." + shown.substring(shown.length() - 39);
    }
    shown += "_";

    _gfx->setTextDatum(middle_left);
    _gfx->setFont(&fonts::FreeSansBold12pt7b);
    _gfx->setTextColor(COL_TEXT_MAIN);
    _gfx->drawString(shown.c_str(), 30, 104);

    drawButton(692, 84, 82, 40, "Clear", COL_BORDER_OFF, COL_WARN, COL_BORDER_OFF);

    // 3 character rows (10 keys per row)
    for (int r = 0; r < 3; r++) {
        const char *chars = kbRowChars(r);
        int16_t y = 148 + r * 78;
        for (int c = 0; c < 10; c++) {
            int16_t x = 14 + c * 78;
            char s[2] = {chars[c], '\0'};
            drawButton(x, y, 70, 68, s, COL_CARD_OFF, COL_TEXT_MAIN, COL_BORDER_OFF, true);
        }
    }

    // Bottom control row (y = 382, h = 76)
    drawButton(14,  382, 118, 76, _kbSym ? "ABC" : "123#", COL_BORDER_OFF, COL_CYAN, COL_BORDER_OFF, true);
    drawButton(142, 382, 118, 76, "SHIFT",
               _kbShift ? COL_CYAN : COL_BORDER_OFF,
               _kbShift ? TFT_BLACK : COL_TEXT_MAIN,
               COL_BORDER_OFF, false);
    drawButton(270, 382, 240, 76, "SPACE", COL_CARD_OFF, COL_TEXT_MUTED, COL_BORDER_OFF, false);
    drawButton(520, 382, 70,  76, "/", COL_CARD_OFF, COL_TEXT_MAIN, COL_BORDER_OFF, true);
    drawButton(600, 382, 70,  76, ".", COL_CARD_OFF, COL_TEXT_MAIN, COL_BORDER_OFF, true);
    drawButton(680, 382, 106, 76, "BKSP", COL_ERR, TFT_WHITE, COL_ERR, false);
}

// ============================================================================
// Hit Testing across all Views
// ============================================================================
static bool inRect(int16_t x, int16_t y, int16_t rx, int16_t ry, int16_t rw, int16_t rh) {
    return x >= rx && x <= rx + rw && y >= ry && y <= ry + rh;
}

HitResult DashboardUI::hitTest(int16_t x, int16_t y) const {
    HitResult r;

    // 0. Full-screen 112 Emergency Alert (tap Dismiss button)
    if (_view == ScreenView::EMERGENCY_112) {
        if (inRect(x, y, 200, 376, 400, 88)) {
            r.area = HitArea::EMERGENCY_DISMISS;
        }
        return r;
    }

    // 0a. Voice Assistant Overlay
    if (_view == ScreenView::VOICE_ASSIST) {
        if (inRect(x, y, 134, 376, 252, 62)) { r.area = HitArea::VOICE_DONE_OR_RETRY; return r; }
        if (inRect(x, y, 414, 376, 252, 62)) { r.area = HitArea::VOICE_CANCEL; return r; }
        return r;
    }

    // 0a2. Syncing & OTA Progress screens (block accidental taps while busy!)
    if (_view == ScreenView::SYNCING) {
        return r;
    }
    if (_view == ScreenView::OTA_PROGRESS) {
        if (inRect(x, y, 270, 324, 260, 66)) { r.area = HitArea::OTA_DISMISS; }
        return r;
    }

    // 0a3. True Dark Bedroom Alarm Clock, Setup & Ringing views
    if (_view == ScreenView::ALARM_RINGING) {
        if (inRect(x, y, 40,  316, 352, 126)) { r.area = HitArea::ALM_RING_SNOOZE; return r; }
        if (inRect(x, y, 408, 316, 352, 126)) { r.area = HitArea::ALM_RING_STOP; return r; }
        return r;
    }
    if (_view == ScreenView::ALARM_CLOCK) {
        if (inRect(x, y, 190, 304, 420, 68))  { r.area = HitArea::ALM_TOGGLE_ARM; return r; }
        if (inRect(x, y, 18,  398, 230, 70))  { r.area = HitArea::ALM_OPEN_DASH; return r; }
        if (inRect(x, y, 285, 398, 230, 70))  { r.area = HitArea::ALM_OPEN_SETUP; return r; }
        if (inRect(x, y, 552, 398, 230, 70))  { r.area = HitArea::ALM_CYCLE_DIM; return r; }
        if (y < 304)                          { r.area = HitArea::ALM_OPEN_DASH; return r; }
        return r;
    }
    if (_view == ScreenView::ALARM_SETUP) {
        if (inRect(x, y, 0,   0,   150, BAR_H + 8)) { r.area = HitArea::ALM_SET_BACK; return r; }
        if (inRect(x, y, 42,  208, 82,  56))  { r.area = HitArea::ALM_SET_HOUR_DEC; return r; }
        if (inRect(x, y, 128, 208, 82,  56))  { r.area = HitArea::ALM_SET_HOUR_INC; return r; }
        if (inRect(x, y, 218, 208, 82,  56))  { r.area = HitArea::ALM_SET_MIN_DEC; return r; }
        if (inRect(x, y, 304, 208, 82,  56))  { r.area = HitArea::ALM_SET_MIN_INC; return r; }
        if (inRect(x, y, 42,  276, 344, 64))  { r.area = HitArea::ALM_SET_TOGGLE; return r; }
        if (inRect(x, y, 42,  348, 344, 60))  { r.area = HitArea::ALM_SET_REPEAT; return r; }
        if (inRect(x, y, 438, 130, 324, 60))  { r.area = HitArea::ALM_SET_HOME_TOGGLE; return r; }
        if (inRect(x, y, 438, 198, 324, 60))  { r.area = HitArea::ALM_SET_COLOR; return r; }
        if (inRect(x, y, 610, 266, 74,  56))  { r.area = HitArea::ALM_SET_BRI_DEC; return r; }
        if (inRect(x, y, 686, 266, 74,  56))  { r.area = HitArea::ALM_SET_BRI_INC; return r; }
        if (inRect(x, y, 438, 348, 160, 60))  { r.area = HitArea::ALM_SET_TEST_RING; return r; }
        if (inRect(x, y, 602, 348, 160, 60))  { r.area = HitArea::ALM_SET_BACK; return r; }
        return r;
    }

    // 0b. Interactive Entity Control Modal (Cover / Climate / Slider)
    if (_view == ScreenView::ENTITY_CONTROL) {
        if (inRect(x, y, 0, 0, 150, BAR_H + 8)) { r.area = HitArea::CTRL_CLOSE; return r; }
        if (inRect(x, y, SCREEN_W - 150, 0, 150, BAR_H + 8)) { r.area = HitArea::CTRL_OPEN_CONFIG; return r; }

        // Primary Slider
        int16_t s1y = (_ctrlKind == ControlKind::CLIMATE) ? 186 : 196;
        if (inRect(x, y, 30, s1y - 10, 740, 78)) {
            r.area = HitArea::CTRL_SLIDER1;
            r.sliderFrac = constrain((float)(x - 44) / 712.0f, 0.0f, 1.0f);
            return r;
        }

        if (_ctrlKind == ControlKind::CLIMATE) {
            if (inRect(x, y, 168, 90, 82, 72)) { r.area = HitArea::CTRL_DEC; return r; }
            if (inRect(x, y, 550, 90, 82, 72)) { r.area = HitArea::CTRL_INC; return r; }
            // HVAC mode buttons
            if (_ctrlHvacCount > 0 && y >= 258 && y <= 324) {
                int16_t gap = 10;
                int16_t bw = (712 - (_ctrlHvacCount - 1) * gap) / _ctrlHvacCount;
                for (uint8_t i = 0; i < _ctrlHvacCount; i++) {
                    int16_t bx = 44 + i * (bw + gap);
                    if (x >= bx - 2 && x <= bx + bw + 2) {
                        r.area = HitArea::CTRL_HVAC_MODE;
                        r.index = (int8_t)i;
                        return r;
                    }
                }
            }
            // Fan & Swing mode buttons
            if (y >= 332 && y <= 406) {
                if (_ctrlHasFan && _ctrlHasSwing) {
                    if (inRect(x, y, 40, 332, 354, 72)) { r.area = HitArea::CTRL_FAN_CYCLE; return r; }
                    if (inRect(x, y, 406, 332, 354, 72)) { r.area = HitArea::CTRL_SWING_CYCLE; return r; }
                } else if (_ctrlHasFan && inRect(x, y, 40, 332, 720, 72)) {
                    r.area = HitArea::CTRL_FAN_CYCLE; return r;
                } else if (_ctrlHasSwing && inRect(x, y, 40, 332, 720, 72)) {
                    r.area = HitArea::CTRL_SWING_CYCLE; return r;
                }
            }
            return r;
        }

        // Cover or Slider
        if (inRect(x, y, 148, 90, 88, 72)) { r.area = HitArea::CTRL_DEC; return r; }
        if (inRect(x, y, 564, 90, 88, 72)) { r.area = HitArea::CTRL_INC; return r; }

        if (_ctrlHasSecondary && inRect(x, y, 30, 264, 740, 70)) {
            r.area = HitArea::CTRL_SLIDER2;
            r.sliderFrac = constrain((float)(x - 44) / 712.0f, 0.0f, 1.0f);
            return r;
        }

        if (_ctrlKind == ControlKind::COVER || _ctrlIsMedia) {
            if (inRect(x, y, 40,  338, 232, 74)) { r.area = HitArea::CTRL_BTN_A; return r; }
            if (inRect(x, y, 284, 338, 232, 74)) { r.area = HitArea::CTRL_BTN_B; return r; }
            if (inRect(x, y, 528, 338, 232, 74)) { r.area = HitArea::CTRL_BTN_C; return r; }
        } else {
            if (inRect(x, y, 204, 338, 392, 74)) { r.area = HitArea::CTRL_BTN_A; return r; }
        }
        return r;
    }

    // 0c. On-Screen Tile Configurator
    if (_view == ScreenView::TILE_CONFIG) {
        if (inRect(x, y, 0, 0, 150, BAR_H + 8)) { r.area = HitArea::TCFG_CLOSE; return r; }
        if (inRect(x, y, SCREEN_W - 150, 0, 150, BAR_H + 8)) { r.area = HitArea::TCFG_SAVE; return r; }

        if (inRect(x, y, 278, 140, 98,  46)) { r.area = HitArea::TCFG_EDIT_LABEL; return r; }
        if (inRect(x, y, 28,  192, 170, 52)) { r.area = HitArea::TCFG_CYCLE_CARD; return r; }
        if (inRect(x, y, 204, 192, 170, 52)) { r.area = HitArea::TCFG_CYCLE_ICON; return r; }

        // 7 color swatches
        if (y >= 276 && y <= 332) {
            for (int i = 0; i < 7; i++) {
                int16_t sx = 32 + i * 49;
                if (x >= sx - 3 && x <= sx + 45) {
                    r.area = HitArea::TCFG_PICK_COLOR;
                    r.index = (int8_t)i;
                    return r;
                }
            }
        }
        if (inRect(x, y, 28,  350, 168, 64)) { r.area = HitArea::TCFG_CLEAR; return r; }
        if (inRect(x, y, 204, 350, 170, 64)) { r.area = HitArea::TCFG_SAVE; return r; }

        // 6 domain filter tabs
        if (y >= 82 && y <= 126) {
            for (int i = 0; i < 6; i++) {
                int16_t fx = 410 + i * 61;
                if (x >= fx - 2 && x <= fx + 58) {
                    r.area = HitArea::TCFG_FILTER;
                    r.index = (int8_t)i;
                    return r;
                }
            }
        }
        // 5 entity rows
        for (uint8_t i = 0; i < _tcfgEntityCount; i++) {
            int16_t ry = 130 + i * 48;
            if (inRect(x, y, 408, ry - 2, 366, 46)) {
                r.area = HitArea::TCFG_PICK_ENTITY;
                r.index = (int8_t)i;
                return r;
            }
        }
        if (inRect(x, y, 408, 374, 96, 48)) { r.area = HitArea::TCFG_PAGE_PREV; return r; }
        if (inRect(x, y, 680, 374, 96, 48)) { r.area = HitArea::TCFG_PAGE_NEXT; return r; }
        return r;
    }

    // 1. Keyboard mode
    if (_view == ScreenView::KEYBOARD) {
        if (inRect(x, y, 550, 4, 118, 56)) { r.area = HitArea::KB_CANCEL; return r; }
        if (inRect(x, y, 672, 4, 118, 56)) { r.area = HitArea::KB_SAVE; return r; }
        if (inRect(x, y, 688, 80, 90, 48)) { r.area = HitArea::KB_CLEAR; return r; }

        for (int row = 0; row < 3; row++) {
            int16_t ry = 148 + row * 78;
            if (y >= ry - 2 && y <= ry + 70) {
                const char *chars = kbRowChars(row);
                for (int col = 0; col < 10; col++) {
                    int16_t rx = 14 + col * 78;
                    if (x >= rx - 2 && x <= rx + 72) {
                        r.area = HitArea::KB_KEY;
                        r.keyChar = chars[col];
                        return r;
                    }
                }
            }
        }
        if (y >= 378 && y <= 464) {
            if (inRect(x, y, 10,  378, 126, 84)) { r.area = HitArea::KB_SYM; return r; }
            if (inRect(x, y, 138, 378, 126, 84)) { r.area = HitArea::KB_SHIFT; return r; }
            if (inRect(x, y, 266, 378, 248, 84)) { r.area = HitArea::KB_SPACE; return r; }
            if (inRect(x, y, 516, 378, 78,  84)) { r.area = HitArea::KB_KEY; r.keyChar = '/'; return r; }
            if (inRect(x, y, 596, 378, 78,  84)) { r.area = HitArea::KB_KEY; r.keyChar = '.'; return r; }
            if (inRect(x, y, 676, 378, 114, 84)) { r.area = HitArea::KB_BKSP; return r; }
        }
        return r;
    }

    // 2. Settings Views (shared Back button in top-left)
    if (_view == ScreenView::SETTINGS_MENU || _view == ScreenView::SETTINGS_WIFI ||
        _view == ScreenView::SETTINGS_HA   || _view == ScreenView::SETTINGS_UM   ||
        _view == ScreenView::SETTINGS_DEVICE) {
        if (inRect(x, y, 0, 0, 150, BAR_H + 8)) {
            r.area = HitArea::SETTINGS_BACK;
            return r;
        }
        if (_view == ScreenView::SETTINGS_MENU) {
            if (inRect(x, y, SCREEN_W - 142, 0, 142, BAR_H + 8)) { r.area = HitArea::ALM_OPEN_SETUP; return r; }
            if (inRect(x, y, 22,  80,  370, 162)) { r.area = HitArea::MENU_WIFI; return r; }
            if (inRect(x, y, 408, 80,  370, 162)) { r.area = HitArea::MENU_HA; return r; }
            if (inRect(x, y, 22,  258, 370, 162)) { r.area = HitArea::MENU_UM; return r; }
            if (inRect(x, y, 408, 258, 370, 162)) { r.area = HitArea::MENU_DEVICE; return r; }
            return r;
        }
        if (_view == ScreenView::SETTINGS_DEVICE) {
            if (inRect(x, y, SCREEN_W - 142, 0, 142, BAR_H + 8)) { r.area = HitArea::DEV_LANG_TOGGLE; return r; }
            if (!DisplayHardware::HAS_AUDIO) {
                if (inRect(x, y, 362, 178, 190, 48)) { r.area = HitArea::DEV_LANG_TOGGLE; return r; }
                if (inRect(x, y, 564, 178, 200, 48)) { r.area = HitArea::ALM_OPEN_SETUP; return r; }
            }
            if (inRect(x, y, 30,  98, 610, 62)) {
                r.area = HitArea::DEV_BRI_SLIDER;
                r.sliderFrac = constrain((float)(x - 38) / 594.0f, 0.0f, 1.0f);
                return r;
            }
            if (inRect(x, y, 642, 100, 62,  56)) { r.area = HitArea::DEV_BRI_DEC; return r; }
            if (inRect(x, y, 706, 100, 62,  56)) { r.area = HitArea::DEV_BRI_INC; return r; }

            // Voice ("Okay Nabu") controls row (y=176..228)
            if (DisplayHardware::HAS_AUDIO) {
                if (inRect(x, y, 242, 176, 154, 50)) { r.area = HitArea::DEV_VOICE_TOGGLE; return r; }
                if (inRect(x, y, 398, 176, 142, 50)) { r.area = HitArea::DEV_VOICE_TTS; return r; }
                if (inRect(x, y, 542, 176, 118, 50)) { r.area = HitArea::DEV_VOICE_GAIN; return r; }
                if (inRect(x, y, 662, 176, 110, 50)) { r.area = HitArea::DEV_VOICE_TEST; return r; }
            }

            // Screen Sleep card (y=240..434)
            if (inRect(x, y, 238, 282, 68,  44)) { r.area = HitArea::DEV_SLEEP_DEC; return r; }
            if (inRect(x, y, 308, 282, 72,  44)) { r.area = HitArea::DEV_SLEEP_INC; return r; }
            if (inRect(x, y, 172, 326, 208, 44)) { r.area = HitArea::DEV_SLEEP_MODE; return r; }
            if (inRect(x, y, 32,  374, 172, 52)) { r.area = HitArea::DEV_SLEEP_NOW; return r; }
            if (inRect(x, y, 208, 374, 172, 52)) { r.area = HitArea::DEV_REBOOT; return r; }

            // Do Not Disturb card (y=240..434)
            if (inRect(x, y, 648, 243, 126, 44)) { r.area = HitArea::DEV_DND_TOGGLE; return r; }
            if (inRect(x, y, 572, 288, 198, 44)) { r.area = HitArea::DEV_DND_SCHED; return r; }
            if (inRect(x, y, 418, 372, 82,  50)) { r.area = HitArea::DEV_DND_START_DEC; return r; }
            if (inRect(x, y, 502, 372, 82,  50)) { r.area = HitArea::DEV_DND_START_INC; return r; }
            if (inRect(x, y, 600, 372, 82,  50)) { r.area = HitArea::DEV_DND_END_DEC; return r; }
            if (inRect(x, y, 686, 372, 84,  50)) { r.area = HitArea::DEV_DND_END_INC; return r; }
            return r;
        }
        if (_view == ScreenView::SETTINGS_WIFI) {
            if (inRect(x, y, 280, 140, 100, 46)) { r.area = HitArea::WIFI_EDIT_SSID; return r; }
            if (inRect(x, y, 280, 200, 100, 46)) { r.area = HitArea::WIFI_EDIT_PASS; return r; }
            if (inRect(x, y, 32,  352, 170, 58)) { r.area = HitArea::WIFI_RECONNECT; return r; }
            if (inRect(x, y, 210, 352, 170, 58)) { r.area = HitArea::WIFI_START_AP; return r; }
            if (inRect(x, y, 662, 88,  108, 46)) { r.area = HitArea::WIFI_SCAN; return r; }
            for (uint8_t i = 0; i < _wifiScanCount; i++) {
                int16_t ry = 144 + i * 54;
                if (inRect(x, y, 420, ry - 2, 348, 48)) {
                    r.area = HitArea::WIFI_PICK_NET;
                    r.index = (int8_t)i;
                    return r;
                }
            }
            return r;
        }
        if (_view == ScreenView::SETTINGS_HA) {
            if (inRect(x, y, 586, 148, 168, 56)) { r.area = HitArea::HA_EDIT_URL; return r; }
            if (inRect(x, y, 586, 220, 168, 56)) { r.area = HitArea::HA_EDIT_TOKEN; return r; }
            if (inRect(x, y, 44,  344, 226, 62)) { r.area = HitArea::HA_RECONNECT; return r; }
            if (inRect(x, y, 287, 344, 226, 62)) { r.area = HitArea::HA_AUTOFILL; return r; }
            if (inRect(x, y, 530, 344, 226, 62)) { r.area = HitArea::HA_GO_DASH; return r; }
            return r;
        }
        if (_view == ScreenView::SETTINGS_UM) {
            if (inRect(x, y, 598, 78,  180, 64)) { r.area = HitArea::UM_TOGGLE; return r; }
            if (inRect(x, y, 678, 164, 92,  44)) { r.area = HitArea::UM_EDIT_NAME; return r; }
            if (inRect(x, y, 678, 208, 92,  44)) { r.area = HitArea::UM_EDIT_MESH_CH; return r; }
            if (inRect(x, y, 492, 252, 136, 44)) { r.area = HitArea::UM_EDIT_SALT; return r; }
            if (inRect(x, y, 632, 252, 138, 44)) { r.area = HitArea::UM_EDIT_NETKEY; return r; }
            if (inRect(x, y, 500, 300, 44,  44)) { r.area = HitArea::UM_INT_DEC; return r; }
            if (inRect(x, y, 544, 300, 44,  44)) { r.area = HitArea::UM_INT_INC; return r; }
            if (inRect(x, y, 676, 300, 44,  44)) { r.area = HitArea::UM_CH_DEC; return r; }
            if (inRect(x, y, 722, 300, 48,  44)) { r.area = HitArea::UM_CH_INC; return r; }
            if (inRect(x, y, 416, 354, 174, 60)) { r.area = HitArea::UM_SCAN_WIJKS; return r; }
            if (inRect(x, y, 594, 354, 176, 60)) { r.area = HitArea::UM_SEND_NOW; return r; }
            return r;
        }
    }

    // 3. Dashboard / Setup Header bar
    if (y <= BAR_H + 8) {
        if (x >= 245 && x <= 350) {
            r.area = HitArea::OPEN_CLOCK;
            return r;
        }
        if (DisplayHardware::HAS_AUDIO && x >= MIC_X - 4 && x <= MIC_X + MIC_W + 4) {
            r.area = HitArea::VOICE_MIC;
            return r;
        }
        if (x >= SET_X - 4 && x <= SET_X + SET_W + 4) {
            r.area = HitArea::OPEN_SETTINGS;
            return r;
        }
        if (x >= BRI_X - 4 && x <= BRI_X + BRI_W + 4) {
            r.area = HitArea::BRIGHTNESS;
            return r;
        }
        if (x >= PREV_X - 8 && x < (PREV_X + PREV_W + NEXT_X) / 2) {
            r.area = HitArea::NAV_PREV;
            return r;
        }
        if (x >= (PREV_X + PREV_W + NEXT_X) / 2) {
            r.area = HitArea::NAV_NEXT;
            return r;
        }
        r.area = HitArea::NAV_NEXT;
        return r;
    }

    if (_view == ScreenView::SETUP) {
        r.area = HitArea::SETUP_TAP;
        return r;
    }

    for (uint8_t i = 0; i < TILE_COUNT; i++) {
        int16_t tx = TILE_X[i % TILE_COLS];
        int16_t ty = TILE_Y[i / TILE_COLS];
        if (x >= tx - 4 && x <= tx + TILE_W + 4 && y >= ty - 4 && y <= ty + TILE_H + 4) {
            r.area = _tiles[i].defined ? HitArea::TILE : HitArea::TILE_EMPTY;
            r.index = (int8_t)i;
            return r;
        }
    }

    return r;
}
