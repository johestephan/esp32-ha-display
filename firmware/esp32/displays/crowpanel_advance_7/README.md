# Elecrow CrowPanel Advance 7.0" HMI (ESP32-S3-N16R8)

Display driver and hardware profile for **Elecrow CrowPanel Advance 7.0" (PCB V1.2 / V1.3 / V1.4 / V1.5)**.

## Hardware Specs

* **SoC:** ESP32-S3-WROOM-1-N16R8 (Dual-core 240 MHz, 16 MB QIO Flash, 8 MB Octal PSRAM)
* **Panel:** 7.0" 800×480 IPS TFT LCD, 16-bit parallel RGB565 (`DE=42`, `VSYNC=41`, `HSYNC=40`, `PCLK=39`)
* **Touch:** Goodix GT911 capacitive touch on `I2C` (`SDA=15`, `SCL=16`, `INT=1`, addr `0x5D` / `0x14`)
* **Backlight & Audio Co-MCU:** STC8H1K28 on `I2C` (`0x30`) — V1.3+ brightness range `0` (100% max) to `245` (off), `249` mutes the speaker amp.

## Build & Flash

From the repository root:

```bash
pio run -e crowpanel_advance_7 -t upload
```

## First-Time Setup

1. On first boot (no Wi-Fi saved), the screen starts a Setup AP **`HA-Display-Setup`** (password **`hadisplay123`**) at `http://192.168.4.1`, or tap the **Settings gear** in the top-right header to scan & join Wi-Fi directly on screen.
2. Once on your LAN, open `http://<display-ip>/` (or `http://ha-display.local`) to paste your Home Assistant Long-Lived Access Token and arrange your 4×2 tile pages.
3. **UniversalMesh Sensor Node** is enabled by default and can be toggled or inspected under **Settings → Set UniversalMesh** or in the Web Configurator.
