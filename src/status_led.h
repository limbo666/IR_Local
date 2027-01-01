#pragma once

#include <Arduino.h>

enum class LedState : uint8_t {
  StaConnected,
  StaLost,
  ApMode,
  Capturing,
  OtaUpdating
};

struct LedConfig {
  bool enabled = true;
  uint8_t brightness = 64; // 5..255
  String style = "breath"; // "breath" or "steady"
};

// Non-blocking WS2812 / NeoPixel status LED using ESP32 built-in neopixelWrite().
namespace StatusLed {

void begin();
void loop();

void setState(LedState state);
void flashTx(); // Brief cyan/white TX pulse (~120 ms, non-blocking)

LedConfig getConfig();
bool setConfig(bool enabled, uint8_t brightness, const String& style);

} // namespace StatusLed
