#pragma once

#include <Arduino.h>
#include "ST7793_UnoQ.h"

/**
 * 4-wire resistive touchscreen driver for Arduino UNO 3.6" ST7793 TFT shields
 * on the Arduino UNO Q (STM32U585 / Zephyr).
 *
 * Detected default shield wiring:
 *   Axis A: A2 (XM) <-> D8 (XP)
 *   Axis B: A3 (YP) <-> D9 (YM)
 */
class Touch_UnoQ {
public:
    struct RawPoint {
        int rawA;
        int rawB;
        int z1;
        int z2;
        int pressure;
        bool touched;
    };

    struct Point {
        int16_t x;
        int16_t y;
        int pressure;
        bool touched;
    };

    struct Calibration {
        bool swapXY;
        int rawX0;
        int rawXMax;
        int rawY0;
        int rawYMax;
    };

    Touch_UnoQ(
        ST7793_UnoQ &tft,
        uint8_t pinA_analog  = A2,
        uint8_t pinA_digital = 8,
        uint8_t pinB_analog  = A3,
        uint8_t pinB_digital = 9,
        int pressureThreshold = 120
    );

    RawPoint readRaw();
    Point readPoint();

    void setCalibration(const Calibration &cal);
    const Calibration &getCalibration() const { return _cal; }

private:
    ST7793_UnoQ &_tft;
    uint8_t _a0, _d0, _a1, _d1;
    int _threshold;
    Calibration _cal{true, 948, 69, 117, 924};

    static int readMedianADC(uint8_t pin);
};
