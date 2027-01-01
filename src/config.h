#pragma once

#include <Arduino.h>

// =============================================================================
// Board-Specific Hardware Pin Definitions
// =============================================================================
// Verify these pins against your physical wiring & docs/HARDWARE_TEST_GUIDE.md
// before uploading!
// =============================================================================

#if defined(BOARD_PROFILE_NANO_ESP32)
  #define BOARD_PROFILE_NAME "arduino_nano_esp32"
  // Confirm Arduino Nano ESP32 Dn vs raw GPIO mapping before wiring:
  // Using Arduino pin constants D2 / D3 is safest with the Arduino core.
  #ifndef IR_RX_PIN
    #define IR_RX_PIN D2   // TSOP38238 / VS1838B OUT (active-LOW)
  #endif
  #ifndef IR_TX_PIN
    #define IR_TX_PIN D3   // NPN transistor Base (via 1 kOhm resistor)
  #endif

#elif defined(BOARD_PROFILE_ESP32C3)
  #define BOARD_PROFILE_NAME "esp32-c3-devkitm-1"
  #ifndef IR_RX_PIN
    #define IR_RX_PIN 4    // Avoid strapping pins 2, 8, 9
  #endif
  #ifndef IR_TX_PIN
    #define IR_TX_PIN 5
  #endif

#else
  #define BOARD_PROFILE_NAME "esp32dev"
  #ifndef IR_RX_PIN
    #define IR_RX_PIN 15   // TSOP38238 OUT
  #endif
#ifndef IR_TX_PIN
  #define IR_TX_PIN 4    // NPN Base (via 1 kOhm resistor)
#endif
#ifndef STATUS_LED_PIN
  #define STATUS_LED_PIN 13 // Optional WS2812 / NeoPixel status LED (non-strapping)
#endif
#endif

// =============================================================================
// Network & mDNS Configuration
// =============================================================================
// Create src/secrets.h (git-ignored) to store your real home Wi-Fi credentials:
//   #pragma once
//   #define WIFI_STA_SSID     "YourHomeWiFi"
//   #define WIFI_STA_PASSWORD "YourPassword"
#if __has_include("secrets.h")
  #include "secrets.h"
#endif

#ifndef WIFI_STA_SSID
  #define WIFI_STA_SSID ""
#endif

#ifndef WIFI_STA_PASSWORD
  #define WIFI_STA_PASSWORD ""
#endif

constexpr uint32_t WIFI_STA_TIMEOUT_MS = 15000;
constexpr const char* WIFI_AP_SSID     = "ESP32_IR_Remote";
constexpr const char* WIFI_AP_PASS     = "12345678";
constexpr const char* MDNS_HOSTNAME    = "ir"; // -> http://ir.local/
constexpr uint16_t HTTP_SERVER_PORT    = 80;
constexpr uint16_t UDP_DISCOVERY_PORT  = 4210;
constexpr uint32_t UDP_ANNOUNCE_MS     = 30000;

// =============================================================================
// Storage & IR Engine Tuning
// =============================================================================
constexpr const char* DEVICES_FILE_PATH   = "/devices.json";
constexpr const char* DEVICES_TEMP_PATH   = "/devices.tmp";
constexpr const char* INDEX_HTML_PATH     = "/index.html";
constexpr const char* INDEX_HTML_GZ_PATH  = "/index.html.gz";

constexpr uint16_t IR_CAPTURE_BUFFER_SIZE = 1024;
constexpr uint8_t  IR_CAPTURE_TIMEOUT_MS  = 50;   // End-of-frame silence gap
constexpr uint32_t IR_API_WAIT_TIMEOUT_MS = 5000; // Default capture window
constexpr uint16_t IR_DEFAULT_FREQ_KHZ    = 38;
