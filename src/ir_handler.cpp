#include "ir_handler.h"
#include "config.h"

#include <IRrecv.h>
#include <IRsend.h>
#include <IRutils.h>
#include <esp_task_wdt.h>

namespace {
IRrecv irRecv(IR_RX_PIN, IR_CAPTURE_BUFFER_SIZE, IR_CAPTURE_TIMEOUT_MS, true);
IRsend irSend(IR_TX_PIN);
decode_results results;
const char* currentState = "idle";

String normalizeHex(String hex) {
  hex.trim();
  if (hex.startsWith("0x") || hex.startsWith("0X")) {
    hex = hex.substring(2);
  }
  hex.toUpperCase();
  if (hex.length() == 0) {
    hex = "0";
  }
  return "0x" + hex;
}

// Recovers 32-bit NEC frames when a carrier-mismatched receiver (e.g., TSOP1730
// receiving a 38 kHz LG TV remote) stretches marks and shrinks spaces by the
// same amount while preserving each bit's total period (mark + space):
//   - Leader pair: ~9000 + ~4500 = ~13500 us
//   - Bit '0'    : ~560  + ~560  = ~1120  us
//   - Bit '1'    : ~560  + ~1690 = ~2250  us
// Promotes ONLY when the NEC inverse-command checksum (cmd ^ ~cmd == 0xFF) holds.
bool tryRecoverNecByPeriod(const std::vector<uint16_t>& raw, uint32_t& outCode) {
  // Valid 32-bit NEC frames are 67 entries (no repeat trailer) or 71 (with repeat).
  // Reject longer glitch-split frames (e.g., 73+) to avoid false decodes.
  if (raw.size() < 66 || raw.size() > 72) {
    return false;
  }

  const uint32_t leaderPeriod = static_cast<uint32_t>(raw[0]) + raw[1];
  if (leaderPeriod < 11500 || leaderPeriod > 15500) {
    return false;
  }

  uint32_t code = 0;
  for (size_t i = 2; i < 66; i += 2) {
    const uint32_t bitPeriod = static_cast<uint32_t>(raw[i]) + raw[i + 1];
    if (bitPeriod < 700 || bitPeriod > 3000) {
      return false;
    }
    code = (code << 1) | (bitPeriod >= 1680 ? 1u : 0u);
  }

  const uint8_t cmd    = static_cast<uint8_t>((code >> 8) & 0xFF);
  const uint8_t invCmd = static_cast<uint8_t>(code & 0xFF);
  if ((cmd ^ invCmd) != 0xFF) {
    return false;
  }

  outCode = code;
  return true;
}

} // namespace

namespace IrHandler {

void begin() {
  irRecv.enableIRIn();
  irSend.begin();
  Serial.printf("[IR] Initialized RX=GPIO%d, TX=GPIO%d (NEC recovery enabled)\n",
                IR_RX_PIN, IR_TX_PIN);
}

void loop() {
  // Reserved for optional non-blocking capture state machine.
}

bool capture(uint32_t timeoutMs, IrSignalFrame& outFrame) {
  currentState = "listening";
  irRecv.resume();

  const uint32_t start = millis();
  while (millis() - start < timeoutMs) {
    esp_task_wdt_reset();
    if (irRecv.decode(&results)) {
      // Ignore NEC/standard repeat frames (0xFFFFFFFF / 0-bit) when a key is held.
      if (results.repeat || results.bits == 0 || results.value == kRepeat) {
        irRecv.resume();
        delay(5);
        continue;
      }

      outFrame.protocol = typeToString(results.decode_type);
      outFrame.hex = normalizeHex(resultToHexidecimal(&results));
      outFrame.bits = results.bits;
      outFrame.freqKhz = IR_DEFAULT_FREQ_KHZ;
      outFrame.repeat = 0;
      outFrame.recovered = false;
      outFrame.glitchCount = 0;

      outFrame.raw.clear();
      // Index 0 is the inter-frame gap; start at 1 for raw mark/space timings.
      for (uint16_t i = 1; i < results.rawlen; i++) {
        const uint16_t us = results.rawbuf[i] * kRawTick;
        outFrame.raw.push_back(us);
        if (us < 280) {
          outFrame.glitchCount++;
        }
      }

      // If strict decode failed (e.g., TSOP1730 pulse stretching), attempt NEC period recovery.
      if (results.decode_type == decode_type_t::UNKNOWN) {
        uint32_t recoveredCode = 0;
        if (tryRecoverNecByPeriod(outFrame.raw, recoveredCode)) {
          char hexBuf[12];
          snprintf(hexBuf, sizeof(hexBuf), "0x%08lX", static_cast<unsigned long>(recoveredCode));
          outFrame.protocol = "NEC";
          outFrame.hex = hexBuf;
          outFrame.bits = 32;
          outFrame.recovered = true;
          Serial.printf("[IR] Recovered NEC code by bit-period: %s\n", hexBuf);
        }
      }

      irRecv.resume();
      currentState = "idle";
      return true;
    }
    delay(5); // Yield to Wi-Fi/RTOS task watchdog
  }

  currentState = "idle";
  return false;
}

bool send(const IrSignalFrame& frame, String& outMode) {
  // Temporarily disable receiver to avoid capturing our own echo.
  irRecv.disableIRIn();

  bool sent = false;
  const decode_type_t protocol = strToDecodeType(frame.protocol.c_str());

  if (protocol != decode_type_t::UNKNOWN && frame.hex.length() > 2) {
    const uint64_t code = strtoull(frame.hex.c_str(), nullptr, 16);
    if (irSend.send(protocol, code, frame.bits, frame.repeat)) {
      outMode = "protocol";
      sent = true;
    }
  }

  if (!sent && !frame.raw.empty()) {
    irSend.sendRaw(frame.raw.data(), frame.raw.size(), frame.freqKhz);
    outMode = "raw";
    sent = true;
  }

  irRecv.enableIRIn();
  return sent;
}

void frameToJson(const IrSignalFrame& frame, JsonObject obj) {
  obj["protocol"] = frame.protocol;
  obj["hex"] = frame.hex;
  obj["bits"] = frame.bits;
  obj["freqKhz"] = frame.freqKhz;
  obj["repeat"] = frame.repeat;
  obj["recovered"] = frame.recovered;
  obj["glitchCount"] = frame.glitchCount;
  obj["noisy"] = (frame.protocol == "UNKNOWN") || (frame.glitchCount > 0 && !frame.recovered);

  JsonArray rawArr = obj["raw"].to<JsonArray>();
  for (uint16_t t : frame.raw) {
    rawArr.add(t);
  }
}

bool jsonToFrame(JsonObjectConst obj, IrSignalFrame& outFrame) {
  outFrame.protocol = obj["protocol"] | "UNKNOWN";
  outFrame.hex      = normalizeHex(obj["hex"] | "0x0");
  outFrame.bits     = obj["bits"]     | 0;
  outFrame.freqKhz  = obj["freqKhz"]  | IR_DEFAULT_FREQ_KHZ;
  outFrame.repeat   = obj["repeat"]   | 0;
  outFrame.recovered = obj["recovered"] | false;
  outFrame.glitchCount = obj["glitchCount"] | 0;
  outFrame.raw.clear();

  if (obj["raw"].is<JsonArrayConst>()) {
    for (JsonVariantConst v : obj["raw"].as<JsonArrayConst>()) {
      outFrame.raw.push_back(v.as<uint16_t>());
    }
  }
  return (outFrame.hex != "0x0") || !outFrame.raw.empty();
}

const char* captureStateString() {
  return currentState;
}

} // namespace IrHandler
