# Credits & Third-Party Notices — IR_Local

**IR_Local** (ESP32 Wi-Fi IR Remote & Room Blaster) is licensed under the **MIT License** (see [`LICENSE`](LICENSE)).  
It builds on the following open-source libraries, frameworks, and community references.

## Core Libraries & Frameworks

| Component | Author / Maintainer | License | Usage in This Project |
|---|---|---|---|
| [IRremoteESP8266](https://github.com/crankyoldgit/IRremoteESP8266) | `crankyoldgit` & contributors | LGPL-2.1 | IR signal capture (`IRrecv`), protocol decoding, and transmit (`IRsend` / `sendRaw`). |
| [ArduinoJson](https://github.com/bblanchon/ArduinoJson) | Benoit Blanchon | MIT | Serialization and deserialization of `/devices.json`, REST API payloads, and UDP discovery beacons. |
| [arduino-esp32](https://github.com/espressif/arduino-esp32) | Espressif Systems | LGPL-2.1 | ESP32 Arduino core (`WiFi`, `WebServer`, `ESPmDNS`, `ArduinoOTA`, `LittleFS`, `Preferences`, `WiFiUDP`, RGB LED driver). |
| [PlatformIO](https://platformio.org/) | PlatformIO Labs | Apache-2.0 | Build system, library dependency management, LittleFS packaging, and USB/OTA flashing. |

> **Note on LGPL-2.1 Dependencies:**  
> This repository's own source code is released under the MIT License. When distributing compiled firmware binaries that link against LGPL-2.1 components (`IRremoteESP8266`, `arduino-esp32`), comply with LGPL-2.1 obligations (provide attribution, license notice, and access to corresponding source or object files so recipients can relink).

## Conceptual Inspiration

- **[Skca01/ESP32-Web-Based-IR-Remote-Control-Interface-Capture-Store-and-Send-IR-Signals](https://github.com/Skca01/ESP32-Web-Based-IR-Remote-Control-Interface-Capture-Store-and-Send-IR-Signals)**  
  Referenced conceptually during early planning for the general idea of capturing, storing, and replaying IR signals from an ESP32 web interface. This codebase was written from scratch using LittleFS (instead of legacy SPIFFS), an extensible multi-device JSON schema, a RAM signal cache, TSOP1730-tolerant NEC bit-period recovery, NVS-backed Wi-Fi & WS2812 LED controls, ArduinoOTA, UDP discovery, and a 4-tab remote-first UI.

## Hardware Documentation References

- **Vishay** datasheets for `TSOP17xx`, `TSOP382xx`, and `TSAL6200` / `TSAL6400` 940 nm IR emitters.
- **ON Semiconductor / Fairchild** datasheet for the `BS170` N-channel MOSFET (`TO-92`, `D-G-S` pinout).
- **Espressif Systems** ESP32 DevKit v1 / ESP32-D0WD-V3 technical reference.
