# Waveshare ESP32-S3-Touch-LCD-7B (1024×600 IPS)

Board driver for the **Waveshare ESP32-S3-Touch-LCD-7B** (`ESP32-S3-N16R8`, 16 MB QIO Flash, 8 MB OPI PSRAM, 1024×600 RGB565 panel, GT911 touch at `0x5D`, CH32V003 IO expander at `0x24` with smooth PWM backlight).

## Hardware Notes
- **I²C Bus:** `SDA=GPIO8`, `SCL=GPIO9` (`0x24` CH32V003 IO expander, `0x5D` GT911 touch)
- **EXIO Bits:** `EXIO1=TP_RST`, `EXIO2=BL_EN`, `EXIO3=LCD_RST`, `EXIO4=SD_CS`, `EXIO5=USB_SEL`, `EXIO6=LCD_VDD_EN`
- **RGB Driver:** Uses ESP-IDF's native `esp_lcd_new_rgb_panel()` (`pclk_hz=24MHz`, `hsync: 20/152/16`, `vsync: 3/20/12`, 20-line DRAM bounce buffer) with a zero-scaling 1:1 `rgb565_nonswapped` centered UI framebuffer (`1024×600` outer border matches active screen theme).
- **Audio:** No onboard mic/speaker (`HAS_AUDIO = false`). Alarm Clock wakes visually and fires `esp32_ha_display_alarm` events to Home Assistant.
- **Flashing:** Switch the board to **UART** mode and flash via the UART USB-C port, or use the [One-Click Web Flasher](https://johestephan.github.io/esp32-ha-display/).

## Build & Upload
```bash
pio run -e waveshare_s3_1024x600
pio run -e waveshare_s3_1024x600 -t upload
```
