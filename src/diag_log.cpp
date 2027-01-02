#include "diag_log.h"

#include <LittleFS.h>
#include <Preferences.h>

namespace {

constexpr const char* DIAG_LOG_PATH = "/diag.log";
constexpr size_t DIAG_MAX_BYTES = 8192; // 8 KB ring-rotated log
constexpr uint32_t LOW_HEAP_THRESHOLD = 40960; // 40 KB

bool gEnabled = true;
bool gLowHeapLogged = false;
uint32_t gLastSendMs = 0;
uint32_t gMaxSendMs = 0;

void loadConfig() {
  Preferences prefs;
  if (prefs.begin("diag", true)) {
    gEnabled = prefs.getBool("en", true);
    prefs.end();
  }
}

void rotateIfNeeded() {
  if (!LittleFS.exists(DIAG_LOG_PATH)) return;
  File f = LittleFS.open(DIAG_LOG_PATH, "r");
  if (!f) return;
  const size_t sz = f.size();
  f.close();
  if (sz < DIAG_MAX_BYTES) return;

  // Keep only the newest ~4 KB so log never grows unbounded.
  f = LittleFS.open(DIAG_LOG_PATH, "r");
  if (!f) return;
  if (sz > 4096) {
    f.seek(sz - 4096);
  }
  String tail = f.readString();
  f.close();

  File w = LittleFS.open(DIAG_LOG_PATH, "w");
  if (w) {
    w.println("[rotated]");
    w.print(tail);
    w.close();
  }
}

} // namespace

namespace DiagLog {

void begin() {
  loadConfig();
  Serial.printf("[Diag] Persistent log %s (%s)\n",
                gEnabled ? "ENABLED" : "DISABLED",
                DIAG_LOG_PATH);
}

bool isEnabled() {
  return gEnabled;
}

bool setEnabled(bool enabled) {
  Preferences prefs;
  if (!prefs.begin("diag", false)) {
    return false;
  }
  prefs.putBool("en", enabled);
  prefs.end();
  gEnabled = enabled;
  return true;
}

void logEvent(const String& event) {
  if (!gEnabled) return;
  rotateIfNeeded();
  File f = LittleFS.open(DIAG_LOG_PATH, "a");
  if (!f) return;
  f.printf("[%lus] %s\n", static_cast<unsigned long>(millis() / 1000), event.c_str());
  f.close();
}

String readLog() {
  if (!LittleFS.exists(DIAG_LOG_PATH)) return "";
  File f = LittleFS.open(DIAG_LOG_PATH, "r");
  if (!f) return "";
  String out = f.readString();
  f.close();
  return out;
}

bool clearLog() {
  if (LittleFS.exists(DIAG_LOG_PATH)) {
    return LittleFS.remove(DIAG_LOG_PATH);
  }
  return true;
}

void recordSendDuration(uint32_t durationMs) {
  gLastSendMs = durationMs;
  if (durationMs > gMaxSendMs) {
    gMaxSendMs = durationMs;
  }
  if (durationMs > 500) {
    logEvent("SLOW_SEND " + String(durationMs) + "ms");
  }
}

uint32_t getLastSendMs() {
  return gLastSendMs;
}

uint32_t getMaxSendMs() {
  return gMaxSendMs;
}

void checkHeap() {
  if (!gEnabled || gLowHeapLogged) return;
  const uint32_t freeHeap = ESP.getFreeHeap();
  if (freeHeap < LOW_HEAP_THRESHOLD) {
    gLowHeapLogged = true;
    logEvent("LOW_HEAP " + String(freeHeap) + "B");
  }
}

} // namespace DiagLog
