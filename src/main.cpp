#include <Arduino.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_task_wdt.h>

#include "config.h"
#include "diag_log.h"
#include "ir_handler.h"
#include "net_watch.h"
#include "status_led.h"
#include "storage.h"
#include "web_server.h"

namespace {

WiFiUDP gUdp;
String gWifiMode = "AP";
String gIpAddress = "192.168.4.1";
String gLastOtaError = "";
bool gOtaReady = false;
bool gOtaActive = false;
uint32_t gLastAnnounceMs = 0;
uint32_t gLastWifiCheckMs = 0;
uint32_t gLastReconnectMs = 0;
uint32_t gDisconnectedSinceMs = 0;
bool gWasStaConnected = false;

// Thread-safe flag written from WiFi event callback; drained on main loop() thread.
volatile int gLastDisconnectReason = 0;
volatile bool gDisconnectEventPending = false;

void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    gLastDisconnectReason = static_cast<int>(info.wifi_sta_disconnected.reason);
    gDisconnectEventPending = true;
  }
}

void loadStaCredentials(String& outSsid, String& outPass) {
  Preferences prefs;
  if (prefs.begin("wifi", true)) {
    outSsid = prefs.getString("ssid", "");
    outPass = prefs.getString("pass", "");
    prefs.end();
  }
  if (outSsid.length() == 0 && strlen(WIFI_STA_SSID) > 0) {
    outSsid = WIFI_STA_SSID;
    outPass = WIFI_STA_PASSWORD;
  }
}

bool startWiFi(String& outMode, String& outIp) {
  String ssid;
  String pass;
  loadStaCredentials(ssid, pass);

  if (ssid.length() > 0) {
    Serial.printf("[WiFi] Connecting to STA '%s'...\n", ssid.c_str());
    WiFi.onEvent(onWifiEvent);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false); // Prevent modem sleep dropping HTTP/UDP packets
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid.c_str(), pass.c_str());

    const uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < WIFI_STA_TIMEOUT_MS) {
      delay(250);
      Serial.print(".");
    }
    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
      outMode = "STA";
      outIp = WiFi.localIP().toString();
      gWasStaConnected = true;
      Serial.printf("[WiFi] Connected! IP: %s (RSSI %d dBm)\n", outIp.c_str(), WiFi.RSSI());
      StatusLed::setState(LedState::StaConnected);
      WebUi::addLog("WiFi STA connected: " + outIp);
      return true;
    }
    Serial.println("[WiFi] STA timeout — falling back to SoftAP.");
    WebUi::addLog("WiFi STA timeout -> SoftAP fallback");
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASS);
  outMode = "AP";
  outIp = WiFi.softAPIP().toString();
  Serial.printf("[WiFi] SoftAP '%s' active at http://%s/\n", WIFI_AP_SSID, outIp.c_str());
  StatusLed::setState(LedState::ApMode);
  WebUi::addLog("SoftAP active: " + outIp);
  return true;
}

void setupOta() {
  ArduinoOTA.setHostname(MDNS_HOSTNAME);
  ArduinoOTA.onStart([]() {
    gOtaActive = true;
    StatusLed::setState(LedState::OtaUpdating);
    StatusLed::loop(); // Write steady Purple once, then stop touching RMT
    WebUi::addLog("OTA update started");
    DiagLog::logEvent("OTA_START");
    esp_task_wdt_reset();
  });
  ArduinoOTA.onProgress([](unsigned int, unsigned int) {
    esp_task_wdt_reset();
  });
  ArduinoOTA.onEnd([]() {
    gOtaActive = false;
    WebUi::addLog("OTA update complete — rebooting");
    DiagLog::logEvent("OTA_OK");
  });
  ArduinoOTA.onError([](ota_error_t error) {
    gOtaActive = false;
    gLastOtaError = String("OTA_ERR_") + String(static_cast<int>(error));
    WebUi::addLog("OTA error: " + gLastOtaError);
    DiagLog::logEvent("OTA_ERR " + gLastOtaError);
    StatusLed::setState(gWifiMode == "STA" ? LedState::StaConnected : LedState::ApMode);
  });
  ArduinoOTA.begin();
  gOtaReady = true;
  WebUi::setOtaStatus(true, gLastOtaError);
  Serial.printf("[OTA] Ready at %s.local\n", MDNS_HOSTNAME);
}

String buildDiscoveryPayload() {
  JsonDocument doc;
  doc["device"] = "ESP32 IR Remote";
  doc["hostname"] = String(MDNS_HOSTNAME) + ".local";
  doc["ip"] = (gWifiMode == "STA") ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  doc["mode"] = gWifiMode;
  doc["port"] = HTTP_SERVER_PORT;
  doc["mac"] = WiFi.macAddress();
  doc["rssi"] = (gWifiMode == "STA") ? WiFi.RSSI() : 0;
  doc["uptime_s"] = millis() / 1000;
  String out;
  serializeJson(doc, out);
  return out;
}

void sendUdpBroadcast() {
  const String payload = buildDiscoveryPayload();
  IPAddress bcast(255, 255, 255, 255);
  gUdp.beginPacket(bcast, UDP_DISCOVERY_PORT);
  gUdp.print(payload);
  gUdp.endPacket();
}

void handleUdpDiscovery() {
  const int packetSize = gUdp.parsePacket();
  if (packetSize > 0) {
    char buf[64];
    const int len = gUdp.read(buf, sizeof(buf) - 1);
    if (len > 0) {
      buf[len] = '\0';
      if (strstr(buf, "DISCOVER_IR") != nullptr) {
        NetWatch::noteInboundTraffic();
        const String payload = buildDiscoveryPayload();
        gUdp.beginPacket(gUdp.remoteIP(), gUdp.remotePort());
        gUdp.print(payload);
        gUdp.endPacket();
      }
    }
  }

  const uint32_t now = millis();
  if (now - gLastAnnounceMs >= UDP_ANNOUNCE_MS) {
    gLastAnnounceMs = now;
    sendUdpBroadcast();
  }
}

void checkWifiHealth() {
  // Drain exact 802.11 disconnect reason safely on the main loop() thread.
  if (gDisconnectEventPending) {
    gDisconnectEventPending = false;
    const int reason = gLastDisconnectReason;
    Serial.printf("[WiFi] Disconnect event reason=%d\n", reason);
    WebUi::addLog("WiFi disc reason=" + String(reason));
    DiagLog::logEvent("WIFI_DISC reason=" + String(reason));
  }

  const uint32_t now = millis();
  if (now - gLastWifiCheckMs < 2000) return;
  gLastWifiCheckMs = now;

  if (gWifiMode == "STA") {
    const bool wifiUp = (WiFi.status() == WL_CONNECTED);
    const bool trulyReachable = wifiUp && NetWatch::isReachable();
    if (!gOtaActive) {
      StatusLed::setState(trulyReachable ? LedState::StaConnected : LedState::StaLost);
    }
    if (wifiUp) {
      gDisconnectedSinceMs = 0;
      gIpAddress = WiFi.localIP().toString();
      if (!gWasStaConnected) {
        gUdp.stop();
        gUdp.begin(UDP_DISCOVERY_PORT);
        sendUdpBroadcast();
        NetWatch::noteInboundTraffic();
        WebUi::addLog("WiFi STA recovered: " + gIpAddress);
        DiagLog::logEvent("WIFI_RECOVERED " + gIpAddress + " rssi=" + String(WiFi.RSSI()));
      }
      gWasStaConnected = true;
    } else {
      if (gWasStaConnected) {
        DiagLog::logEvent("WIFI_LOST");
      }
      gWasStaConnected = false;
      if (gDisconnectedSinceMs == 0) {
        gDisconnectedSinceMs = now;
      }
      // If disconnected continuously for 60s, clean reboot to guarantee fresh Wi-Fi association.
      if (now - gDisconnectedSinceMs >= 60000) {
        Serial.println("[WiFi] Offline 60s — rebooting for clean re-association...");
        DiagLog::logEvent("WIFI_60S_REBOOT");
        delay(100);
        ESP.restart();
      }
      if (now - gLastReconnectMs >= 15000) {
        gLastReconnectMs = now;
        Serial.println("[WiFi] STA lost — attempting reconnect...");
        WebUi::addLog("WiFi STA lost — reconnecting");
        WiFi.reconnect();
      }
    }
  } else {
    StatusLed::setState(LedState::ApMode);
  }
  WebUi::setOtaStatus(gOtaReady, gLastOtaError);
}

} // namespace

void setup() {
  Serial.begin(115200);
  delay(400);
  Serial.println();
  Serial.println("===========================================");
  Serial.println("  ESP32 Web IR Remote Control Booting...");
  Serial.printf("  Board profile : %s\n", BOARD_PROFILE_NAME);
  Serial.printf("  IR RX/TX/LED  : GPIO %d / %d / %d\n", IR_RX_PIN, IR_TX_PIN, STATUS_LED_PIN);
  Serial.printf("  Free heap     : %u bytes\n", static_cast<unsigned>(ESP.getFreeHeap()));
  Serial.println("===========================================");

  StatusLed::begin();
  Storage::begin();
  DiagLog::begin();
  DiagLog::logEvent("BOOT rst=" + String(static_cast<int>(esp_reset_reason())) + " heap=" + String(ESP.getFreeHeap()));
  IrHandler::begin();

  startWiFi(gWifiMode, gIpAddress);

  if (MDNS.begin(MDNS_HOSTNAME)) {
    MDNS.addService("http", "tcp", HTTP_SERVER_PORT);
    Serial.printf("[mDNS] Available at http://%s.local/\n", MDNS_HOSTNAME);
  }

  setupOta();
  gUdp.begin(UDP_DISCOVERY_PORT);
  Serial.printf("[UDP] Discovery listening on port %u\n", UDP_DISCOVERY_PORT);
  sendUdpBroadcast();
  NetWatch::begin();

  WebUi::begin(gWifiMode.c_str(), gIpAddress);

  // Enable 20-second task watchdog so any hard lockup auto-recovers cleanly.
  esp_task_wdt_config_t wdtCfg = {
    .timeout_ms = 20000,
    .idle_core_mask = 0,
    .trigger_panic = true
  };
  if (esp_task_wdt_reconfigure(&wdtCfg) != ESP_OK) {
    esp_task_wdt_init(&wdtCfg);
  }
  esp_task_wdt_add(nullptr);
  Serial.println("[WDT] Task watchdog enabled (20s)");
}

void loop() {
  esp_task_wdt_reset();
  WebUi::loop();
  IrHandler::loop();
  if (gOtaReady) {
    ArduinoOTA.handle();
  }
  handleUdpDiscovery();
  checkWifiHealth();
  NetWatch::loop(gWifiMode == "STA", gOtaActive);
  DiagLog::checkHeap();
  StatusLed::loop();
}
