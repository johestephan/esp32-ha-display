#include "DisplayHardware.h"
#include <ESP_I2S.h>
#include <cmath>

namespace {
static I2SClass _i2s;
struct ScopedMutex {
    SemaphoreHandle_t m;
    bool locked = false;
    ScopedMutex(SemaphoreHandle_t mtx, TickType_t waitTicks = pdMS_TO_TICKS(200)) : m(mtx) {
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

bool DisplayHardware::sendCoMcuCmd(uint8_t cmd) {
    ScopedMutex lk(_i2cMutex);
    Wire.beginTransmission(COMCU_ADDR);
    Wire.write(cmd);
    return Wire.endTransmission() == 0;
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
    if (!_audioMutex) _audioMutex = xSemaphoreCreateMutex();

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
        sendCoMcuCmd(COMCU_SPK_MUTE);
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

    // On CrowPanel Advance 7.0 V1.3+: 0 = max brightness, 244 = ultra-dim 1% bedroom night mode, 245 = backlight OFF
    uint8_t cmd = (uint8_t)((245U * (100U - percent) + 50U) / 100U);
    if (percent == 0) cmd = 245;
    else if (percent == 1) cmd = 244;
    else if (percent == 2) cmd = 242;
    else if (percent == 100) cmd = 0;
    sendCoMcuCmd(cmd);
}

void DisplayHardware::setSpeakerAmp(bool enabled) {
    if (!_coMcuOk) return;
    sendCoMcuCmd(enabled ? COMCU_SPK_UNMUTE : COMCU_SPK_MUTE);
}

bool DisplayHardware::startMicLocked(uint32_t sampleRate) {
    if (_micRunning) return true;
    setSpeakerAmp(false);
    _i2s.setPinsPdmRx(MIC_PDM_CLK_PIN, MIC_PDM_DATA_PIN);
    _i2s.setTimeout(40);
    if (!_i2s.begin(I2S_MODE_PDM_RX, sampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
        Serial.println("[audio] PDM microphone begin() failed");
        return false;
    }
    _micSampleRate = sampleRate;
    _micRunning = true;
    return true;
}

void DisplayHardware::stopMicLocked() {
    if (!_micRunning) return;
    _i2s.end();
    _micRunning = false;
}

bool DisplayHardware::startMic(uint32_t sampleRate) {
    ScopedMutex lk(_audioMutex, pdMS_TO_TICKS(1000));
    if (!lk.locked) return false;
    return startMicLocked(sampleRate);
}

void DisplayHardware::stopMic() {
    ScopedMutex lk(_audioMutex, pdMS_TO_TICKS(1000));
    if (!lk.locked) return;
    stopMicLocked();
}

size_t DisplayHardware::readMicSamples(int16_t *dst, size_t maxSamples, uint32_t timeoutMs) {
    if (!dst || maxSamples == 0) return 0;
    ScopedMutex lk(_audioMutex, pdMS_TO_TICKS(timeoutMs + 20));
    if (!lk.locked || !_micRunning) return 0;

    _i2s.setTimeout(timeoutMs);
    size_t gotBytes = _i2s.readBytes(reinterpret_cast<char *>(dst), maxSamples * sizeof(int16_t));
    return gotBytes / sizeof(int16_t);
}

bool DisplayHardware::playMonoPcm16(const int16_t *samples, size_t sampleCount, uint32_t sampleRate, float gain) {
    if (!samples || sampleCount == 0 || sampleRate < 4000) return false;

    ScopedMutex lk(_audioMutex, pdMS_TO_TICKS(3000));
    if (!lk.locked) return false;

    bool resumeMic = _micRunning;
    uint32_t savedMicRate = _micSampleRate;
    if (_micRunning) {
        stopMicLocked();
    }

    _i2s.setPins(SPK_I2S_BCLK_PIN, SPK_I2S_LRCK_PIN, SPK_I2S_DOUT_PIN);
    _i2s.setTimeout(500);
    if (!_i2s.begin(I2S_MODE_STD, sampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
        Serial.println("[audio] Speaker I2S_MODE_STD begin() failed");
        if (resumeMic) startMicLocked(savedMicRate);
        return false;
    }

    // Stream in 1024-frame stereo chunks (Left = 0, Right = speaker amplifier on CrowPanel Advance 7.0)
    static constexpr size_t CHUNK_FRAMES = 1024;
    int16_t *stereoChunk = (int16_t *)malloc(CHUNK_FRAMES * 2 * sizeof(int16_t));
    if (!stereoChunk) {
        _i2s.end();
        if (resumeMic) startMicLocked(savedMicRate);
        return false;
    }

    // Pre-fill brief silence before unmuting amplifier to eliminate click/pop
    memset(stereoChunk, 0, 256 * 2 * sizeof(int16_t));
    _i2s.write(reinterpret_cast<uint8_t *>(stereoChunk), 256 * 2 * sizeof(int16_t));
    setSpeakerAmp(true);

    size_t idx = 0;
    while (idx < sampleCount) {
        size_t n = min(CHUNK_FRAMES, sampleCount - idx);
        for (size_t i = 0; i < n; i++) {
            int32_t v = (int32_t)roundf(samples[idx + i] * gain);
            if (v > INT16_MAX) v = INT16_MAX;
            if (v < INT16_MIN) v = INT16_MIN;
            stereoChunk[i * 2]     = 0;           // Left channel unused
            stereoChunk[i * 2 + 1] = (int16_t)v;  // Right channel drives NS4168 speaker amp
        }
        _i2s.write(reinterpret_cast<uint8_t *>(stereoChunk), n * 2 * sizeof(int16_t));
        idx += n;
    }

    // Trailing silence so final DMA ring empties cleanly before mute
    memset(stereoChunk, 0, 384 * 2 * sizeof(int16_t));
    _i2s.write(reinterpret_cast<uint8_t *>(stereoChunk), 384 * 2 * sizeof(int16_t));
    delay(20);
    setSpeakerAmp(false);
    _i2s.end();
    free(stereoChunk);

    if (resumeMic) {
        startMicLocked(savedMicRate);
    }
    return true;
}

void DisplayHardware::playChime(ChimeType type) {
    static constexpr uint32_t SR = 16000;
    size_t totalSamples = SR / 4; // up to ~250ms–480ms
    if (type == ChimeType::EMERGENCY_112) totalSamples = (SR * 42) / 100;
    else if (type == ChimeType::ALARM_RING) totalSamples = (SR * 48) / 100;
    else if (type == ChimeType::WAKE)     totalSamples = (SR * 22) / 100;
    else                                  totalSamples = (SR * 20) / 100;

    int16_t *pcm = (int16_t *)ps_malloc(totalSamples * sizeof(int16_t));
    if (!pcm) pcm = (int16_t *)malloc(totalSamples * sizeof(int16_t));
    if (!pcm) return;

    size_t half = totalSamples / 2;
    for (size_t i = 0; i < totalSamples; i++) {
        float freq = 660.0f;
        float amp = 11000.0f;
        if (type == ChimeType::WAKE) {
            freq = (i < half) ? 587.33f : 880.0f; // D5 -> A5 rising wake chime
        } else if (type == ChimeType::DONE) {
            freq = (i < half) ? 783.99f : 1046.50f; // G5 -> C6 confirmation
            amp = 9000.0f;
        } else if (type == ChimeType::ERROR_TONE) {
            freq = (i < half) ? 440.0f : 329.63f; // A4 -> E4 descending
            amp = 10000.0f;
        } else if (type == ChimeType::EMERGENCY_112) {
            size_t third = totalSamples / 3;
            freq = (i < third) ? 987.77f : ((i < 2 * third) ? 783.99f : 987.77f);
            amp = 16000.0f;
        } else if (type == ChimeType::ALARM_RING) {
            size_t third = totalSamples / 3;
            freq = (i < third) ? 523.25f : ((i < 2 * third) ? 659.25f : 783.99f); // Pleasant C5->E5->G5 wake chord
            amp = 14500.0f;
        }

        // Smooth attack/decay envelope per note segment
        size_t segLen = (type == ChimeType::EMERGENCY_112 || type == ChimeType::ALARM_RING) ? (totalSamples / 3) : half;
        size_t segPos = i % max((size_t)1, segLen);
        float env = 1.0f;
        if (segPos < 180) env = (float)segPos / 180.0f;
        else if (segPos + 450 > segLen) env = (float)(segLen - segPos) / 450.0f;
        if (env < 0.0f) env = 0.0f;

        float s = sinf(2.0f * (float)M_PI * freq * ((float)i / (float)SR));
        pcm[i] = (int16_t)(s * amp * env);
    }

    playMonoPcm16(pcm, totalSamples, SR, 1.0f);
    free(pcm);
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
