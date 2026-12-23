#include "DisplayHardware.h"
#include <cstring>
#include <esp_cache.h>

namespace {
struct ScopedMutex {
    SemaphoreHandle_t m;
    bool locked = false;
    ScopedMutex(SemaphoreHandle_t mtx, TickType_t waitTicks = pdMS_TO_TICKS(100)) : m(mtx) {
        if (m) locked = (xSemaphoreTake(m, waitTicks) == pdTRUE);
    }
    ~ScopedMutex() {
        if (m && locked) xSemaphoreGive(m);
    }
};
} // namespace

bool DisplayHardware::probeI2C(uint8_t addr) {
    ScopedMutex lk(_i2cMutex);
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

bool DisplayHardware::ioExtWriteReg(uint8_t reg, uint8_t val) {
    ScopedMutex lk(_i2cMutex);
    Wire.beginTransmission(IOEXT_ADDR);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

bool DisplayHardware::ioExtSetOutputMask(uint8_t mask) {
    _exioMask = mask;
    if (_ioExpanderType == 1) {
        return ioExtWriteReg(IOEXT_REG_OUT, _exioMask);
    } else if (_ioExpanderType == 2) {
        ScopedMutex lk(_i2cMutex);
        Wire.beginTransmission(CH422G_OUT_ADDR);
        Wire.write(_exioMask);
        return Wire.endTransmission() == 0;
    }
    return false;
}

bool DisplayHardware::gt911ReadReg(uint16_t reg, uint8_t *buf, size_t len) {
    if (_gt911Addr == 0) return false;
    ScopedMutex lk(_i2cMutex, pdMS_TO_TICKS(30));
    if (_i2cMutex && !lk.locked) return false;

    Wire.beginTransmission(_gt911Addr);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    if (Wire.endTransmission(false) != 0) {
        return false;
    }
    size_t got = Wire.requestFrom((int)_gt911Addr, (int)len);
    if (got != len) return false;
    for (size_t i = 0; i < len; i++) {
        buf[i] = Wire.read();
    }
    return true;
}

bool DisplayHardware::gt911WriteReg(uint16_t reg, uint8_t val) {
    if (_gt911Addr == 0) return false;
    ScopedMutex lk(_i2cMutex, pdMS_TO_TICKS(30));
    if (_i2cMutex && !lk.locked) return false;

    Wire.beginTransmission(_gt911Addr);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

bool DisplayHardware::begin() {
    if (!_i2cMutex) _i2cMutex = xSemaphoreCreateMutex();

    // Start shared I2C bus (100 kHz for CH32V003 / CH422G / GT911)
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 100000);
    delay(40);

    Serial.print("[hw] Waveshare I2C scan:");
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        if (probeI2C(addr)) {
            Serial.printf(" 0x%02X", addr);
        }
    }
    Serial.println();

    bool has24 = probeI2C(IOEXT_ADDR);
    bool has38 = probeI2C(CH422G_OUT_ADDR);
    if (has24 && has38) {
        _ioExpanderType = 2; // CH422G
        ScopedMutex lk(_i2cMutex);
        Wire.beginTransmission(IOEXT_ADDR);
        Wire.write(0x01);
        Wire.endTransmission();
        Serial.println("[hw] IO Expander detected: CH422G (0x24/0x38)");
    } else if (has24) {
        _ioExpanderType = 1; // CH32V003 IO_EXTENSION
        ioExtWriteReg(IOEXT_REG_MODE, 0xFF);
        Serial.println("[hw] IO Expander detected: CH32V003 IO_EXTENSION (0x24, PWM backlight)");
    } else {
        _ioExpanderType = 0;
        Serial.println("[hw] WARNING: No Waveshare IO Expander detected at 0x24!");
    }

    // Reset LCD panel (EXIO3) & GT911 touch (EXIO1) with INT (GPIO 4) LOW -> selects 0x5D
    pinMode(GT911_INT_PIN, OUTPUT);
    digitalWrite(GT911_INT_PIN, LOW);

    ioExtSetOutputMask(EXIO_SD_CS | EXIO_LCD_VDD_EN);
    delay(50);

    ioExtSetOutputMask(EXIO_SD_CS | EXIO_LCD_VDD_EN | EXIO_LCD_RST | EXIO_TP_RST | EXIO_BL_EN);
    delay(150);
    pinMode(GT911_INT_PIN, INPUT);
    delay(50);

    for (int attempt = 0; attempt < 5; attempt++) {
        if (probeI2C(GT911_ADDR_PRI)) {
            _gt911Addr = GT911_ADDR_PRI;
            break;
        } else if (probeI2C(GT911_ADDR_ALT)) {
            _gt911Addr = GT911_ADDR_ALT;
            break;
        }
        delay(50);
    }

    Serial.printf("[hw] Waveshare 1024x600 NATIVE 1:1: IOExt=%u GT911=0x%02X\n",
                  (unsigned)_ioExpanderType, _gt911Addr);

    if (_gt911Addr != 0) {
        gt911WriteReg(0x814E, 0x00);
    }

    // Initialize native ESP-IDF RGB LCD panel (Waveshare ESP32-S3-Touch-LCD-7B centered porches)
    // 24 MHz (exact 240 / 10 integer divider) -> ~31.5 Hz rock-steady with low PSRAM DMA load
    esp_lcd_rgb_panel_config_t panel_config = {};
    panel_config.clk_src = LCD_CLK_SRC_DEFAULT;
    panel_config.timings.pclk_hz = 24000000;
    panel_config.timings.h_res = PANEL_WIDTH;
    panel_config.timings.v_res = PANEL_HEIGHT;
    panel_config.timings.hsync_pulse_width = 20;
    panel_config.timings.hsync_back_porch  = 152;
    panel_config.timings.hsync_front_porch = 16;
    panel_config.timings.vsync_pulse_width = 3;
    panel_config.timings.vsync_back_porch  = 20;
    panel_config.timings.vsync_front_porch = 12;
    panel_config.timings.flags.pclk_active_neg = 1;

    panel_config.data_width = 16;
    panel_config.num_fbs = 1;
    panel_config.bounce_buffer_size_px = PANEL_WIDTH * 20; // 20 evenly divides 600 height (30 blocks)
    panel_config.dma_burst_size = 64;

    panel_config.hsync_gpio_num = GPIO_NUM_46;
    panel_config.vsync_gpio_num = GPIO_NUM_3;
    panel_config.de_gpio_num    = GPIO_NUM_5;
    panel_config.pclk_gpio_num  = GPIO_NUM_7;
    panel_config.disp_gpio_num  = GPIO_NUM_NC;

    const int data_pins[16] = {
        GPIO_NUM_14, GPIO_NUM_38, GPIO_NUM_18, GPIO_NUM_17, GPIO_NUM_10,             // B0..B4
        GPIO_NUM_39, GPIO_NUM_0,  GPIO_NUM_45, GPIO_NUM_48, GPIO_NUM_47, GPIO_NUM_21,// G0..G5
        GPIO_NUM_1,  GPIO_NUM_2,  GPIO_NUM_42, GPIO_NUM_41, GPIO_NUM_40              // R0..R4
    };
    for (int i = 0; i < 16; i++) {
        panel_config.data_gpio_nums[i] = (gpio_num_t)data_pins[i];
    }
    panel_config.flags.fb_in_psram = 1;

    esp_err_t err = esp_lcd_new_rgb_panel(&panel_config, &_panelHandle);
    Serial.printf("[hw] esp_lcd_new_rgb_panel: %s\n", esp_err_to_name(err));
    if (err != ESP_OK) return false;

    err = esp_lcd_panel_reset(_panelHandle);
    err = esp_lcd_panel_init(_panelHandle);
    Serial.printf("[hw] esp_lcd_panel_init: %s\n", esp_err_to_name(err));

    void *fbPtr = nullptr;
    err = esp_lcd_rgb_panel_get_frame_buffer(_panelHandle, 1, &fbPtr);
    _fb = reinterpret_cast<uint16_t *>(fbPtr);
    Serial.printf("[hw] Direct RGB FB: %s ptr=%p (zero-copy 1:1!)\n", esp_err_to_name(err), _fb);
    if (!_fb) return false;

    // Allocate 800x480 1:1 nonswapped RGB565 canvas in PSRAM (ZERO scaling, ZERO byte-swap!)
    gfx.setPsram(true);
    gfx.setColorDepth(lgfx::color_depth_t::rgb565_nonswapped);
    if (!gfx.createSprite(DISPLAY_WIDTH, DISPLAY_HEIGHT)) {
        Serial.println("[hw] ERROR: Failed to allocate 800x480 PSRAM canvas!");
        return false;
    }
    gfx.fillScreen(0x0000);
    memset(_fb, 0, (size_t)PANEL_WIDTH * PANEL_HEIGHT * sizeof(uint16_t));
    _lastOuterColor = 0x0000;
    _forceBlit = true;

    esp_cache_msync(_fb, (size_t)PANEL_WIDTH * PANEL_HEIGHT * sizeof(uint16_t),
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);

    setBrightness(_brightnessPct);
    return true;
}

void DisplayHardware::fillOuterFrame(uint16_t color565) {
    if (!_fb || color565 == _lastOuterColor) return;
    _lastOuterColor = color565;

    uint32_t c32 = ((uint32_t)color565 << 16) | color565;
    // Top & bottom borders (full 1024px wide)
    for (int16_t y = 0; y < UI_OFFSET_Y; y++) {
        uint32_t *top = reinterpret_cast<uint32_t *>(_fb + (size_t)y * PANEL_WIDTH);
        uint32_t *bot = reinterpret_cast<uint32_t *>(_fb + (size_t)(UI_OFFSET_Y + DISPLAY_HEIGHT + y) * PANEL_WIDTH);
        for (int16_t i = 0; i < PANEL_WIDTH / 2; i++) {
            top[i] = c32;
            bot[i] = c32;
        }
    }
    // Left & right borders (112px wide each)
    for (int16_t y = UI_OFFSET_Y; y < UI_OFFSET_Y + DISPLAY_HEIGHT; y++) {
        uint32_t *row = reinterpret_cast<uint32_t *>(_fb + (size_t)y * PANEL_WIDTH);
        uint32_t *rgt = reinterpret_cast<uint32_t *>(_fb + (size_t)y * PANEL_WIDTH + UI_OFFSET_X + DISPLAY_WIDTH);
        for (int16_t i = 0; i < UI_OFFSET_X / 2; i++) {
            row[i] = c32;
            rgt[i] = c32;
        }
    }

    esp_cache_msync(_fb, (size_t)PANEL_WIDTH * PANEL_HEIGHT * sizeof(uint16_t),
                    ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
}

void DisplayHardware::setBrightness(uint8_t percent) {
    if (percent > 100) percent = 100;
    _brightnessPct = percent;
    if (_ioExpanderType == 0) return;

    if (percent == 0) {
        ioExtSetOutputMask(_exioMask & (uint8_t)(~EXIO_BL_EN));
        if (_ioExpanderType == 1) {
            ioExtWriteReg(IOEXT_REG_PWM, 255);
        }
        return;
    }

    if ((_exioMask & EXIO_BL_EN) == 0) {
        ioExtSetOutputMask(_exioMask | EXIO_BL_EN);
    }

    if (_ioExpanderType == 1) {
        uint8_t invPct = (uint8_t)(100U - percent);
        if (invPct > 97) invPct = 97;
        uint8_t duty = (uint8_t)((invPct * 255U + 50U) / 100U);
        if (percent == 100) duty = 0;
        else if (percent == 1) duty = 247;
        bool okPwm = ioExtWriteReg(IOEXT_REG_PWM, duty);
        Serial.printf("[hw] setBrightness(%u%%) -> exio=0x%02X pwm=%u (%s)\n",
                      (unsigned)percent, (unsigned)_exioMask, (unsigned)duty, okPwm ? "ok" : "err");
    }
}

void DisplayHardware::present(bool force) {
    unsigned long now = millis();
    if (!force && (now - _lastPresentMs) < 25) return;

    const uint16_t *src = reinterpret_cast<const uint16_t *>(gfx.getBuffer());
    if (!src || !_fb) return;

    uint32_t tStart = micros();
    int16_t minY = DISPLAY_HEIGHT, maxY = -1, rowsUpdated = 0;
    constexpr int16_t ROW_WORDS = DISPLAY_WIDTH / 2;

    // Zero-scaling, zero-swap 1:1 row memcpy ONLY for rows whose content changed
    for (int16_t sy = 0; sy < DISPLAY_HEIGHT; sy++) {
        const uint32_t *w32 = reinterpret_cast<const uint32_t *>(src + (size_t)sy * DISPLAY_WIDTH);
        uint32_t h = 2166136261u;
        for (int16_t i = 0; i < ROW_WORDS; i += 8) {
            h ^= w32[i];
            h *= 16777619u;
        }
        if (force || _forceBlit || h != _rowHash[sy]) {
            _rowHash[sy] = h;
            memcpy(_fb + (size_t)(UI_OFFSET_Y + sy) * PANEL_WIDTH + UI_OFFSET_X,
                   src + (size_t)sy * DISPLAY_WIDTH,
                   DISPLAY_WIDTH * sizeof(uint16_t));
            if (sy < minY) minY = sy;
            maxY = sy;
            rowsUpdated++;
        }
    }

    if (rowsUpdated > 0) {
        size_t spanBytes = (size_t)(maxY - minY + 1) * PANEL_WIDTH * sizeof(uint16_t);
        esp_cache_msync(_fb + (size_t)(UI_OFFSET_Y + minY) * PANEL_WIDTH, spanBytes,
                        ESP_CACHE_MSYNC_FLAG_DIR_C2M | ESP_CACHE_MSYNC_FLAG_UNALIGNED);
        if (rowsUpdated >= 200) {
            Serial.printf("[hw] 1:1 blit(%d rows) %lu ms\n", rowsUpdated,
                          (unsigned long)((micros() - tStart) / 1000UL));
        }
    }
    _forceBlit = false;
    _lastPresentMs = now;
}

TouchPoint DisplayHardware::readTouch() {
    TouchPoint pt;
    if (_gt911Addr == 0) return pt;

    unsigned long now = millis();
    if (now - _lastTouchReadMs < 10) {
        pt.touched = _lastTouched;
        pt.x = _lastX;
        pt.y = _lastY;
        return pt;
    }
    _lastTouchReadMs = now;

    uint8_t status = 0;
    if (!gt911ReadReg(0x814E, &status, 1)) {
        pt.touched = _lastTouched;
        pt.x = _lastX;
        pt.y = _lastY;
        return pt;
    }

    bool ready = (status & 0x80) != 0;
    uint8_t count = status & 0x0F;

    if (!ready) {
        pt.touched = _lastTouched;
        pt.x = _lastX;
        pt.y = _lastY;
        return pt;
    }

    if (count > 0 && count <= 5) {
        uint8_t raw[4];
        if (gt911ReadReg(0x8150, raw, 4)) {
            int16_t rx = (int16_t)(raw[0] | (raw[1] << 8));
            int16_t ry = (int16_t)(raw[2] | (raw[3] << 8));
            if (rx >= 0 && rx < PANEL_WIDTH && ry >= 0 && ry < PANEL_HEIGHT) {
                // Convert physical 1024x600 touch -> 1:1 centered 800x480 logical coords
                _lastX = (int16_t)(rx - UI_OFFSET_X);
                _lastY = (int16_t)(ry - UI_OFFSET_Y);
                _lastTouched = true;
            }
        }
    } else {
        _lastTouched = false;
    }

    gt911WriteReg(0x814E, 0x00);

    pt.touched = _lastTouched;
    pt.x = _lastX;
    pt.y = _lastY;
    return pt;
}
