#include "Touch_UnoQ.h"

Touch_UnoQ::Touch_UnoQ(
    ST7793_UnoQ &tft,
    uint8_t pinA_analog,
    uint8_t pinA_digital,
    uint8_t pinB_analog,
    uint8_t pinB_digital,
    int pressureThreshold
)
    : _tft(tft),
      _a0(pinA_analog),
      _d0(pinA_digital),
      _a1(pinB_analog),
      _d1(pinB_digital),
      _threshold(pressureThreshold) {}

void Touch_UnoQ::setCalibration(const Calibration &cal) {
    _cal = cal;
}

int Touch_UnoQ::readMedianADC(uint8_t pin) {
    int s[5];
    for (int i = 0; i < 5; i++) {
        s[i] = analogRead(pin);
    }
    for (int i = 1; i < 5; i++) {
        int key = s[i];
        int j = i - 1;
        while (j >= 0 && s[j] > key) {
            s[j + 1] = s[j];
            j--;
        }
        s[j + 1] = key;
    }
    return s[2];
}

Touch_UnoQ::RawPoint Touch_UnoQ::readRaw() {
    RawPoint out{0, 0, 0, 0, 0, false};

    // 1. Pressure (Z)
    pinMode(_a0, INPUT);
    pinMode(_a1, INPUT);
    pinMode(_d0, OUTPUT);
    pinMode(_d1, OUTPUT);
    digitalWrite(_d0, LOW);
    digitalWrite(_d1, HIGH);
    delayMicroseconds(150);

    out.z1 = readMedianADC(_a0);
    out.z2 = readMedianADC(_a1);
    out.pressure = 1023 - (out.z2 - out.z1);
    out.touched = (out.pressure >= _threshold);

    if (out.touched) {
        // 2. Axis A gradient: drive _a0=HIGH, _d0=LOW, read _a1
        pinMode(_d1, INPUT);
        pinMode(_a1, INPUT);
        pinMode(_a0, OUTPUT);
        pinMode(_d0, OUTPUT);
        digitalWrite(_a0, HIGH);
        digitalWrite(_d0, LOW);
        delayMicroseconds(150);
        out.rawA = readMedianADC(_a1);

        // 3. Axis B gradient: drive _a1=HIGH, _d1=LOW, read _a0
        pinMode(_d0, INPUT);
        pinMode(_a0, INPUT);
        pinMode(_a1, OUTPUT);
        pinMode(_d1, OUTPUT);
        digitalWrite(_a1, HIGH);
        digitalWrite(_d1, LOW);
        delayMicroseconds(150);
        out.rawB = readMedianADC(_a0);

        // Re-verify pressure so we don't accept lift-off glitches
        pinMode(_a0, INPUT);
        pinMode(_a1, INPUT);
        pinMode(_d0, OUTPUT);
        pinMode(_d1, OUTPUT);
        digitalWrite(_d0, LOW);
        digitalWrite(_d1, HIGH);
        delayMicroseconds(100);
        int z1b = analogRead(_a0);
        int z2b = analogRead(_a1);
        int p2 = 1023 - (z2b - z1b);
        if (p2 < _threshold) {
            out.touched = false;
        }
    }

    _tft.restorePins();
    return out;
}

Touch_UnoQ::Point Touch_UnoQ::readPoint() {
    RawPoint r = readRaw();
    Point pt{0, 0, r.pressure, r.touched};
    if (!r.touched) {
        return pt;
    }

    int rx = _cal.swapXY ? r.rawB : r.rawA;
    int ry = _cal.swapXY ? r.rawA : r.rawB;

    int16_t w = _tft.width();
    int16_t h = _tft.height();

    long x = 0;
    if (_cal.rawXMax != _cal.rawX0) {
        x = (long)(rx - _cal.rawX0) * (w - 1) / (_cal.rawXMax - _cal.rawX0);
    }
    long y = 0;
    if (_cal.rawYMax != _cal.rawY0) {
        y = (long)(ry - _cal.rawY0) * (h - 1) / (_cal.rawYMax - _cal.rawY0);
    }

    pt.x = (int16_t)constrain(x, 0, w - 1);
    pt.y = (int16_t)constrain(y, 0, h - 1);
    return pt;
}
