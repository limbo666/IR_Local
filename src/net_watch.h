#pragma once

#include <Arduino.h>

// Real bidirectional LAN reachability monitor.
// Ensures the WS2812 Green LED means "truly reachable on the network", not just
// WiFi.status() == WL_CONNECTED on a half-open / dropped router session.
namespace NetWatch {

void begin();
void loop(bool isStaMode, bool otaActive);

// Call whenever any real inbound HTTP / UDP packet arrives from the LAN.
void noteInboundTraffic();

// True only when Wi-Fi is associated AND the router gateway / LAN recently responded.
bool isReachable();

uint32_t getFailCount();
uint32_t getLastReplyMs();

} // namespace NetWatch
