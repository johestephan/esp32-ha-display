#!/usr/bin/env python3
"""
Home Assistant Touchscreen Bridge & Web Configurator for Arduino UNO Q (ST7793 400x240).

- Connects to the STM32U585 MCU via arduino-router Monitor TCP proxy (127.0.0.1:7500).
- Connects to Home Assistant via WebSocket API (/api/websocket) for real-time state updates
  and service calls (pure Python 3.13 stdlib, zero external pip packages required).
- Serves a browser-based Web Configurator on port 8080 to configure the HA token, pages,
  and tiles live without reflashing the MCU.
"""

import asyncio
import base64
import hashlib
import html
import json
import os
import secrets
import socket
import ssl
import struct
import threading
import time
import unicodedata
import urllib.parse
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

BASE_DIR = Path(os.environ.get("HA_TOUCH_DIR", "/home/arduino/ha_touchscreen"))
CONFIG_PATH = BASE_DIR / "config.json"
MONITOR_HOST = os.environ.get("UNOQ_MONITOR_HOST", "127.0.0.1")
MONITOR_PORT = int(os.environ.get("UNOQ_MONITOR_PORT", "7500"))
WEB_PORT = int(os.environ.get("HA_TOUCH_WEB_PORT", "8080"))

DEFAULT_CONFIG: Dict[str, Any] = {
    "ha_url": "http://homeassistant.local:8123",
    "ha_token": "",
    "pages": [
        {
            "title": "Home",
            "tiles": []
        }
    ]
}

# RGB565 accent colors by domain/choice
COLOR_MAP = {
    "amber":  "FD20",
    "cyan":   "05DF",
    "green":  "266B",
    "purple": "A25F",
    "red":    "F986",
    "blue":   "3B5F",
    "pink":   "F8B2",
    "white":  "FFFF",
}

DOMAIN_DEFAULTS: Dict[str, Tuple[str, str]] = {
    "light":         ("light",   "FD20"),
    "switch":        ("switch",  "05DF"),
    "input_boolean": ("switch",  "05DF"),
    "scene":         ("scene",   "A25F"),
    "script":        ("scene",   "A25F"),
    "button":        ("power",   "A25F"),
    "input_button":  ("power",   "A25F"),
    "climate":       ("climate", "266B"),
    "fan":           ("fan",     "05DF"),
    "media_player":  ("media",   "3B5F"),
    "lock":          ("lock",    "F986"),
    "cover":         ("home",    "3B5F"),
    "sensor":        ("sensor",  "05DF"),
    "binary_sensor": ("sensor",  "266B"),
    "weather":       ("temp",    "05DF"),
}


def sanitize_ascii(text: str, max_len: int = 24) -> str:
    """Clean text for the 5x7 ASCII font and pipe-delimited MCU protocol."""
    if not text:
        return ""
    replacements = {
        "°": "",
        "|": "/",
        "\n": " ",
        "\r": "",
        "—": "-",
        "–": "-",
        "’": "'",
        "“": '"',
        "”": '"',
        "ä": "ae",
        "ö": "oe",
        "ü": "ue",
        "Ä": "Ae",
        "Ö": "Oe",
        "Ü": "Ue",
        "ß": "ss",
    }
    for k, v in replacements.items():
        text = text.replace(k, v)
    text = unicodedata.normalize("NFKD", text)
    cleaned = "".join(ch if 32 <= ord(ch) < 127 else "" for ch in text).strip()
    return cleaned[:max_len]


def get_local_ip() -> str:
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("1.1.1.1", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        try:
            return socket.gethostbyname(socket.gethostname())
        except Exception:
            return "127.0.0.1"


def load_config() -> Dict[str, Any]:
    BASE_DIR.mkdir(parents=True, exist_ok=True)
    if CONFIG_PATH.exists():
        try:
            data = json.loads(CONFIG_PATH.read_text(encoding="utf-8"))
            merged = dict(DEFAULT_CONFIG)
            merged.update(data)
            if not merged.get("pages"):
                merged["pages"] = [{"title": "Home", "tiles": []}]
            return merged
        except Exception as e:
            print(f"[config] Failed reading config, using defaults: {e}", flush=True)
    save_config(DEFAULT_CONFIG)
    return json.loads(json.dumps(DEFAULT_CONFIG))


def save_config(cfg: Dict[str, Any]) -> None:
    BASE_DIR.mkdir(parents=True, exist_ok=True)
    tmp = CONFIG_PATH.with_suffix(".tmp")
    with open(tmp, "w", encoding="utf-8") as f:
        f.write(json.dumps(cfg, indent=2))
        f.flush()
        os.fsync(f.fileno())
    tmp.replace(CONFIG_PATH)
    try:
        dir_fd = os.open(str(BASE_DIR), os.O_RDONLY)
        try:
            os.fsync(dir_fd)
        finally:
            os.close(dir_fd)
    except OSError:
        pass


class SimpleAsyncWS:
    """Minimal RFC 6455 asyncio WebSocket client using Python stdlib only."""

    def __init__(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter):
        self.reader = reader
        self.writer = writer
        self.closed = False

    @classmethod
    async def connect(cls, url: str, timeout: float = 10.0) -> "SimpleAsyncWS":
        parsed = urllib.parse.urlparse(url)
        is_wss = parsed.scheme == "wss"
        host = parsed.hostname or "127.0.0.1"
        port = parsed.port or (443 if is_wss else 80)
        path = parsed.path or "/"
        if parsed.query:
            path += "?" + parsed.query

        ssl_ctx = None
        if is_wss:
            ssl_ctx = ssl.create_default_context()
            ssl_ctx.check_hostname = False
            ssl_ctx.verify_mode = ssl.CERT_NONE

        reader, writer = await asyncio.wait_for(
            asyncio.open_connection(host, port, ssl=ssl_ctx), timeout=timeout
        )

        key = base64.b64encode(secrets.token_bytes(16)).decode("ascii")
        host_header = f"{host}:{port}" if parsed.port else host
        req = (
            f"GET {path} HTTP/1.1\r\n"
            f"Host: {host_header}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        )
        writer.write(req.encode("ascii"))
        await writer.drain()

        status_line = await asyncio.wait_for(reader.readline(), timeout=timeout)
        if b"101" not in status_line:
            writer.close()
            raise ConnectionError(f"WebSocket handshake failed: {status_line!r}")

        while True:
            line = await asyncio.wait_for(reader.readline(), timeout=timeout)
            if line in (b"\r\n", b"\n", b""):
                break

        return cls(reader, writer)

    async def send_frame(self, opcode: int, payload: bytes) -> None:
        if self.closed:
            return
        header = bytearray()
        header.append(0x80 | opcode)
        length = len(payload)
        if length < 126:
            header.append(0x80 | length)
        elif length < 65536:
            header.append(0x80 | 126)
            header.extend(struct.pack("!H", length))
        else:
            header.append(0x80 | 127)
            header.extend(struct.pack("!Q", length))

        mask_key = secrets.token_bytes(4)
        header.extend(mask_key)
        masked = bytes(b ^ mask_key[i & 3] for i, b in enumerate(payload))
        self.writer.write(bytes(header) + masked)
        await self.writer.drain()

    async def send_json(self, obj: Dict[str, Any]) -> None:
        await self.send_frame(0x1, json.dumps(obj).encode("utf-8"))

    async def recv_text(self) -> Optional[str]:
        chunks: List[bytes] = []
        while True:
            hdr = await self.reader.readexactly(2)
            b1, b2 = hdr[0], hdr[1]
            fin = (b1 & 0x80) != 0
            opcode = b1 & 0x0F
            masked = (b2 & 0x80) != 0
            length = b2 & 0x7F

            if length == 126:
                length = struct.unpack("!H", await self.reader.readexactly(2))[0]
            elif length == 127:
                length = struct.unpack("!Q", await self.reader.readexactly(8))[0]

            mask_key = await self.reader.readexactly(4) if masked else b""
            data = await self.reader.readexactly(length) if length else b""
            if masked:
                data = bytes(b ^ mask_key[i & 3] for i, b in enumerate(data))

            if opcode == 0x8:  # Close
                self.closed = True
                return None
            if opcode == 0x9:  # Ping
                await self.send_frame(0xA, data)
                continue
            if opcode == 0xA:  # Pong
                continue

            chunks.append(data)
            if fin:
                return b"".join(chunks).decode("utf-8", errors="replace")

    async def close(self) -> None:
        self.closed = True
        try:
            self.writer.close()
            await self.writer.wait_closed()
        except Exception:
            pass


class HATouchController:
    def __init__(self, loop: asyncio.AbstractEventLoop):
        self.loop = loop
        self.config: Dict[str, Any] = load_config()
        self.states: Dict[str, Dict[str, Any]] = {}
        self.current_page: int = 0
        self.ha_connected: bool = False
        self.ha_status_msg: str = "Not configured"
        self.mcu_writer: Optional[asyncio.StreamWriter] = None
        self.ws: Optional[SimpleAsyncWS] = None
        self.ws_msg_id: int = 10
        self._ha_reconnect_event = asyncio.Event()
        self._mcu_lock = asyncio.Lock()

    def get_pages(self) -> List[Dict[str, Any]]:
        pages = self.config.get("pages") or [{"title": "Home", "tiles": []}]
        return pages

    def format_tile_state(self, entity_id: str, tile_cfg: Dict[str, Any]) -> Tuple[str, int, str, str, str]:
        """Returns (icon, active, color565, label, value)."""
        domain = entity_id.split(".")[0] if "." in entity_id else "home"
        def_icon, def_col = DOMAIN_DEFAULTS.get(domain, ("home", "05DF"))
        icon = tile_cfg.get("icon") or def_icon
        color = tile_cfg.get("color") or def_col
        if color in COLOR_MAP:
            color = COLOR_MAP[color]

        st = self.states.get(entity_id)
        if not st:
            label = sanitize_ascii(tile_cfg.get("label") or entity_id.split(".")[-1].replace("_", " "), 18)
            return (icon, 0, color, label, "N/A")

        attrs = st.get("attributes", {})
        raw_state = str(st.get("state", "unknown"))
        friendly = attrs.get("friendly_name") or entity_id.split(".")[-1].replace("_", " ")
        label = sanitize_ascii(tile_cfg.get("label") or friendly, 18)

        active = 0
        value = raw_state.upper()

        if domain == "light":
            active = 1 if raw_state == "on" else 0
            bri = attrs.get("brightness")
            if active and isinstance(bri, (int, float)):
                pct = int(round((bri / 255.0) * 100))
                value = f"{pct}%"
            else:
                value = "ON" if active else "OFF"
        elif domain in ("switch", "input_boolean", "fan"):
            active = 1 if raw_state == "on" else 0
            value = "ON" if active else "OFF"
        elif domain == "climate":
            active = 1 if raw_state not in ("off", "unavailable", "unknown") else 0
            cur = attrs.get("current_temperature")
            tgt = attrs.get("temperature")
            if cur is not None:
                value = f"{cur:.1f}C" if isinstance(cur, float) else f"{cur}C"
            elif tgt is not None:
                value = f"{tgt}C"
            else:
                value = raw_state[:8].upper()
        elif domain in ("sensor", "weather"):
            unit = attrs.get("unit_of_measurement", "")
            if domain == "weather":
                temp = attrs.get("temperature")
                value = f"{temp}C" if temp is not None else raw_state[:9]
            else:
                try:
                    num = float(raw_state)
                    num_s = f"{num:.1f}" if abs(num) < 100 and (num % 1 != 0) else f"{int(round(num))}"
                    value = f"{num_s}{unit}"
                except Exception:
                    value = raw_state[:9]
            active = 0
        elif domain == "binary_sensor":
            active = 1 if raw_state == "on" else 0
            value = "OPEN" if active and attrs.get("device_class") in ("door", "window", "opening") else ("YES" if active else "OK")
        elif domain == "media_player":
            active = 1 if raw_state == "playing" else 0
            value = "PLAY" if active else raw_state[:7].upper()
        elif domain == "lock":
            active = 1 if raw_state == "unlocked" else 0
            value = "OPEN" if active else "LOCKED"
        elif domain == "cover":
            active = 1 if raw_state == "open" else 0
            pos = attrs.get("current_position")
            value = f"{pos}%" if isinstance(pos, (int, float)) else raw_state[:7].upper()
        elif domain in ("scene", "script", "button", "input_button"):
            active = 0
            value = "RUN"

        return (icon, active, color, label, sanitize_ascii(value, 9))

    async def send_mcu(self, line: str) -> None:
        async with self._mcu_lock:
            if not self.mcu_writer:
                return
            try:
                self.mcu_writer.write((line + "\n").encode("ascii", errors="ignore"))
                await self.mcu_writer.drain()
                await asyncio.sleep(0.015)
            except Exception as e:
                print(f"[mcu] write error: {e}", flush=True)
                self.mcu_writer = None

    async def push_header(self) -> None:
        pages = self.get_pages()
        if self.current_page >= len(pages):
            self.current_page = 0
        title = sanitize_ascii(pages[self.current_page].get("title", "Home"), 14)
        page_str = f"{self.current_page + 1}/{len(pages)}"
        clock_str = datetime.now().strftime("%H:%M")
        status_code = 2 if self.ha_connected else (1 if not self.config.get("ha_token") else 0)
        await self.send_mcu(f"HDR|{status_code}|{title}|{page_str}|{clock_str}")

    async def push_toast(self, message: str, color565: str = "9CF3") -> None:
        await self.send_mcu(f"TOAST|{color565}|{sanitize_ascii(message, 46)}")

    async def push_full_screen(self) -> None:
        await self.push_header()
        ip = get_local_ip()
        web_url = f"http://{ip}:{WEB_PORT}"
        ha_url = self.config.get("ha_url", "http://homeassistant.local:8123")

        if not self.config.get("ha_token"):
            await self.send_mcu(f"SETUP|{web_url}|{sanitize_ascii(ha_url, 32)}")
            await self.push_toast(f"Web UI: {web_url}", "05DF")
            return

        pages = self.get_pages()
        if self.current_page >= len(pages):
            self.current_page = 0
        tiles = pages[self.current_page].get("tiles", [])

        await self.send_mcu("CLEAR")
        for slot in range(6):
            if slot < len(tiles) and tiles[slot] and tiles[slot].get("entity_id"):
                tc = tiles[slot]
                icon, active, col, label, val = self.format_tile_state(tc["entity_id"], tc)
                await self.send_mcu(f"TILE|{slot}|{icon}|{active}|{col}|{label}|{val}")
            else:
                await self.send_mcu(f"TILE|{slot}|home|0|320B||")

        if self.ha_connected:
            await self.push_toast(f"HA Connected | Config: {web_url}", "266B")
        else:
            await self.push_toast(f"HA: {self.ha_status_msg} | {web_url}", "FD20")

    async def push_tile_for_entity(self, entity_id: str) -> None:
        if not self.config.get("ha_token"):
            return
        pages = self.get_pages()
        if self.current_page >= len(pages):
            return
        tiles = pages[self.current_page].get("tiles", [])
        for slot, tc in enumerate(tiles[:6]):
            if tc and tc.get("entity_id") == entity_id:
                icon, active, col, label, val = self.format_tile_state(entity_id, tc)
                await self.send_mcu(f"TILE|{slot}|{icon}|{active}|{col}|{label}|{val}")

    def auto_populate_pages(self) -> List[Dict[str, Any]]:
        """Build sensible starter pages from real Home Assistant entities."""
        preferred_order = [
            "light", "switch", "scene", "climate", "media_player",
            "fan", "cover", "lock", "input_boolean", "script",
            "weather", "sensor", "binary_sensor"
        ]
        by_domain: Dict[str, List[Dict[str, Any]]] = {d: [] for d in preferred_order}
        for eid, st in sorted(self.states.items()):
            if st.get("state") in ("unavailable", "unknown"):
                continue
            dom = eid.split(".")[0]
            if dom in by_domain:
                by_domain[dom].append(st)

        def make_tile(st: Dict[str, Any]) -> Dict[str, Any]:
            eid = st["entity_id"]
            dom = eid.split(".")[0]
            icon, col = DOMAIN_DEFAULTS.get(dom, ("home", "05DF"))
            name = st.get("attributes", {}).get("friendly_name") or eid.split(".")[-1].replace("_", " ")
            return {
                "entity_id": eid,
                "label": sanitize_ascii(name, 16),
                "icon": icon,
                "color": col,
            }

        controls = []
        for dom in ("light", "switch", "input_boolean", "fan", "cover", "lock", "media_player"):
            controls.extend(by_domain[dom])
        scenes = by_domain["scene"] + by_domain["script"]
        climate_sensors = by_domain["climate"] + by_domain["weather"] + [
            s for s in by_domain["sensor"]
            if s.get("attributes", {}).get("device_class") in ("temperature", "humidity", "power", "energy", "battery")
        ] + by_domain["binary_sensor"]

        pages: List[Dict[str, Any]] = []
        if controls:
            pages.append({"title": "Controls", "tiles": [make_tile(s) for s in controls[:6]]})
            if len(controls) > 6:
                pages.append({"title": "Controls 2", "tiles": [make_tile(s) for s in controls[6:12]]})
        if scenes:
            pages.append({"title": "Scenes", "tiles": [make_tile(s) for s in scenes[:6]]})
        if climate_sensors:
            pages.append({"title": "Sensors", "tiles": [make_tile(s) for s in climate_sensors[:6]]})

        if not pages:
            any_ent = list(self.states.values())[:6]
            pages.append({"title": "Home", "tiles": [make_tile(s) for s in any_ent]})
        return pages

    async def handle_tile_tap(self, slot: int) -> None:
        if not self.config.get("ha_token"):
            await self.push_full_screen()
            return

        pages = self.get_pages()
        if self.current_page >= len(pages):
            return
        tiles = pages[self.current_page].get("tiles", [])
        if slot < 0 or slot >= len(tiles) or not tiles[slot]:
            return

        tc = tiles[slot]
        eid = tc.get("entity_id", "")
        if not eid:
            return

        domain = eid.split(".")[0]
        label = sanitize_ascii(tc.get("label") or eid, 18)
        st = self.states.get(eid, {})
        raw_state = str(st.get("state", "unknown"))

        service_domain = domain
        service_name = None
        service_data: Dict[str, Any] = {"entity_id": eid}

        if domain in ("light", "switch", "input_boolean", "fan", "cover"):
            service_name = "toggle"
        elif domain in ("scene", "script"):
            service_name = "turn_on"
        elif domain in ("button", "input_button"):
            service_name = "press"
        elif domain == "media_player":
            service_name = "media_play_pause"
        elif domain == "lock":
            service_name = "lock" if raw_state == "unlocked" else "unlock"
        elif domain == "climate":
            service_name = "turn_off" if raw_state != "off" else "turn_on"
        else:
            unit = st.get("attributes", {}).get("unit_of_measurement", "")
            await self.push_toast(f"{label}: {raw_state} {unit}", "05DF")
            return

        if not self.ws or not self.ha_connected:
            await self.push_toast("HA not connected!", "F800")
            return

        self.ws_msg_id += 1
        msg = {
            "id": self.ws_msg_id,
            "type": "call_service",
            "domain": service_domain,
            "service": service_name,
            "service_data": service_data,
        }
        try:
            await self.ws.send_json(msg)
            await self.push_toast(f"{service_name}: {label}", "FD20")
        except Exception as e:
            await self.push_toast(f"Call err: {e}", "F800")

    async def handle_mcu_line(self, line: str) -> None:
        line = line.strip()
        if not line:
            return
        parts = line.split("|")
        cmd = parts[0]
        if cmd == "READY":
            print(f"[mcu] {line}", flush=True)
            await self.push_full_screen()
        elif cmd == "TAP" and len(parts) >= 2:
            print(f"[mcu] {line}", flush=True)
            if parts[1] == "SETUP":
                await self.push_full_screen()
            else:
                try:
                    slot = int(parts[1])
                    await self.handle_tile_tap(slot)
                except ValueError:
                    pass
        elif cmd == "NAV" and len(parts) >= 2:
            print(f"[mcu] {line}", flush=True)
            pages = self.get_pages()
            if len(pages) > 1:
                if parts[1] == "NEXT":
                    self.current_page = (self.current_page + 1) % len(pages)
                elif parts[1] == "PREV":
                    self.current_page = (self.current_page - 1) % len(pages)
                await self.push_full_screen()
            else:
                await self.push_toast("Only 1 page configured", "9CF3")

    async def mcu_loop(self) -> None:
        while True:
            try:
                reader, writer = await asyncio.open_connection(MONITOR_HOST, MONITOR_PORT)
                self.mcu_writer = writer
                print(f"[mcu] Connected to {MONITOR_HOST}:{MONITOR_PORT}", flush=True)
                await asyncio.sleep(0.2)
                await self.push_full_screen()

                while True:
                    raw = await reader.readline()
                    if not raw:
                        break
                    await self.handle_mcu_line(raw.decode("utf-8", errors="ignore"))
            except Exception as e:
                print(f"[mcu] Connection error: {e}", flush=True)
            finally:
                if self.mcu_writer:
                    try:
                        self.mcu_writer.close()
                    except Exception:
                        pass
                self.mcu_writer = None
            await asyncio.sleep(2.0)

    async def clock_loop(self) -> None:
        last_hm = ""
        while True:
            hm = datetime.now().strftime("%H:%M")
            if hm != last_hm and self.mcu_writer:
                last_hm = hm
                await self.push_header()
            await asyncio.sleep(5.0)

    async def ha_loop(self) -> None:
        while True:
            self._ha_reconnect_event.clear()
            token = (self.config.get("ha_token") or "").strip()
            ha_url = (self.config.get("ha_url") or "http://homeassistant.local:8123").strip().rstrip("/")

            if not token:
                self.ha_connected = False
                self.ha_status_msg = "Waiting for HA token"
                await self.push_full_screen()
                await self._ha_reconnect_event.wait()
                continue

            ws_url = ha_url.replace("https://", "wss://").replace("http://", "ws://") + "/api/websocket"
            print(f"[ha] Connecting to {ws_url} ...", flush=True)
            self.ha_status_msg = "Connecting..."
            await self.push_header()

            ws = None
            try:
                ws = await SimpleAsyncWS.connect(ws_url, timeout=10.0)
                self.ws = ws

                # Expect auth_required
                first = json.loads(await ws.recv_text() or "{}")
                if first.get("type") == "auth_required":
                    await ws.send_json({"type": "auth", "access_token": token})

                auth_res = json.loads(await ws.recv_text() or "{}")
                if auth_res.get("type") != "auth_ok":
                    self.ha_connected = False
                    self.ha_status_msg = "Invalid HA token"
                    print(f"[ha] Auth failed: {auth_res}", flush=True)
                    await self.push_toast("HA Auth failed - check token", "F800")
                    await ws.close()
                    self.ws = None
                    try:
                        await asyncio.wait_for(self._ha_reconnect_event.wait(), timeout=15.0)
                    except asyncio.TimeoutError:
                        pass
                    continue

                self.ha_connected = True
                self.ha_status_msg = "Connected"
                print("[ha] Authenticated OK!", flush=True)

                await ws.send_json({"id": 1, "type": "get_states"})
                await ws.send_json({"id": 2, "type": "subscribe_events", "event_type": "state_changed"})

                while not self._ha_reconnect_event.is_set():
                    recv_task = asyncio.create_task(ws.recv_text())
                    ev_task = asyncio.create_task(self._ha_reconnect_event.wait())
                    done, pending = await asyncio.wait(
                        {recv_task, ev_task}, return_when=asyncio.FIRST_COMPLETED
                    )
                    for t in pending:
                        t.cancel()
                    if ev_task in done:
                        break
                    text = recv_task.result()
                    if text is None:
                        break
                    msg = json.loads(text)
                    mtype = msg.get("type")
                    if mtype == "result" and msg.get("id") == 1 and msg.get("success"):
                        self.states = {s["entity_id"]: s for s in msg.get("result", [])}
                        print(f"[ha] Loaded {len(self.states)} entities", flush=True)
                        # Auto-populate if all pages are empty
                        pages = self.get_pages()
                        if len(pages) == 1 and not pages[0].get("tiles"):
                            self.config["pages"] = self.auto_populate_pages()
                            save_config(self.config)
                        await self.push_full_screen()
                    elif mtype == "event":
                        ev = msg.get("event", {})
                        if ev.get("event_type") == "state_changed":
                            new_st = ev.get("data", {}).get("new_state")
                            if new_st and "entity_id" in new_st:
                                eid = new_st["entity_id"]
                                self.states[eid] = new_st
                                await self.push_tile_for_entity(eid)
            except Exception as e:
                print(f"[ha] WebSocket error: {e}", flush=True)
                self.ha_connected = False
                self.ha_status_msg = f"Disconnected ({type(e).__name__})"
                await self.push_header()
                await self.push_toast(f"HA reconnect: {e}", "FD20")
            finally:
                if ws:
                    await ws.close()
                self.ws = None
                self.ha_connected = False

            try:
                await asyncio.wait_for(self._ha_reconnect_event.wait(), timeout=5.0)
            except asyncio.TimeoutError:
                pass

    def trigger_reload(self, reconnect_ha: bool = False) -> None:
        if reconnect_ha:
            self.loop.call_soon_threadsafe(self._ha_reconnect_event.set)
        else:
            asyncio.run_coroutine_threadsafe(self.push_full_screen(), self.loop)


WEB_HTML = """<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>UNO Q Home Assistant Touchscreen</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --border:#334155; --text:#f8fafc; --muted:#94a3b8; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; }
  * { box-sizing:border-box; }
  body { margin:0; font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--text); padding:20px; max-width:960px; margin:0 auto; }
  h1 { margin:0 0 6px; font-size:22px; }
  .sub { color:var(--muted); margin-bottom:18px; font-size:14px; }
  .card { background:var(--card); border:1px solid var(--border); border-radius:12px; padding:16px; margin-bottom:16px; }
  .row { display:flex; gap:10px; flex-wrap:wrap; align-items:center; }
  label { display:block; font-size:12px; color:var(--muted); margin-bottom:4px; }
  input, select { background:#0f172a; color:var(--text); border:1px solid var(--border); border-radius:8px; padding:8px 10px; font-size:14px; }
  input[type=text], input[type=password] { width:100%; }
  button { background:var(--accent); color:#0f172a; border:none; border-radius:8px; padding:9px 14px; font-weight:600; cursor:pointer; font-size:14px; }
  button.sec { background:#334155; color:var(--text); }
  button.ok { background:var(--ok); color:#052e16; }
  button.danger { background:#ef4444; color:#fff; }
  .badge { display:inline-block; padding:3px 10px; border-radius:999px; font-size:12px; font-weight:600; }
  .badge.ok { background:#14532d; color:#86efac; }
  .badge.warn { background:#78350f; color:#fde68a; }
  .grid { display:grid; grid-template-columns:repeat(3,1fr); gap:10px; margin-top:12px; }
  @media (max-width:720px){ .grid { grid-template-columns:1fr; } }
  .tile-ed { background:#0f172a; border:1px solid var(--border); border-radius:10px; padding:10px; display:flex; flex-direction:column; gap:6px; }
  .tile-ed h4 { margin:0; font-size:13px; color:var(--accent); display:flex; justify-content:space-between; }
  .tabs { display:flex; gap:8px; flex-wrap:wrap; margin-bottom:12px; }
  .tab { background:#334155; color:var(--text); padding:6px 12px; border-radius:8px; cursor:pointer; font-size:13px; }
  .tab.active { background:var(--accent); color:#0f172a; font-weight:700; }
  #msg { font-size:13px; color:var(--ok); margin-left:8px; }
</style>
</head>
<body>
  <h1>Arduino UNO Q &bull; Home Assistant Touchscreen</h1>
  <div class="sub">ST7793 400&times;240 Resistive Touch Panel &nbsp; <span id="statusBadge" class="badge warn">Loading...</span></div>

  <div class="card">
    <div class="row" style="align-items:flex-end;">
      <div style="flex:1;min-width:220px;">
        <label>Home Assistant URL</label>
        <input id="haUrl" type="text" placeholder="http://homeassistant.local:8123">
      </div>
      <div style="flex:2;min-width:260px;">
        <label>Long-Lived Access Token (Profile &rarr; Security &rarr; Long-Lived Access Tokens)</label>
        <input id="haToken" type="password" placeholder="Paste Home Assistant token...">
      </div>
      <div>
        <button class="ok" onclick="saveConnection()">Save &amp; Connect</button>
      </div>
    </div>
  </div>

  <div class="card">
    <div class="row" style="justify-content:space-between;margin-bottom:10px;">
      <div class="tabs" id="pageTabs"></div>
      <div class="row">
        <button class="sec" onclick="addPage()">+ Page</button>
        <button class="sec" onclick="autoFill()">Auto-fill from HA</button>
        <button class="ok" onclick="savePages()">Save Layout to Screen</button>
        <span id="msg"></span>
      </div>
    </div>
    <div class="row" style="margin-bottom:8px;">
      <label style="margin:0;">Page Title:</label>
      <input id="pageTitle" type="text" style="width:200px;" oninput="updatePageTitle(this.value)">
      <button class="danger" onclick="deletePage()" style="padding:6px 10px;font-size:12px;">Delete Page</button>
    </div>
    <div class="grid" id="tileGrid"></div>
  </div>

  <datalist id="entityList"></datalist>

<script>
let state = { config: { ha_url:'', ha_token:'', pages:[{title:'Home',tiles:[]}] }, entities: [], connected: false, status_msg: '' };
let curPage = 0;

const ICONS = ['light','switch','scene','climate','media','sensor','lock','fan','temp','power','home'];
const COLORS = [
  ['FD20','Amber'], ['05DF','Cyan'], ['266B','Green'], ['A25F','Purple'],
  ['3B5F','Blue'], ['F986','Red'], ['F8B2','Pink']
];

async function refresh() {
  const res = await fetch('/api/status');
  state = await res.json();
  document.getElementById('haUrl').value = state.config.ha_url || 'http://homeassistant.local:8123';
  if (state.has_token && !document.getElementById('haToken').value) {
    document.getElementById('haToken').placeholder = 'Token saved (leave blank to keep existing)';
  }
  const b = document.getElementById('statusBadge');
  b.textContent = state.connected ? `Connected (${state.entities.length} entities)` : state.status_msg;
  b.className = 'badge ' + (state.connected ? 'ok' : 'warn');

  const dl = document.getElementById('entityList');
  dl.innerHTML = state.entities.map(e => `<option value="${e.entity_id}">${e.name} (${e.state})</option>`).join('');
  renderPages();
}

function renderPages() {
  const pages = state.config.pages || [{title:'Home', tiles:[]}];
  if (curPage >= pages.length) curPage = 0;
  document.getElementById('pageTabs').innerHTML = pages.map((p, i) =>
    `<div class="tab ${i===curPage?'active':''}" onclick="selectPage(${i})">${i+1}. ${p.title||'Page'}</div>`
  ).join('');
  document.getElementById('pageTitle').value = pages[curPage].title || '';

  const tiles = pages[curPage].tiles || [];
  let html = '';
  for (let i = 0; i < 6; i++) {
    const t = tiles[i] || { entity_id:'', label:'', icon:'light', color:'FD20' };
    html += `<div class="tile-ed">
      <h4><span>Tile ${i+1}</span><button class="sec" style="padding:2px 8px;font-size:11px;" onclick="testTap(${i})">Tap</button></h4>
      <input list="entityList" placeholder="entity_id (e.g. light.living_room)" value="${t.entity_id||''}" onchange="setTile(${i},'entity_id',this.value)">
      <input placeholder="Custom label (optional)" value="${t.label||''}" onchange="setTile(${i},'label',this.value)">
      <div class="row">
        <select style="flex:1" onchange="setTile(${i},'icon',this.value)">
          ${ICONS.map(ic => `<option value="${ic}" ${t.icon===ic?'selected':''}>${ic}</option>`).join('')}
        </select>
        <select style="flex:1" onchange="setTile(${i},'color',this.value)">
          ${COLORS.map(([hex,nm]) => `<option value="${hex}" ${t.color===hex?'selected':''}>${nm}</option>`).join('')}
        </select>
      </div>
    </div>`;
  }
  document.getElementById('tileGrid').innerHTML = html;
}

function selectPage(i) { curPage = i; renderPages(); }
function updatePageTitle(v) { state.config.pages[curPage].title = v; renderPages(); }
function addPage() { state.config.pages.push({ title: 'Page ' + (state.config.pages.length+1), tiles: [] }); curPage = state.config.pages.length - 1; renderPages(); }
function deletePage() { if (state.config.pages.length <= 1) return; state.config.pages.splice(curPage, 1); curPage = 0; renderPages(); }

function setTile(idx, key, val) {
  const tiles = state.config.pages[curPage].tiles;
  while (tiles.length <= idx) tiles.push({entity_id:'', label:'', icon:'light', color:'FD20'});
  tiles[idx][key] = val.trim();
}

async function saveConnection() {
  const payload = {
    ha_url: document.getElementById('haUrl').value.trim(),
    ha_token: document.getElementById('haToken').value.trim()
  };
  await fetch('/api/connection', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify(payload) });
  document.getElementById('haToken').value = '';
  flashMsg('Connecting to Home Assistant...');
  setTimeout(refresh, 1800);
}

async function savePages() {
  await fetch('/api/pages', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify({ pages: state.config.pages, page_index: curPage }) });
  flashMsg('Updated TFT screen!');
}

async function autoFill() {
  const res = await fetch('/api/autofill', { method:'POST' });
  const data = await res.json();
  state.config.pages = data.pages;
  curPage = 0;
  renderPages();
  flashMsg('Auto-filled from HA!');
}

async function testTap(slot) {
  await fetch('/api/tap', { method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify({ page: curPage, slot }) });
  flashMsg('Sent tap ' + (slot+1));
}

function flashMsg(txt) {
  const el = document.getElementById('msg');
  el.textContent = txt;
  setTimeout(() => { if (el.textContent === txt) el.textContent = ''; }, 3000);
}

refresh();
setInterval(() => { if (!state.connected) refresh(); }, 5000);
</script>
</body>
</html>
"""


def start_web_server(ctrl: HATouchController) -> ThreadingHTTPServer:
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt: str, *args: Any) -> None:
            pass

        def _send_json(self, obj: Any, status: int = 200) -> None:
            body = json.dumps(obj).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self) -> None:
            if self.path == "/" or self.path.startswith("/?"):
                body = WEB_HTML.encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "text/html; charset=utf-8")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)
            elif self.path == "/api/status":
                safe_cfg = {
                    "ha_url": ctrl.config.get("ha_url", ""),
                    "pages": ctrl.get_pages(),
                }
                entities = [
                    {
                        "entity_id": eid,
                        "name": st.get("attributes", {}).get("friendly_name", eid),
                        "state": st.get("state", ""),
                    }
                    for eid, st in sorted(ctrl.states.items())
                    if st.get("state") not in ("unavailable", "unknown")
                ]
                self._send_json({
                    "connected": ctrl.ha_connected,
                    "status_msg": ctrl.ha_status_msg,
                    "has_token": bool(ctrl.config.get("ha_token")),
                    "config": safe_cfg,
                    "entities": entities,
                })
            else:
                self.send_error(404)

        def do_POST(self) -> None:
            length = int(self.headers.get("Content-Length", "0"))
            raw = self.rfile.read(length) if length else b"{}"
            try:
                data = json.loads(raw.decode("utf-8"))
            except Exception:
                self._send_json({"error": "invalid json"}, 400)
                return

            if self.path == "/api/connection":
                if data.get("ha_url"):
                    ctrl.config["ha_url"] = data["ha_url"].strip().rstrip("/")
                if data.get("ha_token"):
                    ctrl.config["ha_token"] = data["ha_token"].strip()
                save_config(ctrl.config)
                ctrl.trigger_reload(reconnect_ha=True)
                self._send_json({"ok": True})
            elif self.path == "/api/pages":
                pages = data.get("pages")
                if isinstance(pages, list) and pages:
                    ctrl.config["pages"] = pages
                    if isinstance(data.get("page_index"), int):
                        ctrl.current_page = max(0, min(data["page_index"], len(pages) - 1))
                    save_config(ctrl.config)
                    ctrl.trigger_reload(reconnect_ha=False)
                self._send_json({"ok": True})
            elif self.path == "/api/autofill":
                pages = ctrl.auto_populate_pages()
                ctrl.config["pages"] = pages
                ctrl.current_page = 0
                save_config(ctrl.config)
                ctrl.trigger_reload(reconnect_ha=False)
                self._send_json({"ok": True, "pages": pages})
            elif self.path == "/api/tap":
                if isinstance(data.get("page"), int):
                    ctrl.current_page = data["page"]
                slot = int(data.get("slot", -1))
                asyncio.run_coroutine_threadsafe(ctrl.handle_tile_tap(slot), ctrl.loop)
                self._send_json({"ok": True})
            else:
                self.send_error(404)

    server = ThreadingHTTPServer(("0.0.0.0", WEB_PORT), Handler)
    t = threading.Thread(target=server.serve_forever, daemon=True)
    t.start()
    print(f"[web] Configurator listening on http://0.0.0.0:{WEB_PORT}", flush=True)
    return server


async def main() -> None:
    loop = asyncio.get_running_loop()
    ctrl = HATouchController(loop)
    start_web_server(ctrl)
    await asyncio.gather(
        ctrl.mcu_loop(),
        ctrl.ha_loop(),
        ctrl.clock_loop(),
    )


if __name__ == "__main__":
    asyncio.run(main())
