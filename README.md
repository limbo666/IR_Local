# IR_Local — ESP32 Wi-Fi IR Remote & Room Blaster

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32-orange.svg)](platformio.ini)
[![OTA](https://img.shields.io/badge/Updates-ArduinoOTA-brightgreen.svg)](#wireless-ota-updates)
[![Web UI](https://img.shields.io/badge/UI-Self--Hosted%20LittleFS-purple.svg)](#web-interface)

![IR_Local ESP32 IR Remote Hero Showcase](docs/images/hero_showcase.jpg)

**IR_Local** is a fast, self-hosted, wall-powered **ESP32 Wi-Fi IR remote control and room IR blaster** built with **PlatformIO** and **LittleFS** to replace physical infrared remotes for TVs, soundbars, set-top boxes, fans, and ACs — no cloud, no hub required.

Accessible from any phone, tablet, or desktop browser at **`http://ir.local/`**, **IR_Local** features a multi-device remote-first web UI, **per-device color themes**, **TSOP1730 / TSOP38238 IR learning with automatic NEC bit-period recovery**, **wireless `ArduinoOTA` updates**, **UDP broadcast auto-discovery (port `4210`)**, a **REST / Home Assistant Trigger API**, and a **non-blocking WS2812 status LED**.

**Keywords:** `ESP32` · `IR blaster` · `IR remote` · `Wi-Fi infrared controller` · `self-hosted` · `LittleFS` · `ArduinoOTA` · `Home Assistant` · `IRremoteESP8266` · `NEC` · `WS2812` · `BS170` · `TSOP1730` · `TSOP38238` · `PlatformIO`

> **Full Printable Manual:** [`docs/ESP32_IR_Remote_Reference_Guide.pdf`](docs/ESP32_IR_Remote_Reference_Guide.pdf) (schematics, screenshots, OTA guide, and automation examples)

---

## Why IR_Local?

- **Local-First & Fast:** Runs 100% on your ESP32 (`http://ir.local/`) — no cloud, no account, no internet required. RAM-cached lookups keep commands snappy (**~157 ms** end-to-end).
- **Automation-Ready API:** Trigger any button from **Home Assistant**, `curl`, PowerShell, Python, Node-RED, Stream Deck, or phone Shortcuts in one URL (`GET`/`POST /api/trigger?button=power&device=dev-tv&repeat=1`).
- **UDP Auto-Discovery (Port `4210`):** Finds the device IP, hostname, MAC, and RSSI automatically on the LAN — even when mDNS `.local` isn't available.
- **Deep Customization:** Unlimited devices, **per-device color themes** (7 accent colors), 3 base themes (`Charcoal Dark`, `OLED Black`, `Steel Slate`), toggleable Color Row & 2 custom extra buttons, persisted `0–9` numpad, and a software-configurable **WS2812 status LED** (`on/off`, `breath`/`steady`, brightness).
- **Effortless Learning & Editing:** Edit button names, remote slots, and **IR repeat counts** inline without deleting; **Quick-Learn Wizard** for fast setup; automatic **TSOP1730 NEC bit-period recovery**.
- **Set-It-and-Forget-It Maintenance:** Wireless **HTTP OTA (`POST /api/update`)** & `ArduinoOTA`, 20 s hardware Task Watchdog (`esp_task_wdt`), `WiFi.setSleep(false)` with active reconnect & UDP re-bind, NVS-protected Wi-Fi/LED/diag settings, persistent `/diag.log` (`GET`/`POST`/`DELETE /api/diag`), remote reboot, and 1-click JSON backup/restore.

---

## Web Interface

| Remote Tab | Signals Tab |
| :---: | :---: |
| ![Remote Tab](docs/images/ui_remote.png) | ![Signals Tab](docs/images/ui_signals.png) |

| Settings Tab | System Tab |
| :---: | :---: |
| ![Settings Tab](docs/images/ui_settings.png) | ![System Tab](docs/images/ui_system.png) |

*Zero external CDN dependencies — loads cleanly offline in SoftAP or home LAN mode, and auto-switches to `DEMO` (`localStorage`) when opened directly from disk.*

---

## Key Features

- **Remote-First 4-Tab UI (`data/index.html`):**
  - **`Remote`:** Crisp inline SVG icons, `Power`, `Input`, `Mute`, `VOL`/`CH` rockers, D-Pad + `OK`, `Back`/`Home`/`Menu`/`Info`/`Exit`, toggleable Color Row (`Red`/`Green`/`Yellow`/`Blue`), 2 optional custom buttons, auto-rendered custom signals, and collapsible `0–9` numpad (state persisted).
  - **`Signals`:** Slot-first IR capture with plain-English `CLEAN` / `NEC RECOVERED` / `RAW / NOISY` badges, `Test Send` before saving, search, **Edit modal** (rename, slot, repeat count), **Re-capture**, and **Delete**.
  - **`Settings`:** **Quick-Learn Wizard**, Base Theme (`Charcoal Dark`, `OLED Black`, `Steel Slate`), **per-device accent colors**, optional button toggles, **WS2812 Status LED** settings, **Wi-Fi Setup (`AP ↔ STA`)**, and **Devices & Backup** (`Export` / `Import JSON`).
  - **`System`:** Live IP, RSSI, heap, uptime, LittleFS bar, reset reason, OTA status, UDP port, ring-buffer ESP logs, Trigger API cheat sheet, and remote reboot.
- **TSOP1730-Proof NEC Recovery (`src/ir_handler.cpp`):** Ignores repeat frames and recovers valid 32-bit NEC codes using `mark + space` bit periods (even when a 30 kHz receiver stretches pulses from a 38 kHz remote).
- **Fast RAM-Cached Storage (`src/storage.cpp`):** Loads `/devices.json` into RAM once at boot and persists atomically (`/devices.tmp` → `/devices.json`), reducing `POST /api/send` latency from **~490 ms down to ~157 ms**.
- **Wireless OTA (`ArduinoOTA`):** Update firmware and LittleFS UI wirelessly over Wi-Fi at `ir.local`.
- **UDP Broadcast Discovery (Port `4210`):** Answers `DISCOVER_IR_REMOTE` probes and broadcasts a JSON beacon every 30 s.
- **Non-Blocking WS2812 Status LED (`GPIO 13`):** Enable/disable, brightness (`5–255`), and `breath` / `steady` animation persisted in NVS.

---

## Hardware & Wiring

### Pinout (`esp32dev` / WROOM-32 / ESP32-D0WD-V3)

| Signal | ESP32 Pin | Notes |
|---|---|---|
| `IR_RX_PIN` | **GPIO 15** | Demodulated IR receiver `OUT` (active-LOW). Power `TSOP38238`/`VS1838B` from **3.3 V**. For **5 V `TSOP1730`**, use a voltage divider (`10 kΩ` / `20 kΩ`) on `OUT`. |
| `IR_TX_PIN` | **GPIO 4** | Drive 940 nm IR LED(s) from **5 V** via MOSFET/NPN — never drive high-power IR LEDs directly from GPIO. |
| `STATUS_LED_PIN` | **GPIO 13** | Optional WS2812 / NeoPixel `DIN` via `330 Ω` resistor. |

### Option A — Compact 2-LED Blaster (`BS170` MOSFET on 5 V)
*BS170 TO-92 pinout (flat face toward you, legs down): **`1 = D`, `2 = G`, `3 = S`**.*

![BS170 2-LED Wiring Diagram](docs/images/wiring_mosfet_2led.png)

```text
5V ──[ 12 Ω ]──► IR LED 1 (+)──► IR LED 2 (−) ──► BS170 Drain (Pin 1)
5V ──[ + 470 µF cap − ]──► GND
GPIO 4 ──[ 100 Ω ]──┬──► BS170 Gate (Pin 2)
                    └──[ 10 kΩ ]──► GND
BS170 Source (Pin 3) ──► GND (common with ESP32 GND)
```

### Option B — Full 8 m × 6 m Room Blaster (6× `TSAL6200` on 5 V)
Use a logic-level N-MOSFET (`IRLZ44N` / `AO3400`) or NPN (`BC337` / `S8050` / `2N2222A`) driving **3 parallel strings** of `[12 Ω] -> LED1 -> LED2` fanned at **−35° / 0° / +35°**, with a **470–1000 µF** capacitor across `5 V` and `GND` (~500 mA pulsed peak).

![6-LED High-Power 5V IR Blaster Schematic](docs/images/schematic_6led_5v.jpg)

| 8 m × 6 m Room Coverage | Enclosure Concept Mockup |
| :---: | :---: |
| ![8m x 6m Room Coverage Floor Plan](docs/images/room_coverage_8x6m.jpg) | ![3D Enclosure Concept Mockup](docs/images/enclosure_mockup.jpg) |

### WS2812 Status LED Colors (`GPIO 13`)

| State | Color | Behavior |
|---|---|---|
| STA Connected | Green | Breath or steady (setting) |
| STA Lost / Reconnecting | Red | Fast pulse |
| SoftAP Mode | Blue | Breath or steady (setting) |
| IR Capturing (Listening) | Amber | Fast pulse |
| IR Transmitting (TX) | Cyan / White | ~120 ms flash |
| OTA Updating | Purple | Steady solid (zero RMT noise during flash writes) |

---

## Build & Flash

### First Flash (USB)
```powershell
pio run -e esp32dev -t upload --upload-port COM5
pio run -e esp32dev -t uploadfs --upload-port COM5
```

*Optional:* copy [`src/secrets.h.example`](src/secrets.h.example) to `src/secrets.h` for compile-time fallback credentials, or configure Wi-Fi directly from the web UI (**Settings → Wi-Fi Setup**, stored in NVS).

### Wireless OTA Updates
```powershell
# Recommended: rock-solid HTTP OTA (works reliably through Windows Firewall)
curl -F "firmware=@.pio/build/esp32dev/firmware.bin" http://ir.local/api/update

# Alternative: ArduinoOTA (firmware only — preserves saved devices, Wi-Fi, and LED settings)
pio run -e esp32dev -t upload --upload-port ir.local

# Web UI (LittleFS) — export backup first!
curl -o devices-backup.json http://ir.local/api/export
pio run -e esp32dev -t uploadfs --upload-port ir.local
curl -X POST http://ir.local/api/import -H "Content-Type: application/json" --data-binary @devices-backup.json
```

> **Flash Partition Persistence:** Wi-Fi credentials and WS2812 LED settings live in **NVS (`Preferences`)**, so neither `upload` nor `uploadfs` erases them.

---

## REST API & Automation

| Method | Endpoint | Purpose |
|---|---|---|
| `GET` | `/api/status` | Health, IP, RSSI, mDNS, heap, `min_free_heap_bytes`, `last_send_ms`, `max_send_ms`, LittleFS, reset reason, OTA status |
| `GET / POST / DELETE` | `/api/diag` | Read/toggle/clear NVS-controlled persistent `/diag.log` (4 KB cap) |
| `GET` | `/api/logs` | Recent in-RAM ring-buffer events (last 16 logs) |
| `POST` | `/api/update` | Wireless HTTP firmware OTA upload (`multipart/form-data`, `firmware.bin`) |
| `POST` | `/api/reboot` | Remote restart |
| `GET / POST` | `/api/led` | Read or update WS2812 LED (`enabled`, `brightness`, `style`) |
| `GET / POST / DELETE` | `/api/devices` | Multi-device CRUD |
| `POST / PATCH / DELETE` | `/api/signals` | Save, edit (name/slot/repeat), or delete signals |
| `POST` | `/api/capture` | Capture next IR frame (`{ "timeoutMs": 6000 }`) |
| `POST` | `/api/send` | Transmit by `{ "deviceId", "id" }` (RAM-cached) |
| `POST` | `/api/send-raw` | Test-fire an unsaved frame |
| `GET / POST` | `/api/trigger` | External trigger by role/name/id (`?button=power&device=dev-tv&repeat=1`) |
| `GET / POST` | `/api/export` · `/api/import` | Download or restore `devices.json` backup |
| `GET / POST / DELETE` | `/api/wifi/scan` · `/api/wifi` | Scan networks, save STA credentials to NVS, or reset to SoftAP |

### Quick Examples
```powershell
# curl / PowerShell
curl "http://ir.local/api/trigger?button=power"
Invoke-RestMethod "http://ir.local/api/trigger?device=dev-tv&button=vol_up&repeat=1"
```

```python
# UDP auto-discovery (port 4210)
import socket, json
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
s.settimeout(2.5)
s.sendto(b"DISCOVER_IR_REMOTE", ("255.255.255.255", 4210))
print(json.loads(s.recvfrom(512)[0].decode()))
```

```yaml
# Home Assistant (configuration.yaml)
rest_command:
  tv_power:
    url: "http://ir.local/api/trigger?device=dev-tv&button=power"
    method: GET
```

---

## Repository Structure

| Path | Description |
|---|---|
| `src/config.h` | Board-aware pins (`IR_RX_PIN`, `IR_TX_PIN`, `STATUS_LED_PIN`), mDNS (`ir`), UDP port (`4210`) |
| `src/main.cpp` | Boot sequence, NVS Wi-Fi STA/AP manager, mDNS, `ArduinoOTA`, UDP discovery |
| `src/storage.h/.cpp` | LittleFS persistence with atomic writes and RAM cache |
| `src/ir_handler.h/.cpp` | `IRremoteESP8266` wrapper with repeat filtering & NEC bit-period recovery |
| `src/status_led.h/.cpp` | Non-blocking WS2812 status LED controller (`rgbLedWrite`) with NVS settings |
| `src/diag_log.h/.cpp` | NVS-toggleable persistent `/diag.log` (4 KB cap) + send duration metrics |
| `src/web_server.h/.cpp` | HTTP static file server, REST API, HTTP OTA (`/api/update`), ring-buffer logs |
| `src/secrets.h.example` | Optional compile-time Wi-Fi fallback template |
| `data/index.html` | Self-contained 4-tab web interface |
| `data/devices.example.json` | Example multi-device JSON schema |
| `docs/ESP32_IR_Remote_Reference_Guide.pdf` | Full printable reference guide |
| `docs/HARDWARE_TEST_GUIDE.md` | Hardware identification & bench testing guide |
| `docs/images/` | Web UI screenshots used in this README |
| `test_hardware/ir_rx_tx_probe/main.cpp` | Standalone Serial IR RX/TX test sketch |
| `CREDITS.md` | Third-party library notices & acknowledgments |
| `LICENSE` | MIT License |

---

## Roadmap

- Browser-based Web OTA `.bin` uploader inside the `System` tab (`Update.h`)
- Replace deprecated `neopixelWrite()` with `rgbLedWrite()` on `arduino-esp32` v4+
- Optional AC climate widget & IR macro sequences (`Power + Wait + HDMI 1`)
- Persist per-device accent colors and optional button visibility inside `/devices.json`

---

## Credits & License

Built with [`IRremoteESP8266`](https://github.com/crankyoldgit/IRremoteESP8266) (LGPL-2.1), [`ArduinoJson`](https://github.com/bblanchon/ArduinoJson) (MIT), and [`arduino-esp32`](https://github.com/espressif/arduino-esp32) (LGPL-2.1). See [`CREDITS.md`](CREDITS.md) for full attribution and conceptual references.

This project's source code is licensed under the **[MIT License](LICENSE)**.
