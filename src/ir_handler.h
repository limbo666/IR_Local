#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

struct IrSignalFrame {
  String protocol = "UNKNOWN";
  String hex      = "0x0";
  uint16_t bits   = 0;
  uint16_t freqKhz = 38;
  uint16_t repeat = 0;
  bool recovered  = false; // True when recovered via bit-period NEC decoder (e.g., TSOP1730)
  uint16_t glitchCount = 0;
  std::vector<uint16_t> raw;
};

// Capture and transmit wrappers built on IRremoteESP8266.
// Includes repeat-frame filtering and TSOP1730-tolerant NEC bit-period recovery.
namespace IrHandler {

void begin();

// Call in main loop() to keep capture state machine responsive.
void loop();

// Blocking-with-yield capture helper for POST /api/capture.
// Ignores repeat frames and recovers distorted 32-bit NEC frames when valid.
bool capture(uint32_t timeoutMs, IrSignalFrame& outFrame);

// Transmits a signal using protocol-aware IRsend when supported,
// falling back automatically to sendRaw() for UNKNOWN/proprietary frames.
// outMode receives "protocol" or "raw".
bool send(const IrSignalFrame& frame, String& outMode);

// Serializes an IrSignalFrame into a JSON object.
void frameToJson(const IrSignalFrame& frame, JsonObject obj);

// Parses a JSON object into an IrSignalFrame.
bool jsonToFrame(JsonObjectConst obj, IrSignalFrame& outFrame);

const char* captureStateString();

} // namespace IrHandler
