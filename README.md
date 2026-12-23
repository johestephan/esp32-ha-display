![Imagined by a human, created by AI — Gemini & Antigravity](https://img.shields.io/badge/Imagined_by_a_human-Created_by_AI_(Gemini_%26_Antigravity)-4285F4?style=for-the-badge&logo=google-gemini&logoColor=white)

> *Imagined by a human, created by AI — built with **Gemini** & **Antigravity**.*

# esp32-ha-display

Multi-display **Home Assistant touchscreen dashboard** firmware suite—with built-in **[UniversalMesh v2](https://github.com/johestephan/UniversalMesh) sensor node** support, **True-Dark Bedroom Alarm Clock**, **"Okay Nabu" voice assistant**, and **wireless OTA updates**.

Licensed under the **Apache License 2.0** (see [LICENSE](LICENSE)).

> **One-Click Web Flasher (Chrome / Edge USB):** **https://johestephan.github.io/esp32-ha-display/**  
> Flash prebuilt **v1.3.2** firmware straight from your browser — no PlatformIO or IDE required!

---

## Supported Displays

| Target | Hardware | Resolution | Audio | Install / Prebuilt Firmware |
|---|---|---|---|---|
| **CrowPanel Advance 7.0"** | Elecrow ESP32-S3-N16R8 (V1.2–V1.5, GT911 touch, STC8H1K28 `0x30` backlight) | 800×480 IPS | PDM Mic + Speaker (`Okay Nabu` + TTS) | [Web Flasher](https://johestephan.github.io/esp32-ha-display/#crowpanel) · [`factory.bin`](docs/firmware/crowpanel_advance_7.factory.bin) · [`OTA .bin`](docs/firmware/crowpanel_advance_7.bin) |
| **Waveshare ESP32-S3-Touch-LCD-7B** | ESP32-S3-N16R8 (GT911 touch `0x5D`, CH32V003 `0x24` PWM backlight, CAN/RS485/SD) | 1024×600 IPS (1:1 native) | No (HA alarm events) | [Web Flasher](https://johestephan.github.io/esp32-ha-display/#waveshare) · [`factory.bin`](docs/firmware/waveshare_s3_1024x600.factory.bin) · [`OTA .bin`](docs/firmware/waveshare_s3_1024x600.bin) |
| **Arduino UNO Q + ST7793** | Arduino UNO Q (STM32U585 MCU + Linux host) + 3.6" ST7793 parallel shield | 400×240 TFT | No | Arduino IDE + Python Bridge (`displays/arduino_unoq_st7793/`) |

---

## Repository Structure

```text
├── LICENSE                                  # Apache License 2.0
├── platformio.ini                           # Multi-display PlatformIO environments
├── partitions/
│   └── esp32s3_16mb_ota.csv                 # Dual-OTA 16 MB flash layout
├── docs/                                    # GitHub Pages Web Flasher & prebuilt v1.3.2 binaries
│   ├── index.html                           #   ESP Web Tools installer (Verdant-Nocturne UI)
│   ├── manifest-crowpanel-advance-7.json
│   ├── manifest-waveshare-s3-1024x600.json
│   └── firmware/                            #   Prebuilt .factory.bin & OTA .bin images
├── firmware/
│   └── esp32/
│       ├── common/                          # Shared ESP32 core reused by all ESP32 displays
│       │   ├── include/                     #   AppConfig, DashboardUI, HAClient, OtaManager, VoiceAssistant, UniversalMeshNode, WebConfigServer
│       │   └── src/
│       └── displays/                        # Per-board display/touch/backlight drivers
│           ├── crowpanel_advance_7/
│           └── waveshare_s3_1024x600/
└── displays/
    └── arduino_unoq_st7793/                 # Arduino UNO Q + ST7793 400x240 display
        ├── arduino/TFT_LCD/                 #   Arduino sketch & ST7793/resistive touch drivers
        ├── linux/                           #   Python HA WebSocket daemon, systemd unit & watchdog
        └── README.md
```

---

## Key Features (ESP32 Standalone Firmware)

* **Home Assistant Live Dashboard (4×2 Rich Cards / Page)**
  * Streaming HTTP `GET /api/states` initial load (handles large Home Assistant instances cleanly) + persistent WebSocket `/api/websocket` for real-time `state_changed` updates and `call_service` actions.
  * **Rich Card Types & Interactive Control Modals:**
    * **MotionBlinds / Cover (`cover`):** Inline position bar + tap to open draggable **Position Slider (0–100%)**, optional **Tilt Slider**, and **Open / Stop / Close** buttons.
    * **Airco / Climate (`climate`):** Mode-colored tile showing room & target temp + tap to open **Target Temp Slider**, `-`/`+` steppers, dynamic **HVAC Mode** buttons (`Off`, `Cool`, `Heat`, `Auto`, `Dry`, `Fan`), and **Fan / Swing Mode** selectors.
    * **Dimmers, Fans, Media & Numbers (`light`, `fan`, `media_player`, `number`, `input_number`):** Inline level bar; short tap toggles lights/fans (or set `card_type = slider` to open the slider directly), long-press (~0.5s) opens draggable **Brightness / Color Temp / Speed / Volume Slider** modal.
    * **Touch-to-Configure (`Tile Configurator`):** Tap any empty `+` tile, long-press any tile, or tap **Config** inside any control modal to pick an HA entity (with domain filter tabs), edit label, choose card type (`auto`, `slider`, `toggle`, `cover`, `climate`, `sensor`), icon, and accent color directly on screen.
  * Flicker-free PSRAM-sprite rendering with LovyanGFX, vector icons, NTP clock, page navigation, brightness cycle button, and auto-dim wake-on-touch.
* **On-Screen Touch Settings (Gear Icon — 2×2 Menu)**
  * **Set Wi-Fi:** Scan nearby Wi-Fi networks, tap to pick an SSID, type password via the built-in 800×480 touch keyboard, reconnect, or start the Setup AP.
  * **Set Home Assistant:** Edit HA URL/Token, reconnect, or auto-fill 4×2 tile pages directly from HA entities.
  * **Set UniversalMesh:** Toggle Sensor Node mode (**enabled by default**), configure **Mesh Channel** (`"1"` public or custom encrypted channel), **Encryption Salt** & **Network Key** (`lowsecc` AES-128-CTR), edit node name, adjust telemetry interval & RF fallback channel, scan Wijks, send telemetry immediately, and view live MAC / Home Wijk / Hash / CPU temp / TX / RX / 112 counters.
  * **Device Settings:** Live draggable **Brightness** slider (`5–100%`), **Screen Sleep** timeout (`Never` / `30s`–`30m`) with **Dim (10%)** or **Screen Off (0%)** action + **Sleep Now** & **Reboot**, and **Do Not Disturb (DnD)** manual toggle + **Quiet Hours Schedule** (mutes non-emergency toasts and dims display; Channel 112 emergency alerts always override Sleep & DnD).
* **UniversalMesh v2 Sensor Node & Always-On 112 Emergency Alerts**
  * Linked to [johestephan/UniversalMesh](https://github.com/johestephan/UniversalMesh) (`UM_ROLE_SENSOR`).
  * Automatically aligns its ESP-NOW channel with the active Wi-Fi channel, registers with the local Wijk, and periodically transmits sensor telemetry (`cpu_temp`, `rssi`, `bri`, `ha`, `uptime`, `heap`).
  * **Channel 112 Emergency Messages** always wake the screen to 100% brightness and preempt any view with a full-screen high-visibility red **112 EMERGENCY** alert overlay until acknowledged.
* **Built-in Web Configurator (`http://<ip>/` or `http://ha-display.local`)**
  * Automatic fallback Setup AP (`HA-Display-Setup` / `hadisplay123` at `http://192.168.4.1`) with captive portal.
  * Configure Wi-Fi, brightness/auto-dim/timezone, Home Assistant URL & Long-Lived Access Token, UniversalMesh settings, and 4×2 pages/tiles live without reflashing.

---

## Quick Start (Build from Source)

```bash
# CrowPanel Advance 7.0" (800x480 IPS, Mic + Speaker)
pio run -e crowpanel_advance_7 -t upload

# Waveshare ESP32-S3-Touch-LCD-7B (1024x600 IPS — switch board to UART mode first)
pio run -e waveshare_s3_1024x600 -t upload

# Serial monitor (115200 baud, interactive CLI: STATUS, VOICE, OTA, WIFI, HA, MESH, BRI, REBOOT)
pio device monitor -b 115200
```

---

## Adding a New ESP32 Display

All dashboard logic, Home Assistant WebSocket/HTTP integration, on-screen Settings, Web Configurator, and UniversalMesh sensor node code live in `firmware/esp32/common/`. To add a new ESP32 touchscreen board:

1. Create `firmware/esp32/displays/<board_name>/DisplayHardware.h` and `DisplayHardware.cpp` implementing `LGFX_Display` (`lgfx::LGFX_Device`) and `DisplayHardware` (`begin()`, `setBrightness(uint8_t)`, `getBrightness()`, `readTouch()`).
2. Add a new `[env:<board_name>]` section in `platformio.ini` extending `esp32_common` with `build_src_filter` pointing to `+<common/src/*>` and `+<displays/<board_name>/*>`.
3. Build and flash with `pio run -e <board_name> -t upload`.
