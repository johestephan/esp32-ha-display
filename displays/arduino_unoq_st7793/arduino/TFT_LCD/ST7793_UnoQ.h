#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>

/**
 * Native 8-bit parallel 8080 driver for Sitronix ST7793 (240x400) TFT LCD shields
 * on the Arduino UNO Q (STM32U585 / ArduinoCore-zephyr).
 *
 * Standard UNO shield pinout:
 *   Data bus D0..D7 : D8, D9, D2, D3, D4, D5, D6, D7
 *   Control pins    : RD=A0, WR=A1, RS/DC=A2, CS=A3, RST=A4
 */
class ST7793_UnoQ : public Adafruit_GFX {
public:
    static constexpr int16_t NATIVE_WIDTH  = 240;
    static constexpr int16_t NATIVE_HEIGHT = 400;

    // Common RGB565 colors
    static constexpr uint16_t BLACK   = 0x0000;
    static constexpr uint16_t NAVY    = 0x000F;
    static constexpr uint16_t DARKGREEN = 0x03E0;
    static constexpr uint16_t DARKCYAN  = 0x03EF;
    static constexpr uint16_t MAROON  = 0x7800;
    static constexpr uint16_t PURPLE  = 0x780F;
    static constexpr uint16_t OLIVE   = 0x7BE0;
    static constexpr uint16_t LIGHTGREY = 0xC618;
    static constexpr uint16_t DARKGREY  = 0x7BEF;
    static constexpr uint16_t BLUE    = 0x001F;
    static constexpr uint16_t GREEN   = 0x07E0;
    static constexpr uint16_t CYAN    = 0x07FF;
    static constexpr uint16_t RED     = 0xF800;
    static constexpr uint16_t MAGENTA = 0xF81F;
    static constexpr uint16_t YELLOW  = 0xFFE0;
    static constexpr uint16_t WHITE   = 0xFFFF;
    static constexpr uint16_t ORANGE  = 0xFD20;

    ST7793_UnoQ(
        uint8_t cs  = A3,
        uint8_t rs  = A2,
        uint8_t wr  = A1,
        uint8_t rd  = A0,
        uint8_t rst = A4
    );

    bool begin();
    void reset();
    void restorePins();
    uint16_t readID();
    uint16_t readReg(uint16_t reg);

    // Adafruit_GFX overrides
    void drawPixel(int16_t x, int16_t y, uint16_t color) override;
    void startWrite(void) override;
    void writePixel(int16_t x, int16_t y, uint16_t color) override;
    void writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override;
    void writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override;
    void writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override;
    void endWrite(void) override;

    void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) override;
    void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) override;
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override;
    void fillScreen(uint16_t color) override;
    void setRotation(uint8_t r) override;
    void invertDisplay(bool i) override;

    // Low-level / streaming helpers
    void setAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1);
    void pushColors(const uint16_t *colors, uint32_t count);
    void vertScroll(int16_t top, int16_t scrollines, int16_t offset);
    uint16_t readPixel(int16_t x, int16_t y);

    static constexpr uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
        return ((uint16_t)(r & 0xF8) << 8) | ((uint16_t)(g & 0xFC) << 3) | (b >> 3);
    }

private:
    uint8_t _csPin, _rsPin, _wrPin, _rdPin, _rstPin;
    uint8_t _dataPins[8];

    // Fast STM32 GPIO handles
    GPIO_TypeDef *_csPort = nullptr;
    GPIO_TypeDef *_rsPort = nullptr;
    GPIO_TypeDef *_wrPort = nullptr;
    GPIO_TypeDef *_rdPort = nullptr;
    uint32_t _csMask = 0;
    uint32_t _rsMask = 0;
    uint32_t _wrMask = 0;
    uint32_t _rdMask = 0;

    // Data bus fast BSRR lookup tables for GPIOA and GPIOB
    GPIO_TypeDef *_dataPorts[8]{};
    uint8_t _dataBitIdx[8]{};
    uint32_t _bsrrA[256]{};
    uint32_t _bsrrB[256]{};
    bool _busOutput = true;

    // ST7793 active register mapping (changes on 90/270 deg rotation)
    uint16_t _mc = 0x200;
    uint16_t _mp = 0x201;
    uint16_t _mw = 0x202;
    uint16_t _sc = 0x210;
    uint16_t _ec = 0x211;
    uint16_t _sp = 0x212;
    uint16_t _ep = 0x213;
    uint16_t _rev = 1; // ST7793 panel uses REV=1 by default

    void initBus();
    void setBusDir(bool output);

    inline void csActive()  { _csPort->BSRR = (_csMask << 16); }
    inline void csIdle()    { _csPort->BSRR = _csMask; }
    inline void rsCmd()     { _rsPort->BSRR = (_rsMask << 16); }
    inline void rsData()    { _rsPort->BSRR = _rsMask; }
    inline void rdActive()  { _rdPort->BSRR = (_rdMask << 16); }
    inline void rdIdle()    { _rdPort->BSRR = _rdMask; }

    inline void wrStrobe() {
        _wrPort->BSRR = (_wrMask << 16);
        __NOP(); __NOP(); __NOP(); __NOP();
        __NOP(); __NOP(); __NOP(); __NOP();
        _wrPort->BSRR = _wrMask;
        __NOP(); __NOP(); __NOP(); __NOP();
    }

    inline void write8(uint8_t val) {
        GPIOA->BSRR = _bsrrA[val];
        GPIOB->BSRR = _bsrrB[val];
        wrStrobe();
    }

    inline void write16(uint16_t val) {
        write8((uint8_t)(val >> 8));
        write8((uint8_t)(val & 0xFF));
    }

    inline void writeCmd16(uint16_t cmd) {
        rsCmd();
        write16(cmd);
        rsData();
    }

    inline void writeCmdData(uint16_t cmd, uint16_t data) {
        csActive();
        writeCmd16(cmd);
        write16(data);
        csIdle();
    }

    uint8_t read8();
    void writeColorRun(uint16_t color, uint32_t count);
};
