#pragma once

#include <Arduino.h>

// Lightweight, NVS-toggleable persistent diagnostic logger (/diag.log, 4 KB cap).
// Only writes rare lifecycle events (boot, Wi-Fi drop/reconnect, low heap, OTA, slow ops).
namespace DiagLog {

void begin();

bool isEnabled();
bool setEnabled(bool enabled);

void logEvent(const String& event);
String readLog();
bool clearLog();

// Zero-overhead in-RAM timing metrics for IR send operations.
void recordSendDuration(uint32_t durationMs);
uint32_t getLastSendMs();
uint32_t getMaxSendMs();

// Call periodically in loop() — logs once if free heap dips below 40 KB.
void checkHeap();

} // namespace DiagLog
