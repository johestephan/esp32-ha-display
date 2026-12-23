#pragma once

#include <Arduino.h>
#include <Wire.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>

class LGFX_Display : public lgfx::LGFX_Device {
public:
    lgfx::Bus_RGB   _bus_instance;
    lgfx::Panel_RGB _panel_instance;

    LGFX_Display() {
        {
            auto cfg = _panel_instance.config();
            cfg.memory_width  = 800;
            cfg.memory_height = 480;
            cfg.panel_width   = 800;
            cfg.panel_height  = 480;
            cfg.offset_x      = 0;
            cfg.offset_y      = 0;
            _panel_instance.config(cfg);
        }
        {
            auto cfg = _panel_instance.config_detail();
            cfg.use_psram = 1;
            _panel_instance.config_detail(cfg);
        }
        {
            auto cfg = _bus_instance.config();
            cfg.panel = &_panel_instance;

            // CrowPanel Advance 7.0" (V1.2 / V1.3 / V1.4 / V1.5) RGB565 bus
            cfg.pin_d0  = GPIO_NUM_21; // B0
            cfg.pin_d1  = GPIO_NUM_47; // B1
            cfg.pin_d2  = GPIO_NUM_48; // B2
            cfg.pin_d3  = GPIO_NUM_45; // B3
            cfg.pin_d4  = GPIO_NUM_38; // B4

            cfg.pin_d5  = GPIO_NUM_9;  // G0
            cfg.pin_d6  = GPIO_NUM_10; // G1
            cfg.pin_d7  = GPIO_NUM_11; // G2
            cfg.pin_d8  = GPIO_NUM_12; // G3
            cfg.pin_d9  = GPIO_NUM_13; // G4
            cfg.pin_d10 = GPIO_NUM_14; // G5

            cfg.pin_d11 = GPIO_NUM_7;  // R0
            cfg.pin_d12 = GPIO_NUM_17; // R1
            cfg.pin_d13 = GPIO_NUM_18; // R2
            cfg.pin_d14 = GPIO_NUM_3;  // R3
            cfg.pin_d15 = GPIO_NUM_46; // R4

            cfg.pin_henable = GPIO_NUM_42; // DE
            cfg.pin_vsync   = GPIO_NUM_41;
            cfg.pin_hsync   = GPIO_NUM_40;
            cfg.pin_pclk    = GPIO_NUM_39;

            // 12 MHz (exact 240 MHz / 20 integer divider) eliminates fractional PCLK jitter
            // and leaves generous OPI PSRAM bandwidth for Wi-Fi, WebSockets, and Voice AI
            cfg.freq_write = 12000000;

            cfg.hsync_polarity    = 0;
            cfg.hsync_front_porch = 8;
            cfg.hsync_pulse_width = 4;
            cfg.hsync_back_porch  = 8;

            cfg.vsync_polarity    = 0;
            cfg.vsync_front_porch = 8;
            cfg.vsync_pulse_width = 4;
            cfg.vsync_back_porch  = 8;

            cfg.pclk_idle_high = 1;
            _bus_instance.config(cfg);
        }
        _panel_instance.setBus(&_bus_instance);
        setPanel(&_panel_instance);
    }
};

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
    static constexpr int16_t DISPLAY_WIDTH   = 800;
    static constexpr int16_t DISPLAY_HEIGHT  = 480;
    static constexpr bool    HAS_AUDIO       = true;

    // I2C bus (GT911 capacitive touch + STC8H1K28 backlight/audio co-MCU)
    static constexpr uint8_t I2C_SDA_PIN     = 15;
    static constexpr uint8_t I2C_SCL_PIN     = 16;
    static constexpr uint8_t GT911_INT_PIN   = 1;
    static constexpr uint8_t COMCU_ADDR      = 0x30;
    static constexpr uint8_t GT911_ADDR_PRI  = 0x5D;
    static constexpr uint8_t GT911_ADDR_ALT  = 0x14;
    static constexpr uint8_t COMCU_SPK_UNMUTE = 248;
    static constexpr uint8_t COMCU_SPK_MUTE   = 249;

    // CrowPanel Advance 7.0" V1.3-V1.5 Audio pins (requires rear switch S1=0, S0=0 = MIC & SPK)
    static constexpr int8_t  MIC_PDM_CLK_PIN  = 19;
    static constexpr int8_t  MIC_PDM_DATA_PIN = 20;
    static constexpr int8_t  SPK_I2S_BCLK_PIN = 5;
    static constexpr int8_t  SPK_I2S_LRCK_PIN = 6;
    static constexpr int8_t  SPK_I2S_DOUT_PIN = 4;

    LGFX_Display gfx;

    bool begin();
    void setBrightness(uint8_t percent); // 0 = off, 100 = max
    uint8_t getBrightness() const { return _brightnessPct; }
    bool isCoMcuDetected() const { return _coMcuOk; }
    uint8_t getTouchAddress() const { return _gt911Addr; }
    void markDirty() {}
    void fillOuterFrame(uint16_t color565) { (void)color565; }
    void present(bool force = false) { (void)force; }

    TouchPoint readTouch();

    // Thread-safe Audio API (PDM Microphone RX + Stereo Right-Channel Speaker TX)
    bool startMic(uint32_t sampleRate = 16000);
    void stopMic();
    bool isMicRunning() const { return _micRunning; }
    size_t readMicSamples(int16_t *dst, size_t maxSamples, uint32_t timeoutMs = 40);

    bool playMonoPcm16(const int16_t *samples, size_t sampleCount, uint32_t sampleRate, float gain = 1.0f);
    void playChime(ChimeType type);
    void setSpeakerAmp(bool enabled);

private:
    SemaphoreHandle_t _i2cMutex = nullptr;
    SemaphoreHandle_t _audioMutex = nullptr;
    volatile bool _micRunning = false;
    uint32_t _micSampleRate = 16000;

    bool _coMcuOk = false;
    uint8_t _gt911Addr = 0;
    uint8_t _brightnessPct = 85;
    bool _lastTouched = false;
    int16_t _lastX = 0;
    int16_t _lastY = 0;
    unsigned long _lastTouchReadMs = 0;

    bool probeI2C(uint8_t addr);
    bool sendCoMcuCmd(uint8_t cmd);
    bool gt911ReadReg(uint16_t reg, uint8_t *buf, size_t len);
    bool gt911WriteReg(uint16_t reg, uint8_t val);
    bool startMicLocked(uint32_t sampleRate);
    void stopMicLocked();
};
