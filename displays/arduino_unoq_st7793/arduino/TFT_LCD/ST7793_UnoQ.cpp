#include "ST7793_UnoQ.h"

namespace {
constexpr uint16_t TFTLCD_DELAY = 0xFFFF;

const uint16_t ST7793_INIT_TABLE[] = {
    0x0000, 0x0000,
    0x0000, 0x0000,
    0x0000, 0x0000,
    0x0000, 0x0000,
    TFTLCD_DELAY, 15,

    0x0400, 0x6200, // Base Image Number of Lines: 400 rows
    0x0008, 0x0808, // Display Control 2: back/front porch

    // Gamma control
    0x0300, 0x0C00,
    0x0301, 0x5A0B,
    0x0302, 0x0906,
    0x0303, 0x1017,
    0x0304, 0x2300,
    0x0305, 0x1700,
    0x0306, 0x6309,
    0x0307, 0x0C09,
    0x0308, 0x100C,
    0x0309, 0x2232,

    // Panel timing
    0x0010, 0x0016,
    0x0011, 0x0101,
    0x0012, 0x0000,
    0x0013, 0x0001,

    // Power control
    0x0100, 0x0330,
    0x0101, 0x0237,
    0x0103, 0x0D00,
    0x0280, 0x6100,
    0x0102, 0xC1B0,
    TFTLCD_DELAY, 50,

    // Driver & interface settings
    0x0001, 0x0100,
    0x0002, 0x0100,
    0x0003, 0x1030,
    0x0009, 0x0001,
    0x000C, 0x0000,
    0x0090, 0x8000,
    0x000F, 0x0000,

    // Window & partial display
    0x0210, 0x0000,
    0x0211, 0x00EF,
    0x0212, 0x0000,
    0x0213, 0x018F,
    0x0500, 0x0000,
    0x0501, 0x0000,
    0x0502, 0x005F,
    0x0401, 0x0001, // REV=1
    0x0404, 0x0000,
    TFTLCD_DELAY, 50,

    0x0007, 0x0100, // BASEE = 1 (Display ON)
    TFTLCD_DELAY, 50,

    0x0200, 0x0000,
    0x0201, 0x0000,
};
} // namespace

ST7793_UnoQ::ST7793_UnoQ(uint8_t cs, uint8_t rs, uint8_t wr, uint8_t rd, uint8_t rst)
    : Adafruit_GFX(NATIVE_WIDTH, NATIVE_HEIGHT),
      _csPin(cs),
      _rsPin(rs),
      _wrPin(wr),
      _rdPin(rd),
      _rstPin(rst),
      _dataPins{8, 9, 2, 3, 4, 5, 6, 7} {}

void ST7793_UnoQ::initBus() {
    pinMode(_csPin, OUTPUT);
    pinMode(_rsPin, OUTPUT);
    pinMode(_wrPin, OUTPUT);
    pinMode(_rdPin, OUTPUT);
    pinMode(_rstPin, OUTPUT);

    _csPort = digitalPinToPort(_csPin);
    _rsPort = digitalPinToPort(_rsPin);
    _wrPort = digitalPinToPort(_wrPin);
    _rdPort = digitalPinToPort(_rdPin);

    _csMask = 1U << digitalPinToPinIndex(_csPin);
    _rsMask = 1U << digitalPinToPinIndex(_rsPin);
    _wrMask = 1U << digitalPinToPinIndex(_wrPin);
    _rdMask = 1U << digitalPinToPinIndex(_rdPin);

    // Boost slew rate on control pins for crisp parallel edges
    LL_GPIO_SetPinSpeed(_csPort, _csMask, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinSpeed(_rsPort, _rsMask, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinSpeed(_wrPort, _wrMask, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinSpeed(_rdPort, _rdMask, LL_GPIO_SPEED_FREQ_HIGH);

    csIdle();
    rdIdle();
    _wrPort->BSRR = _wrMask;
    rsData();
    digitalWrite(_rstPin, HIGH);

    for (uint8_t i = 0; i < 8; i++) {
        pinMode(_dataPins[i], OUTPUT);
        _dataPorts[i] = digitalPinToPort(_dataPins[i]);
        _dataBitIdx[i] = (uint8_t)digitalPinToPinIndex(_dataPins[i]);
        LL_GPIO_SetPinSpeed(_dataPorts[i], 1U << _dataBitIdx[i], LL_GPIO_SPEED_FREQ_HIGH);
    }
    _busOutput = true;

    // Precompute BSRR lookup tables for GPIOA and GPIOB
    for (uint16_t val = 0; val < 256; val++) {
        uint32_t a = 0;
        uint32_t b = 0;
        for (uint8_t bit = 0; bit < 8; bit++) {
            uint32_t bsrrBit = ((val >> bit) & 1U) ? (1U << _dataBitIdx[bit]) : (1U << (_dataBitIdx[bit] + 16U));
            if (_dataPorts[bit] == GPIOA) {
                a |= bsrrBit;
            } else if (_dataPorts[bit] == GPIOB) {
                b |= bsrrBit;
            }
        }
        _bsrrA[val] = a;
        _bsrrB[val] = b;
    }
}

void ST7793_UnoQ::setBusDir(bool output) {
    if (_busOutput == output) {
        return;
    }
    uint32_t mode = output ? LL_GPIO_MODE_OUTPUT : LL_GPIO_MODE_INPUT;
    for (uint8_t i = 0; i < 8; i++) {
        LL_GPIO_SetPinMode(_dataPorts[i], 1U << _dataBitIdx[i], mode);
    }
    _busOutput = output;
}

uint8_t ST7793_UnoQ::read8() {
    rdActive();
    // Wait tDDR (~150-250ns) for ST7793 output data to settle
    delayMicroseconds(1);
    uint32_t idrA = GPIOA->IDR;
    uint32_t idrB = GPIOB->IDR;
    uint8_t val = 0;
    for (uint8_t i = 0; i < 8; i++) {
        uint32_t idr = (_dataPorts[i] == GPIOA) ? idrA : idrB;
        if (idr & (1U << _dataBitIdx[i])) {
            val |= (1U << i);
        }
    }
    rdIdle();
    __NOP(); __NOP(); __NOP(); __NOP();
    return val;
}

uint16_t ST7793_UnoQ::readReg(uint16_t reg) {
    csActive();
    setBusDir(true);
    writeCmd16(reg);
    setBusDir(false);
    uint8_t hi = read8();
    uint8_t lo = read8();
    csIdle();
    setBusDir(true);
    return ((uint16_t)hi << 8) | lo;
}

uint16_t ST7793_UnoQ::readID() {
    return readReg(0x0000);
}

void ST7793_UnoQ::reset() {
    csIdle();
    rdIdle();
    _wrPort->BSRR = _wrMask;
    rsData();
    digitalWrite(_rstPin, HIGH);
    delay(10);
    digitalWrite(_rstPin, LOW);
    delay(20);
    digitalWrite(_rstPin, HIGH);
    delay(100);
}

bool ST7793_UnoQ::begin() {
    initBus();
    reset();

    uint16_t id = readID();

    const size_t count = sizeof(ST7793_INIT_TABLE) / sizeof(ST7793_INIT_TABLE[0]);
    for (size_t i = 0; i < count; i += 2) {
        uint16_t cmd = ST7793_INIT_TABLE[i];
        uint16_t val = ST7793_INIT_TABLE[i + 1];
        if (cmd == TFTLCD_DELAY) {
            delay(val);
        } else {
            writeCmdData(cmd, val);
        }
    }

    setRotation(0);
    return (id == 0x7793 || id == 0xB509);
}

void ST7793_UnoQ::restorePins() {
    pinMode(_csPin, OUTPUT);
    pinMode(_rsPin, OUTPUT);
    pinMode(_wrPin, OUTPUT);
    pinMode(_rdPin, OUTPUT);
    LL_GPIO_SetPinSpeed(_csPort, _csMask, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinSpeed(_rsPort, _rsMask, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinSpeed(_wrPort, _wrMask, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinSpeed(_rdPort, _rdMask, LL_GPIO_SPEED_FREQ_HIGH);

    csIdle();
    rdIdle();
    _wrPort->BSRR = _wrMask;
    rsData();

    for (uint8_t i = 0; i < 8; i++) {
        pinMode(_dataPins[i], OUTPUT);
        LL_GPIO_SetPinSpeed(_dataPorts[i], 1U << _dataBitIdx[i], LL_GPIO_SPEED_FREQ_HIGH);
    }
    _busOutput = true;
}

void ST7793_UnoQ::setRotation(uint8_t r) {
    rotation = r & 3;
    _width  = (rotation & 1) ? NATIVE_HEIGHT : NATIVE_WIDTH;
    _height = (rotation & 1) ? NATIVE_WIDTH  : NATIVE_HEIGHT;

    uint8_t val = 0;
    switch (rotation) {
        case 0: val = 0x48; break; // Portrait:        MY=0, MX=1, MV=0, ML=0, BGR=1
        case 1: val = 0x28; break; // Landscape:       MY=0, MX=0, MV=1, ML=0, BGR=1
        case 2: val = 0x98; break; // Portrait 180:    MY=1, MX=0, MV=0, ML=1, BGR=1
        case 3: val = 0xF8; break; // Landscape 270:   MY=1, MX=1, MV=1, ML=1, BGR=1
    }

    _mc = 0x200;
    _mp = 0x201;
    _mw = 0x202;
    _sc = 0x210;
    _ec = 0x211;
    _sp = 0x212;
    _ep = 0x213;

    uint16_t gs = (val & 0x80) ? (1U << 15) : 0;
    uint16_t nl = ((NATIVE_HEIGHT / 8) - 1) << 9; // 400 lines
    writeCmdData(0x0400, gs | nl);

    uint16_t ss = (val & 0x40) ? (1U << 8) : 0;
    writeCmdData(0x0001, ss);

    uint16_t org = (val & 0x20) ? (1U << 3) : 0;
    if (val & 0x08) {
        org |= 0x1000; // BGR=1
    }
    writeCmdData(0x0003, org | 0x0030);

    if (rotation & 1) {
        uint16_t tmp;
        tmp = _mc; _mc = _mp; _mp = tmp;
        tmp = _sc; _sc = _sp; _sp = tmp;
        tmp = _ec; _ec = _ep; _ep = tmp;
    }

    setAddrWindow(0, 0, _width - 1, _height - 1);
    vertScroll(0, NATIVE_HEIGHT, 0);
}

void ST7793_UnoQ::invertDisplay(bool i) {
    _rev = i ? 0 : 1; // ST7793 panel uses REV=1 for normal display
    writeCmdData(0x0401, (1U << 1) | _rev);
}

void ST7793_UnoQ::vertScroll(int16_t top, int16_t scrollines, int16_t offset) {
    (void)top;
    int16_t vsp = offset % scrollines;
    if (vsp < 0) {
        vsp += scrollines;
    }
    writeCmdData(0x0401, (1U << 1) | _rev);
    writeCmdData(0x0404, (uint16_t)vsp);
}

void ST7793_UnoQ::setAddrWindow(int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
    writeCmdData(_mc, (uint16_t)x0);
    writeCmdData(_mp, (uint16_t)y0);
    if (!(x0 == x1 && y0 == y1)) {
        writeCmdData(_sc, (uint16_t)x0);
        writeCmdData(_sp, (uint16_t)y0);
        writeCmdData(_ec, (uint16_t)x1);
        writeCmdData(_ep, (uint16_t)y1);
    }
}

void ST7793_UnoQ::writeColorRun(uint16_t color, uint32_t count) {
    if (count == 0) {
        return;
    }
    uint8_t hi = (uint8_t)(color >> 8);
    uint8_t lo = (uint8_t)(color & 0xFF);
    uint32_t hiA = _bsrrA[hi];
    uint32_t hiB = _bsrrB[hi];
    uint32_t loA = _bsrrA[lo];
    uint32_t loB = _bsrrB[lo];

    csActive();
    writeCmd16(_mw);
    if (hi == lo) {
        GPIOA->BSRR = hiA;
        GPIOB->BSRR = hiB;
        while (count--) {
            wrStrobe();
            wrStrobe();
        }
    } else {
        while (count--) {
            GPIOA->BSRR = hiA;
            GPIOB->BSRR = hiB;
            wrStrobe();
            GPIOA->BSRR = loA;
            GPIOB->BSRR = loB;
            wrStrobe();
        }
    }
    csIdle();
}

void ST7793_UnoQ::pushColors(const uint16_t *colors, uint32_t count) {
    if (!colors || count == 0) {
        return;
    }
    csActive();
    writeCmd16(_mw);
    while (count--) {
        uint16_t c = *colors++;
        uint8_t hi = (uint8_t)(c >> 8);
        uint8_t lo = (uint8_t)(c & 0xFF);
        GPIOA->BSRR = _bsrrA[hi];
        GPIOB->BSRR = _bsrrB[hi];
        wrStrobe();
        GPIOA->BSRR = _bsrrA[lo];
        GPIOB->BSRR = _bsrrB[lo];
        wrStrobe();
    }
    csIdle();
}

void ST7793_UnoQ::startWrite(void) {
    csActive();
}

void ST7793_UnoQ::endWrite(void) {
    csIdle();
}

void ST7793_UnoQ::writePixel(int16_t x, int16_t y, uint16_t color) {
    drawPixel(x, y, color);
}

void ST7793_UnoQ::writeFillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    fillRect(x, y, w, h, color);
}

void ST7793_UnoQ::writeFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
    drawFastVLine(x, y, h, color);
}

void ST7793_UnoQ::writeFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    drawFastHLine(x, y, w, color);
}

void ST7793_UnoQ::drawPixel(int16_t x, int16_t y, uint16_t color) {
    if (x < 0 || y < 0 || x >= _width || y >= _height) {
        return;
    }
    csActive();
    writeCmd16(_mc);
    write16((uint16_t)x);
    writeCmd16(_mp);
    write16((uint16_t)y);
    writeCmd16(_mw);
    write16(color);
    csIdle();
}

void ST7793_UnoQ::drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t color) {
    fillRect(x, y, 1, h, color);
}

void ST7793_UnoQ::drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t color) {
    fillRect(x, y, w, 1, color);
}

void ST7793_UnoQ::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) {
    if (w <= 0 || h <= 0) {
        return;
    }
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x >= _width || y >= _height) {
        return;
    }
    if (x + w > _width) {
        w = _width - x;
    }
    if (y + h > _height) {
        h = _height - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }

    setAddrWindow(x, y, x + w - 1, y + h - 1);
    writeColorRun(color, (uint32_t)w * (uint32_t)h);
}

void ST7793_UnoQ::fillScreen(uint16_t color) {
    fillRect(0, 0, _width, _height, color);
}

uint16_t ST7793_UnoQ::readPixel(int16_t x, int16_t y) {
    if (x < 0 || y < 0 || x >= _width || y >= _height) {
        return 0;
    }
    csActive();
    writeCmd16(_mc);
    write16((uint16_t)x);
    writeCmd16(_mp);
    write16((uint16_t)y);
    writeCmd16(_mw);
    setBusDir(false);
    (void)read8();
    (void)read8();
    uint8_t hi = read8();
    uint8_t lo = read8();
    csIdle();
    setBusDir(true);
    return ((uint16_t)hi << 8) | lo;
}
