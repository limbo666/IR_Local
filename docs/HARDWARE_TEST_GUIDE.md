# Hardware Identification & Bench Test Guide

Use this checklist **at your desk** before writing or flashing the full web application. Confirming the exact board, IR sensor, and IR emitter up front prevents frying parts or chasing software bugs that are really wiring bugs.

---

## 1. Identify Your ESP32 Board ("ESP Nano"?)

Look at the PCB silkscreen and chip markings:

| Likely Board | Chip | USB Connector | PlatformIO `env` | Notes on Pin Labels |
|---|---|---|---|---|
| **Arduino Nano ESP32** | ESP32-S3 | USB-C | `arduino_nano_esp32` | Silkscreen says `D2..D13`, `A0..A7` — **different** from raw ESP32 GPIO numbers! Double-tap `RST` to enter DFU/bootloader if Windows doesn't see a COM port. |
| **ESP32 DevKit v1 (30/38-pin)** | ESP32-WROOM-32 | Micro-USB or USB-C | `esp32dev` | Classic board from the original `.txt` plan (`GPIO 15` RX, `GPIO 4` TX). |
| **ESP32-C3 SuperMini / Nano** | ESP32-C3 | USB-C | `esp32-c3-devkitm-1` | Fewer pins; avoid strapping pins (`GPIO 2, 8, 9`). Good defaults: `GPIO 4` RX, `GPIO 5` TX. |
| **ESP32-S3 SuperMini / Zero** | ESP32-S3 | USB-C | Create `esp32-s3-devkitc-1` env | Native USB (`ARDUINO_USB_CDC_ON_BOOT=1`). |

> **USB Cable Check:** If Windows does **not** detect any COM port or USB device when plugged in, try a known **data** USB cable and plug directly into a PC port (not a hub). Many USB cables are charge-only.

---

## 2. Identify Your IR Receiver Sensor

Common 3-pin IR receiver modules look similar, **but their pinouts are NOT always the same!** Always verify the exact part number or PCB labels before applying power — reversing `VCC` and `GND` can burn out a bare TSOP/VS1838B sensor in seconds.

| Part / Module | Carrier | Typical Pinout (facing the dome/bulb, legs down) | Power | Notes |
|---|---|---|---|---|
| **TSOP38238 / TSOP4838** (bare 3-pin) | 38 kHz | **Check datasheet!** Often: `1=OUT`, `2=GND`, `3=VCC` | 3.3 V (2.5–5.5 V) | Best sensitivity & ambient light rejection. Add 100 nF cap between VCC & GND. |
| **VS1838B / HX1838** (bare 3-pin, metal cage) | 38 kHz | Typically: `1=OUT`, `2=GND`, `3=VCC` *(verify your markings!)* | 3.3 V (2.7–5.5 V) | Very common in Arduino starter kits; works well for capture at 0.5–3 m. |
| **KY-022 Module** (small PCB with 3 pins) | 38 kHz | Usually labeled on PCB: `S` (Signal/OUT), `+` (VCC), `-` (GND) | 3.3 V | Easiest for breadboarding; already has a small indicator LED on the board. |
| **Photodiode / Phototransistor** (2-pin, looks like clear/black LED) | Unmodulated | Anode / Cathode | — | **Not recommended** for capturing TV remotes (no 38 kHz demodulator). Check if you have a 3-pin receiver instead. |

**Key fact:** Standard demodulated IR receivers (TSOP / VS1838B / KY-022) output **active-LOW** pulses. When idle, `OUT` sits at `3.3 V`. When hit with 38 kHz IR pulses, it pulls `OUT` briefly to `0 V`.

---

## 3. Identify Your IR Emitter (LED) & Driver

| Part | Appearance | How to Tell / Notes |
|---|---|---|
| **940 nm IR LED** (bare 2-pin) | Clear or dark-blue/purple tinted 5 mm LED | **Longer leg = Anode (+)**, **shorter leg / flat edge = Cathode (−)**. Invisible to human eyes, but **shows up as a faint purple/white glow on most phone cameras** (rear camera often has a stronger IR filter — try the front/selfie camera!). |
| **KY-005 Module** (3-pin PCB) | Clear LED on a small board labeled `S`, `+`, `-` | Usually has **no transistor amplifier** — works at short range (1–2 m) but may be weak across a living room without adding a transistor stage. |
| **NPN Transistor** | 3-pin plastic TO-92 (`2N2222`, `BC337`, `S8050`, `SS8050`, `2N3904`) | Required to safely drive the IR LED at 100–200 mA pulsed from `5 V` without overloading an ESP32 GPIO (~12–20 mA safe limit). |
| **Logic-Level N-MOSFET** | e.g., `2N7000`, `AO3400`, `IRLZ44N` | Alternative to NPN transistor. |

> **Wait — how do I check if my bare clear LED is an IR LED?**  
> Connect it briefly via a **330 Ω – 1 kΩ** resistor between `3.3 V` and `GND` (longer leg to `+`). If you see **no visible light** with your eyes, point your **phone selfie camera** directly at the tip — a faint purple/magenta dot confirms it's emitting IR.

---

## 4. Safe Recommended Wiring

### A. IR Receiver (3.3 V Logic)
```text
ESP32 3.3V     ---> IR Receiver VCC  (optional: 100 nF cap between VCC and GND)
ESP32 GND      ---> IR Receiver GND
ESP32 IR_RX_PIN ---> IR Receiver OUT / S
```
*(Do **NOT** power the IR receiver from `5 V` unless you also level-shift `OUT`, because ESP32 GPIOs are **3.3 V only**.)*

### B. IR Transmitter — Full Living-Room Range (Transistor Driver)
```text
ESP32 5V (VBUS/VIN) ---> 22 Ω resistor ---> IR LED Anode (+, long leg)
IR LED Cathode (−, short/flat) ----------> NPN Collector (C)
ESP32 IR_TX_PIN ------> 1 kΩ resistor ---> NPN Base (B)
NPN Emitter (E) -------------------------> ESP32 GND
```
*(Optional stability upgrade: place a `100 µF – 470 µF` electrolytic capacitor across `5 V` and `GND` near the LED stage to prevent Wi-Fi brownouts during high-current IR bursts.)*

### C. IR Transmitter — Temporary Desk Smoke Test ONLY (No Transistor Yet)
If you don't have a transistor yet and just want to test within **10–30 cm** of the TV or phone camera:
```text
ESP32 IR_TX_PIN ---> 220 Ω–330 Ω resistor ---> IR LED Anode (+)
IR LED Cathode (−) -------------------------> ESP32 GND
```
*(Safe for the GPIO pin because current stays < 10 mA, but range will be very short — upgrade to the transistor driver for real living-room use.)*

---

## 5. Step-by-Step Bench Test Checklist (`test_hardware/ir_rx_tx_probe`)

1. **Install/check PlatformIO** (if not installed):
   ```powershell
   pip install platformio
   pio device list
   ```
2. **Match your board & pins:**
   - Check the board env in [`platformio.ini`](../platformio.ini).
   - Check `IR_RX_PIN` and `IR_TX_PIN` in [`src/config.h`](../src/config.h).
3. **Build, flash, and monitor the probe sketch:**
   ```powershell
   # Example for WROOM-32 DevKit v1:
   pio run -e hw_probe_esp32dev -t upload && pio device monitor -b 115200

   # Example for Arduino Nano ESP32:
   pio run -e hw_probe_nano_esp32 -t upload && pio device monitor -b 115200

   # Example for ESP32-C3:
   pio run -e hw_probe_c3 -t upload && pio device monitor -b 115200
   ```
4. **Test IR RX (Capture):**
   - Point your physical TV remote at the receiver (0.3–1 m away).
   - Press `Power`, `Vol+`, `Vol-`, `Mute`, `Ch+`, `Ch-`.
   - Confirm Serial Monitor prints decoded protocol (e.g., `NEC`, `SAMSUNG`, `SONY`, `LG`) + hex value + raw array length.
   - Save those outputs or note if your TV prints `UNKNOWN` (that's fine — we have `sendRaw` fallback!).
5. **Test IR TX (Replay):**
   - Type `r` in Serial Monitor (if implemented/enabled in probe) to replay the last captured signal back at your TV.
   - Point the IR LED at the TV and watch if it responds.
   - If the TV doesn't react: aim your phone's **front camera** at the IR LED while triggering a send to confirm it flashes purple/white.

---

## 6. Quick Troubleshooting

| Symptom | Likely Cause | Fix |
|---|---|---|
| No COM port on PC | Charge-only cable, hub issue, or Nano ESP32 not in bootloader | Swap USB cable, plug direct to PC, or double-tap `RST`. |
| Serial prints garbage / nothing | Wrong baud rate or missing `USB_CDC_ON_BOOT` | Use `115200` baud. For ESP32-S3/C3 native USB, verify `ARDUINO_USB_CDC_ON_BOOT=1`. |
| Receiver gets random noise constantly | Missing decoupling cap, bright sunlight/CFL/LED lamp, or loose wire | Add `100 nF` cap across VCC/GND, shade sensor from direct light, tighten jumper wires. |
| Receiver receives nothing | Wrong pinout (swapped VCC/GND/OUT) or wrong GPIO | Double-check datasheet/PCB labels and `IR_RX_PIN` in `src/config.h`. |
| IR LED doesn't glow on phone camera | Reversed polarity, wrong transistor pinout (E/B/C), or dead LED | Flip LED leg check; verify NPN pinout (`2N2222` vs `2N2222A` vs `BC337` differ!). |
| Phone camera sees IR flash, but TV ignores it | Weak current (missing transistor) or wrong protocol/repeat count | Use transistor driver on 5 V, test from < 1 m, try `sendRaw` or `repeat=1..2`. |
