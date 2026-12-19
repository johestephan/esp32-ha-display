#include "DisplayHardware.h"

bool DisplayHardware::probeI2C(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission() == 0;
}

bool DisplayHardware::sendCoMcuCmd(uint8_t cmd) {
    Wire.beginTransmission(COMCU_ADDR);
    Wire.write(cmd);
    return Wire.endTransmission() == 0;
}

bool DisplayHardware::gt911ReadReg(uint16_t reg, uint8_t *buf, size_t len) {
    if (_gt911Addr == 0) return false;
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
    Wire.beginTransmission(_gt911Addr);
    Wire.write((uint8_t)(reg >> 8));
    Wire.write((uint8_t)(reg & 0xFF));
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

bool DisplayHardware::begin() {
    // Match Elecrow V1.3+ GT911 strapping sequence (selects address 0x5D)
    pinMode(GT911_INT_PIN, OUTPUT);
    digitalWrite(GT911_INT_PIN, LOW);
    delay(120);
    pinMode(GT911_INT_PIN, INPUT);

    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN, 400000);
    delay(50);

    // Probe STC8H1K28 co-MCU (0x30) and GT911 (0x5D / 0x14)
    for (int attempt = 0; attempt < 5; attempt++) {
        _coMcuOk = probeI2C(COMCU_ADDR);
        if (probeI2C(GT911_ADDR_PRI)) {
            _gt911Addr = GT911_ADDR_PRI;
        } else if (probeI2C(GT911_ADDR_ALT)) {
            _gt911Addr = GT911_ADDR_ALT;
        }
        if (_coMcuOk && _gt911Addr != 0) break;

        // Wake co-MCU & re-pulse GT911 INT as in Elecrow factory init
        sendCoMcuCmd(250);
        pinMode(GT911_INT_PIN, OUTPUT);
        digitalWrite(GT911_INT_PIN, LOW);
        delay(80);
        pinMode(GT911_INT_PIN, INPUT);
        delay(80);
    }

    Serial.printf("[hw] I2C co-MCU 0x30: %s, GT911 touch: 0x%02X\n",
                  _coMcuOk ? "OK" : "MISSING", _gt911Addr);

    // Mute speaker amplifier on boot (249 = 0xF9 on V1.3+ STC8H1K28)
    if (_coMcuOk) {
        sendCoMcuCmd(249);
    }

    // Clear any stale GT911 status flag
    if (_gt911Addr != 0) {
        gt911WriteReg(0x814E, 0x00);
    }

    // Initialize 800x480 RGB565 panel
    bool ok = gfx.init();
    gfx.fillScreen(TFT_BLACK);
    delay(50);

    // Enable backlight via STC8H1K28
    setBrightness(_brightnessPct);
    return ok;
}

void DisplayHardware::setBrightness(uint8_t percent) {
    if (percent > 100) percent = 100;
    _brightnessPct = percent;
    if (!_coMcuOk) return;

    // On CrowPanel Advance 7.0 V1.3+: 0 = max brightness, 245 = backlight off
    uint8_t cmd = (uint8_t)((245U * (100U - percent) + 50U) / 100U);
    if (percent == 0) cmd = 245;
    if (percent == 100) cmd = 0;
    sendCoMcuCmd(cmd);
}

TouchPoint DisplayHardware::readTouch() {
    TouchPoint pt;
    if (_gt911Addr == 0) return pt;

    unsigned long now = millis();
    if (now - _lastTouchReadMs < 20) {
        pt.touched = _lastTouched;
        pt.x = _lastX;
        pt.y = _lastY;
        return pt;
    }
    _lastTouchReadMs = now;

    uint8_t status = 0;
    if (!gt911ReadReg(0x814E, &status, 1)) {
        _lastTouched = false;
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
            if (rx >= 0 && rx < 800 && ry >= 0 && ry < 480) {
                _lastX = rx;
                _lastY = ry;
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
