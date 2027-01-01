# Diagram & Mockup Prompts for Nano Banana

Copy and paste any prompt below into **Nano Banana** to generate clean, accurate, publication-ready diagrams and hardware mockups for this repository (save generated PNGs into `docs/images/` and link them in `README.md`).

---

## 1. Breadboard Wiring Diagram — BS170 + 2× IR LEDs + TSOP + WS2812

> **Prompt:**
> Clean top-down Fritzing-style electronics breadboard wiring diagram on a white background, labeled clearly in crisp sans-serif text. Show an ESP32 DevKit v1 (30-pin WROOM-32, USB port at the bottom) connected to three stages:
> 1. **IR Receiver (left side):** A 3-pin demodulated IR receiver (`TSOP38238`, legs labeled `OUT`, `GND`, `VCC`) powered from ESP32 `3.3V` (red wire) and `GND` (black wire), with `OUT` connected by a blue wire to ESP32 `GPIO 15`. Include a small side callout note: `"TSOP1730 pinout differs: 1=GND, 2=Vs(5V), 3=OUT"`.
> 2. **2-LED IR Blaster Stage (top-right):** ESP32 `5V (VIN)` rail connected through a `12 Ω` resistor to the anode (`+`, long leg) of `IR LED 1 (940 nm)`, whose cathode (`-`) connects to the anode (`+`) of `IR LED 2 (940 nm)`, whose cathode (`-`) connects to **Pin 1 (Drain, `D`)** of a TO-92 **`BS170` N-channel MOSFET** (flat face shown toward viewer with exact leg labels `1=D`, `2=G`, `3=S`). ESP32 `GPIO 4` connects via a `100 Ω` resistor (orange wire) to **Pin 2 (Gate, `G`)**, with a `10 kΩ` pull-down resistor from `G` to `GND`. **Pin 3 (Source, `S`)** connects to `GND`. Include a `470 µF` electrolytic capacitor across `5V` and `GND` near the LEDs (mark `+` and `-` polarity).
> 3. **Status LED (bottom-right):** A single WS2812 / NeoPixel RGB LED powered by `5V` and `GND`, with its `DIN` pin connected via a `330 Ω` resistor (purple wire) to ESP32 `GPIO 13`.
> Color-code wires cleanly: red = 5V, orange = 3.3V, black = GND, blue = RX signal, green = TX gate drive, purple = WS2812 data. High contrast, razor-sharp technical illustration, zero misspelled text, landscape 16:9.

---

## 2. Clean Engineering Schematic — High-Power 6-LED Room Blaster (5 V)

> **Prompt:**
> Crisp IEEE/KiCad-style electrical schematic diagram on a pure white background with dark navy lines and clean vector-style typography. Title at top: `"ESP32 5V High-Power IR Blaster (8 m x 6 m Room Coverage)"`.
> - Horizontal `+5V (Wall Adapter, 1-2A)` rail across the top, horizontal `GND (Common)` rail across the bottom.
> - Left side: `470 µF - 1000 µF` polarized electrolytic capacitor connected between `+5V` and `GND`.
> - Center: Three identical parallel vertical LED branches dropping from `+5V`: each branch has a `12 Ω (0.5W)` resistor in series with two 940 nm IR LED symbols pointing downward (`IR LED 1 + 2` labeled `"Aim -35° Left"`, `IR LED 3 + 4` labeled `"Aim 0° Center"`, `IR LED 5 + 6` labeled `"Aim +35° Right"`). All three branch bottoms join together into a single bus feeding the **Drain (`D`)** of a logic-level N-MOSFET labeled `"IRLZ44N / AO3400"` (or NPN `"BC337 / 2N2222A"`). **Source (`S`)** connects to `GND`.
> - Control input from left: `"ESP32 GPIO 4"` -> `100 Ω` resistor -> MOSFET **Gate (`G`)**, with a `10 kΩ` pull-down resistor from `G` to `GND`.
> - Include a small boxed note at the bottom-right: `"~167 mA pulsed / string · ~500 mA total peak @ 38 kHz. Pulsed duty cycle only."`
> Technical CAD aesthetic, no clutter, no artistic shading, landscape 16:9.

---

## 3. Room Coverage Diagram — 8 m × 6 m Living Room Placement

> **Prompt:**
> Clean architectural top-down floor plan infographic of a modern `8 m x 6 m` living room on a soft light-gray background, minimal flat vector style. Label the room dimensions clearly (`8 m` horizontal, `6 m` vertical). Place a flat-screen TV on the right wall, a sofa facing it near the left wall, and a small wall-mounted `"ESP32 IR Blaster"` puck high in the top-left or opposite shelf emitting three overlapping translucent blue infrared cones (`-35°`, `0°`, `+35°`) showing wide beam coverage reaching the TV plus subtle dashed bounce lines off the white side walls and ceiling. Add a clean legend: `"Direct Line of Sight"`, `"Wall Reflection Bounce"`, `"Recommended Mounting Height: 1.8 - 2.2 m"`. Crisp modern product-manual style, landscape 16:9.

---

## 4. 3D Product Enclosure Mockup — Permanent Wall/Shelf IR Blaster

> **Prompt:**
> Photorealistic industrial design render of a sleek, compact, matte charcoal-black 3D-printed smart-home IR blaster enclosure sitting on a modern walnut wooden shelf, angled slightly toward the viewer. About the size of a small hockey puck or sleek wedge (`65 mm x 45 mm x 28 mm`). Front face features a dark glossy translucent smoked-acrylic IR window with three barely visible fanned 940 nm IR emitter domes behind it and a tiny circular smoked-lens IR receiver window. A subtle, soft emerald-green breathing ring glows from a recessed WS2812 status LED dot on the lower front edge (`STA Connected`). Rear edge shows a clean USB-C 5V power cable neatly plugged in. Soft diffused studio daylight, clean light-neutral background, minimal Apple/Ubiquiti hardware photography aesthetic, no text overlays, 16:9.

---

## 5. Multi-Device Hero Showcase — Phone + Laptop Web UI

> **Prompt:**
> Clean studio product mockup showing a dark-mode smartphone and a modern laptop side by side on a minimal slate desk. The smartphone displays a sleek dark-mode virtual TV remote control web app (`Power` red button, `Input`, `Mute`, `VOL`/`CH` rockers, circular D-Pad with blue glowing `OK` button, `Back`/`Home`/`Menu`/`Info`/`Exit`). The laptop displays a matching dark-mode web dashboard with a tab bar (`Remote`, `Signals`, `Settings`, `System`), signal list, Wi-Fi status, and device accent color swatches. Next to the laptop sits a tiny matte-black ESP32 IR blaster unit with a soft green LED indicator. Crisp modern tech blog hero banner aesthetic, 16:9.
