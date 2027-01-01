#include "net_watch.h"
#include "diag_log.h"
#include "status_led.h"
#include "web_server.h"

#include <WiFi.h>
#include <lwip/inet.h>
#include <ping/ping_sock.h>

namespace {

constexpr uint32_t PING_INTERVAL_MS = 15000;   // Probe gateway every 15s when idle
constexpr uint32_t TRAFFIC_GRACE_MS = 20000;   // Recent HTTP/UDP traffic proves LAN works
constexpr uint32_t FAIL_RECONNECT   = 2;       // 2 misses (~30s) -> force Wi-Fi reconnect
constexpr uint32_t FAIL_REBOOT      = 6;       // 6 misses (~90s) -> clean self-reboot

uint32_t gLastCheckMs = 0;
uint32_t gLastReplyMs = 0;
uint32_t gFailCount = 0;
bool gReachable = false;
bool gPingInFlight = false;
esp_ping_handle_t gPingHandle = nullptr;

// Thread-safe flags written ONLY from the esp_ping callback task.
// All cleanup, logging, LED, and Wi-Fi actions run safely on the main loop() thread.
volatile bool gPingDone = false;
volatile bool gPingSucceeded = false;

void onPingSuccess(esp_ping_handle_t hdl, void* args) {
  (void)hdl; (void)args;
  gPingSucceeded = true;
}

void onPingTimeout(esp_ping_handle_t hdl, void* args) {
  (void)hdl; (void)args;
  gPingSucceeded = false;
}

void onPingEnd(esp_ping_handle_t hdl, void* args) {
  (void)hdl; (void)args;
  gPingDone = true;
}

void finishPendingPing() {
  if (!gPingDone) return;
  gPingDone = false;

  if (gPingHandle != nullptr) {
    esp_ping_delete_session(gPingHandle);
    gPingHandle = nullptr;
  }
  gPingInFlight = false;

  if (gPingSucceeded) {
    gLastReplyMs = millis();
    if (!gReachable || gFailCount > 0) {
      WebUi::addLog("LAN reachability OK");
    }
    gFailCount = 0;
    gReachable = true;
    return;
  }

  gFailCount++;
  Serial.printf("[NetWatch] Gateway ping timeout (%lu/%lu)\n",
                static_cast<unsigned long>(gFailCount),
                static_cast<unsigned long>(FAIL_REBOOT));

  if (gFailCount >= FAIL_RECONNECT) {
    gReachable = false;
  }
  if (gFailCount == FAIL_RECONNECT) {
    WebUi::addLog("LAN unreachable — forcing Wi-Fi reconnect");
    DiagLog::logEvent("NET_HALF_OPEN fails=" + String(gFailCount));
    StatusLed::setState(LedState::StaLost);
    WiFi.disconnect(false);
    WiFi.reconnect();
  } else if (gFailCount >= FAIL_REBOOT) {
    WebUi::addLog("LAN lost repeatedly — self-rebooting");
    DiagLog::logEvent("NET_SELF_REBOOT fails=" + String(gFailCount));
    delay(150);
    ESP.restart();
  }
}

void startGatewayPing() {
  if (gPingInFlight) return;
  const IPAddress gw = WiFi.gatewayIP();
  if (gw == IPAddress(0, 0, 0, 0)) {
    gFailCount++;
    gReachable = false;
    return;
  }

  ip_addr_t targetAddr;
  memset(&targetAddr, 0, sizeof(targetAddr));
  targetAddr.type = IPADDR_TYPE_V4;
  targetAddr.u_addr.ip4.addr = static_cast<uint32_t>(gw);

  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  cfg.target_addr = targetAddr;
  cfg.count = 1;
  cfg.timeout_ms = 2000;
  cfg.interval_ms = 200;

  esp_ping_callbacks_t cbs = {};
  cbs.on_ping_success = onPingSuccess;
  cbs.on_ping_timeout = onPingTimeout;
  cbs.on_ping_end = onPingEnd;

  gPingDone = false;
  gPingSucceeded = false;

  if (esp_ping_new_session(&cfg, &cbs, &gPingHandle) == ESP_OK) {
    gPingInFlight = true;
    if (esp_ping_start(gPingHandle) != ESP_OK) {
      esp_ping_delete_session(gPingHandle);
      gPingHandle = nullptr;
      gPingInFlight = false;
    }
  }
}

} // namespace

namespace NetWatch {

void begin() {
  gLastReplyMs = millis();
  gLastCheckMs = millis();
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
  // Always drain completed ping results on the main loop() thread first.
  finishPendingPing();

  if (!isStaMode || otaActive) {
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    gReachable = false;
    return;
  }

  const uint32_t now = millis();
  if (now - gLastCheckMs < PING_INTERVAL_MS) {
    return;
  }
  gLastCheckMs = now;

  // If real HTTP/UDP traffic arrived recently, no need to send an ICMP probe.
  if (now - gLastReplyMs < TRAFFIC_GRACE_MS) {
    gReachable = true;
    gFailCount = 0;
    return;
  }

  startGatewayPing();
}

} // namespace NetWatch
