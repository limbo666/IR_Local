#include <Arduino.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <WiFiUdp.h>

#include "config.h"
#include "ir_handler.h"
#include "status_led.h"
#include "storage.h"
#include "web_server.h"

namespace {

WiFiUDP gUdp;
String gWifiMode = "AP";
String gIpAddress = "192.168.4.1";
String gLastOtaError = "";
bool gOtaReady = false;
uint32_t gLastAnnounceMs = 0;
uint32_t gLastWifiCheckMs = 0;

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
    WiFi.mode(WIFI_STA);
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
    StatusLed::setState(LedState::OtaUpdating);
    WebUi::addLog("OTA update started");
  });
  ArduinoOTA.onEnd([]() {
    WebUi::addLog("OTA update complete — rebooting");
  });
  ArduinoOTA.onError([](ota_error_t error) {
    gLastOtaError = String("OTA_ERR_") + String(static_cast<int>(error));
    WebUi::addLog("OTA error: " + gLastOtaError);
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
  const uint32_t now = millis();
  if (now - gLastWifiCheckMs < 2000) return;
  gLastWifiCheckMs = now;

  if (gWifiMode == "STA") {
    const bool connected = (WiFi.status() == WL_CONNECTED);
    StatusLed::setState(connected ? LedState::StaConnected : LedState::StaLost);
    if (connected) {
      gIpAddress = WiFi.localIP().toString();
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

  WebUi::begin(gWifiMode.c_str(), gIpAddress);
}

void loop() {
  WebUi::loop();
  IrHandler::loop();
  if (gOtaReady) {
    ArduinoOTA.handle();
  }
  handleUdpDiscovery();
  checkWifiHealth();
  StatusLed::loop();
}
