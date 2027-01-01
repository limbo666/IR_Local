// =============================================================================
// Standalone Hardware Bench Probe — IR Receiver (RX) & Transmitter (TX)
// =============================================================================
// Purpose: Verify your exact board, IR sensor, and IR LED wiring over Serial
//          BEFORE building or flashing the full web application.
//
// Usage:
//   pio run -e hw_probe_esp32dev -t upload && pio device monitor -b 115200
//   (or hw_probe_nano_esp32 / hw_probe_c3 — see platformio.ini)
//
// Commands in Serial Monitor (115200 baud):
//   - Press any button on your TV remote -> prints protocol, hex, bits & raw!
//   - Send 'r' -> replays the last captured signal (protocol or raw fallback).
//   - Send 'w' -> replays the last captured signal using raw timings ONLY.
//   - Send 'p' -> sends a continuous 200ms 38kHz test pulse (visible on phone selfie camera).
// =============================================================================

#include <Arduino.h>
#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>
#include <vector>

#include "../../src/config.h"

static IRrecv irRecv(IR_RX_PIN, IR_CAPTURE_BUFFER_SIZE, IR_CAPTURE_TIMEOUT_MS, true);
static IRsend irSend(IR_TX_PIN);
static decode_results results;

static bool hasLast = false;
static decode_type_t lastType = decode_type_t::UNKNOWN;
static uint64_t lastValue = 0;
static uint16_t lastBits = 0;
static std::vector<uint16_t> lastRaw;

static void replayLast(bool forceRaw) {
  if (!hasLast) {
    Serial.println("[TX] Nothing captured yet. Point your TV remote at the sensor first.");
    return;
  }

  irRecv.disableIRIn();
  bool sent = false;

  if (!forceRaw && lastType != decode_type_t::UNKNOWN) {
    Serial.printf("[TX] Sending %s 0x%llX (%u-bit)...\n",
                  typeToString(lastType).c_str(),
                  static_cast<unsigned long long>(lastValue),
                  lastBits);
    sent = irSend.send(lastType, lastValue, lastBits);
  }

  if (!sent && !lastRaw.empty()) {
    Serial.printf("[TX] Sending RAW (%u entries @ %u kHz)...\n",
                  static_cast<unsigned>(lastRaw.size()),
                  IR_DEFAULT_FREQ_KHZ);
    irSend.sendRaw(lastRaw.data(), lastRaw.size(), IR_DEFAULT_FREQ_KHZ);
  }

  irRecv.enableIRIn();
  Serial.println("[TX] Done.");
}

static void sendCameraTestPulse() {
  Serial.println("[TX] Sending 38 kHz camera-test pulse burst (check IR LED with phone selfie camera)...");
  irRecv.disableIRIn();
  for (int i = 0; i < 6; i++) {
    irSend.mark(40000);  // 40 ms ON
    irSend.space(40000); // 40 ms OFF
  }
  irSend.space(0);
  irRecv.enableIRIn();
  Serial.println("[TX] Test burst done.");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("===================================================");
  Serial.println("  ESP32 IR Hardware Bench Probe");
  Serial.printf("  Board profile : %s\n", BOARD_PROFILE_NAME);
  Serial.printf("  IR_RX_PIN     : %d\n", IR_RX_PIN);
  Serial.printf("  IR_TX_PIN     : %d\n", IR_TX_PIN);
  Serial.println("---------------------------------------------------");
  Serial.println("  Point a TV remote at the sensor and press a key.");
  Serial.println("  Serial commands:");
  Serial.println("    r = replay last captured signal");
  Serial.println("    w = replay last captured signal as RAW");
  Serial.println("    p = 38kHz camera visibility test pulse");
  Serial.println("===================================================");

  irRecv.enableIRIn();
  irSend.begin();
}

void loop() {
  if (irRecv.decode(&results)) {
    // Ignore NEC/standard repeat frames (0xFFFFFFFF / 0-bit) when holding a button.
    if (results.repeat || results.bits == 0 || results.value == kRepeat) {
      Serial.println("[RX] (ignored repeat frame)");
      irRecv.resume();
      return;
    }

    lastType = results.decode_type;
    lastValue = results.value;
    lastBits = results.bits;
    lastRaw.clear();
    uint16_t glitchCount = 0;
    for (uint16_t i = 1; i < results.rawlen; i++) {
      const uint16_t us = results.rawbuf[i] * kRawTick;
      lastRaw.push_back(us);
      if (us < 280) {
        glitchCount++;
      }
    }
    hasLast = true;

    String hexStr = resultToHexidecimal(&results);
    if (!hexStr.startsWith("0x") && !hexStr.startsWith("0X")) {
      hexStr = "0x" + hexStr;
    }

    Serial.println();
    Serial.printf("[RX] Protocol : %s\n", typeToString(lastType).c_str());
    Serial.printf("[RX] Hex      : %s (%u-bit)\n", hexStr.c_str(), lastBits);
    Serial.printf("[RX] Raw len  : %u\n", static_cast<unsigned>(lastRaw.size()));
    if (lastType == decode_type_t::UNKNOWN || glitchCount > 0) {
      Serial.printf("[RX] Quality  : NOISY (%u short glitch pulse(s) <280us) — try 50-100cm or slight angle\n", glitchCount);
    } else {
      Serial.println("[RX] Quality  : CLEAN!");
    }
    Serial.print("[RX] Raw (us) : [");
    for (size_t i = 0; i < lastRaw.size(); i++) {
      Serial.print(lastRaw[i]);
      if (i + 1 < lastRaw.size()) Serial.print(", ");
    }
    Serial.println("]");
    Serial.println("[RX] Tip: Press 'r' + Enter to test replaying this back at your TV.");

    irRecv.resume();
  }

  if (Serial.available()) {
    const char c = static_cast<char>(Serial.read());
    if (c == 'r' || c == 'R') {
      replayLast(false);
    } else if (c == 'w' || c == 'W') {
      replayLast(true);
    } else if (c == 'p' || c == 'P') {
      sendCameraTestPulse();
    }
  }
}
