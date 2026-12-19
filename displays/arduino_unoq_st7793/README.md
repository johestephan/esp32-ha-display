# Arduino UNO Q + ST7793 3.6" TFT (400×240)

Home Assistant touchscreen dashboard for the **Arduino UNO Q** (STM32U585 MCU + Linux host) paired with a 400×240 **ST7793** 8-bit parallel LCD shield with 4-wire resistive touch.

## Architecture

* **`arduino/TFT_LCD/`** — STM32U585 Arduino sketch (`TFT_LCD.ino`) + custom `ST7793_UnoQ` display and `Touch_UnoQ` resistive touch drivers. Renders a 3×2 tile dashboard and communicates with the Linux side over `Arduino_RouterBridge` (`Monitor` at 115200 baud) using a lightweight pipe-delimited protocol.
* **`linux/`** — Zero-dependency Python 3 daemon (`ha_touch_daemon.py`) running on the UNO Q's Linux host. Connects to Home Assistant via WebSocket (`/api/websocket`), bridges state updates & taps to the MCU via `arduino-router` (`127.0.0.1:7500`), and serves a live browser Web Configurator on port `8080`.

## Setup

1. Flash `arduino/TFT_LCD/TFT_LCD.ino` onto the Arduino UNO Q MCU.
2. Copy `linux/` onto the UNO Q Linux host (default path `/home/arduino/ha_touchscreen`) and enable `ha-touchscreen.service` (or run `watchdog.sh`).
3. Open `http://<unoq-ip>:8080` in your browser, enter your Home Assistant URL and Long-Lived Access Token, and configure your 3×2 tile pages live.
