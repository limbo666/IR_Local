#include "status_led.h"
#include "config.h"

#include <Preferences.h>
#include <math.h>

namespace {

LedConfig gCfg;
LedState gState = LedState::ApMode;
uint32_t gTxFlashUntilMs = 0;
uint32_t gLastUpdateMs = 0;

void writeRgb(uint8_t r, uint8_t g, uint8_t b, float scale) {
  static uint8_t lastR = 255, lastG = 255, lastB = 255;
  static bool initialized = false;
  const uint8_t rs = static_cast<uint8_t>(r * scale);
  const uint8_t gs = static_cast<uint8_t>(g * scale);
  const uint8_t bs = static_cast<uint8_t>(b * scale);
  // Avoid hammering RMT/interrupts when the color hasn't changed (e.g., steady or off).
  if (initialized && rs == lastR && gs == lastG && bs == lastB) {
    return;
  }
  initialized = true;
  lastR = rs;
  lastG = gs;
  lastB = bs;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  rgbLedWrite(STATUS_LED_PIN, rs, gs, bs);
#else
  neopixelWrite(STATUS_LED_PIN, rs, gs, bs);
#endif
}

void baseColor(LedState st, uint8_t& r, uint8_t& g, uint8_t& b) {
  switch (st) {
    case LedState::StaConnected: r = 0;   g = 220; b = 60;  break; // Green
    case LedState::StaLost:      r = 255; g = 25;  b = 15;  break; // Red
    case LedState::ApMode:       r = 30;  g = 110; b = 255; break; // Blue
    case LedState::Capturing:    r = 255; g = 180; b = 0;   break; // Amber
    case LedState::OtaUpdating:  r = 180; g = 40;  b = 255; break; // Purple
  }
}

void loadConfig() {
  Preferences prefs;
  if (prefs.begin("led", true)) {
    gCfg.enabled = prefs.getBool("en", true);
    gCfg.brightness = prefs.getUChar("bri", 64);
    gCfg.style = prefs.getString("sty", "breath");
    prefs.end();
  }
  if (gCfg.brightness < 5) gCfg.brightness = 5;
  if (gCfg.style != "steady" && gCfg.style != "breath") gCfg.style = "breath";
}

} // namespace

namespace StatusLed {

void begin() {
  loadConfig();
  pinMode(STATUS_LED_PIN, OUTPUT);
  if (!gCfg.enabled) {
    writeRgb(0, 0, 0, 0.0f);
  }
  Serial.printf("[LED] WS2812 on GPIO%d (enabled=%s, bri=%u, style=%s)\n",
                STATUS_LED_PIN,
                gCfg.enabled ? "true" : "false",
                gCfg.brightness,
                gCfg.style.c_str());
}

void setState(LedState state) {
  gState = state;
}

void flashTx() {
  gTxFlashUntilMs = millis() + 180;
}

LedConfig getConfig() {
  return gCfg;
}

bool setConfig(bool enabled, uint8_t brightness, const String& style) {
  if (brightness < 5) brightness = 5;
  String normalizedStyle = (style == "steady") ? "steady" : "breath";

  Preferences prefs;
  if (!prefs.begin("led", false)) {
    return false;
  }
  prefs.putBool("en", enabled);
  prefs.putUChar("bri", brightness);
  prefs.putString("sty", normalizedStyle);
  prefs.end();

  gCfg.enabled = enabled;
  gCfg.brightness = brightness;
  gCfg.style = normalizedStyle;

  if (!gCfg.enabled) {
    writeRgb(0, 0, 0, 0.0f);
  }
  return true;
}

void loop() {
  const uint32_t now = millis();
  if (now - gLastUpdateMs < 50) { // ~20 Hz max refresh — gentler on RMT & Wi-Fi
    return;
  }
  gLastUpdateMs = now;

  if (!gCfg.enabled) {
    return;
  }

  const float maxScale = static_cast<float>(gCfg.brightness) / 255.0f;

  if (static_cast<int32_t>(gTxFlashUntilMs - now) > 0) {
    writeRgb(120, 240, 255, maxScale);
    return;
  }

  uint8_t r = 0, g = 0, b = 0;
  baseColor(gState, r, g, b);

  const bool forcePulse = (gState == LedState::StaLost ||
                           gState == LedState::Capturing);

  // During OTA, hold steady solid Purple (written ONCE — zero RMT/interrupt noise during flash writes).
  if (gState == LedState::OtaUpdating) {
    writeRgb(r, g, b, maxScale);
    return;
  }

  if (gCfg.style == "steady" && !forcePulse) {
    writeRgb(r, g, b, maxScale);
    return;
  }

  const float periodMs = forcePulse ? 900.0f : 3200.0f;
  const float phase = (static_cast<float>(now % static_cast<uint32_t>(periodMs)) / periodMs) * 2.0f * PI;
  const float wave = 0.15f + 0.85f * (0.5f + 0.5f * sinf(phase - PI * 0.5f));
  writeRgb(r, g, b, maxScale * wave);
}

} // namespace StatusLed
