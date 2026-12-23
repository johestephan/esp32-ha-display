#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_lcd_panel_ops.h>

#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// Direct 1:1 native 1024x600 RGB565 framebuffer wrapped as an LGFX_Sprite
// (ZERO scaling, ZERO extra buffer copy, razor-sharp native pixels!)
using LGFX_Display = lgfx::LGFX_Sprite;

struct TouchPoint {
    bool touched = false;
    int16_t x = 0;
    int16_t y = 0;
};

enum class ChimeType : uint8_t {
    WAKE = 0,
    DONE,
    ERROR_TONE,
    EMERGENCY_112,
    ALARM_RING
};

class DisplayHardware {
public:
    static constexpr int16_t DISPLAY_WIDTH   = 800;  // Logical UI canvas (centered 1:1, no scaling)
    static constexpr int16_t DISPLAY_HEIGHT  = 480;
    static constexpr int16_t PANEL_WIDTH     = 1024; // Physical Waveshare 7B panel
    static constexpr int16_t PANEL_HEIGHT    = 600;
    static constexpr int16_t UI_OFFSET_X     = (PANEL_WIDTH  - DISPLAY_WIDTH)  / 2; // 112 px
    static constexpr int16_t UI_OFFSET_Y     = (PANEL_HEIGHT - DISPLAY_HEIGHT) / 2; // 60 px
    static constexpr bool    HAS_AUDIO       = false;

    // Shared I2C Bus (CH32V003 / CH422G IO Expander + GT911 Touch + PCF85063 RTC)
    static constexpr uint8_t I2C_SDA_PIN     = 8;
    static constexpr uint8_t I2C_SCL_PIN     = 9;
    static constexpr uint8_t GT911_INT_PIN   = 4;
    static constexpr uint8_t GT911_ADDR_PRI  = 0x5D;
    static constexpr uint8_t GT911_ADDR_ALT  = 0x14;

    // Waveshare IO Expander addresses (CH32V003 = 0x24 only; CH422G = 0x24 + 0x38)
    static constexpr uint8_t IOEXT_ADDR      = 0x24;
    static constexpr uint8_t CH422G_OUT_ADDR = 0x38;
    static constexpr uint8_t IOEXT_REG_MODE  = 0x02;
    static constexpr uint8_t IOEXT_REG_OUT   = 0x03;
    static constexpr uint8_t IOEXT_REG_IN    = 0x04;
    static constexpr uint8_t IOEXT_REG_PWM   = 0x05;

    // EXIO bit definitions on Waveshare ESP32-S3-Touch-LCD-7B
    static constexpr uint8_t EXIO_TP_RST     = (1U << 1);
    static constexpr uint8_t EXIO_BL_EN      = (1U << 2);
    static constexpr uint8_t EXIO_LCD_RST    = (1U << 3);
    static constexpr uint8_t EXIO_SD_CS      = (1U << 4);
    static constexpr uint8_t EXIO_USB_SEL    = (1U << 5);
    static constexpr uint8_t EXIO_LCD_VDD_EN = (1U << 6);

    LGFX_Display gfx;

    bool begin();
    void setBrightness(uint8_t percent); // 0 = off, 1..100 = smooth PWM on CH32V003
    uint8_t getBrightness() const { return _brightnessPct; }
    bool isCoMcuDetected() const { return _ioExpanderType != 0; }
    uint8_t getTouchAddress() const { return _gt911Addr; }

    // Fill the outer 1024x600 border around the centered 1:1 UI area (e.g. black for Night Clock, COL_BG for Dashboard)
    void fillOuterFrame(uint16_t color565);

    // Flush CPU cache for the live framebuffer (near-instant <1ms!)
    void markDirty() {}
    void present(bool force = false);

    TouchPoint readTouch();

    // No-op audio stubs (Waveshare 5B / 7B has no onboard mic/speaker)
    bool startMic(uint32_t sampleRate = 16000) { (void)sampleRate; return false; }
    void stopMic() {}
    bool isMicRunning() const { return false; }
    size_t readMicSamples(int16_t *dst, size_t maxSamples, uint32_t timeoutMs = 40) {
        (void)dst; (void)maxSamples; (void)timeoutMs; return 0;
    }
    bool playMonoPcm16(const int16_t *samples, size_t sampleCount, uint32_t sampleRate, float gain = 1.0f) {
        (void)samples; (void)sampleCount; (void)sampleRate; (void)gain; return false;
    }
    void playChime(ChimeType type) { (void)type; }
    void setSpeakerAmp(bool enabled) { (void)enabled; }

private:
    esp_lcd_panel_handle_t _panelHandle = nullptr;
    uint16_t *_fb = nullptr;
    SemaphoreHandle_t _i2cMutex = nullptr;

    uint8_t _ioExpanderType = 0; // 0=none, 1=CH32V003 (0x24 PWM), 2=CH422G (0x24+0x38)
    uint8_t _exioMask = 0;
    uint8_t _gt911Addr = 0;
    uint8_t _brightnessPct = 85;
    uint16_t _lastOuterColor = 0xFFFF;
    bool _lastTouched = false;
    int16_t _lastX = 0;
    int16_t _lastY = 0;
    unsigned long _lastTouchReadMs = 0;
    unsigned long _lastPresentMs = 0;
    uint32_t _rowHash[DISPLAY_HEIGHT] = {0};
    bool _forceBlit = true;

    bool probeI2C(uint8_t addr);
    bool ioExtWriteReg(uint8_t reg, uint8_t val);
    bool ioExtSetOutputMask(uint8_t mask);
    bool gt911ReadReg(uint16_t reg, uint8_t *buf, size_t len);
    bool gt911WriteReg(uint16_t reg, uint8_t val);
};
