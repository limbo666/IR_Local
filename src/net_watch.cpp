#include "net_watch.h"

#include <WiFi.h>

// Passive, non-destructive LAN status tracker.
// Never forces WiFi.disconnect() on a connected STA link (avoids self-inflicted
// reconnect storms when a router rate-limits or drops ICMP echo replies).
namespace {

uint32_t gLastReplyMs = 0;
uint32_t gFailCount = 0;
bool gReachable = false;

} // namespace

namespace NetWatch {

void begin() {
  gLastReplyMs = millis();
  gReachable = (WiFi.status() == WL_CONNECTED);
  gFailCount = 0;
}

void noteInboundTraffic() {
  gLastReplyMs = millis();
  gFailCount = 0;
  gReachable = true;
}

bool isReachable() {
  return gReachable;
}

uint32_t getFailCount() {
  return gFailCount;
}

uint32_t getLastReplyMs() {
  return gLastReplyMs;
}

void loop(bool isStaMode, bool otaActive) {
  if (!isStaMode || otaActive) {
    return;
  }

  const bool connected = (WiFi.status() == WL_CONNECTED);
  gReachable = connected;
  if (!connected) {
    gFailCount++;
  } else {
    gFailCount = 0;
  }
}

} // namespace NetWatch
