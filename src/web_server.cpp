#include "web_server.h"
#include "config.h"
#include "diag_log.h"
#include "ir_handler.h"
#include "net_watch.h"
#include "status_led.h"
#include "storage.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include <esp_task_wdt.h>

namespace {
WebServer server(HTTP_SERVER_PORT);
String gWifiMode = "AP";
String gIpAddress = "192.168.4.1";
uint32_t gRestartAtMs = 0;
bool gOtaReady = false;
String gLastOtaError = "";
uint32_t gWifiDiscCount = 0;
int gLastDiscReason = 0;
const char* gLastDiscName = "";
uint32_t gHttpReqCount = 0;
uint32_t gSendCount = 0;

constexpr size_t LOG_RING_SIZE = 16;
String gLogRing[LOG_RING_SIZE];
size_t gLogHead = 0;
size_t gLogCount = 0;

const char* resetReasonString() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "POWERON";
    case ESP_RST_EXT:       return "EXT";
    case ESP_RST_SW:        return "SW";
    case ESP_RST_PANIC:     return "PANIC";
    case ESP_RST_INT_WDT:   return "INT_WDT";
    case ESP_RST_TASK_WDT:  return "TASK_WDT";
    case ESP_RST_WDT:       return "WDT";
    case ESP_RST_BROWNOUT:  return "BROWNOUT";
    default:                return "OTHER";
  }
}

void sendJson(int statusCode, const JsonDocument& doc) {
  gHttpReqCount++;
  NetWatch::noteInboundTraffic();
  String payload;
  payload.reserve(measureJson(doc) + 1);
  serializeJson(doc, payload);
  server.send(statusCode, "application/json", payload);
}

void sendError(int statusCode, const char* errorCode, const char* detail = nullptr) {
  JsonDocument doc;
  doc["error"] = errorCode;
  if (detail != nullptr) {
    doc["detail"] = detail;
  }
  sendJson(statusCode, doc);
}

bool parseRequestJson(JsonDocument& doc) {
  if (!server.hasArg("plain") || server.arg("plain").length() == 0) {
    return false;
  }
  return !deserializeJson(doc, server.arg("plain"));
}

void handleRoot() {
  NetWatch::noteInboundTraffic();
  if (LittleFS.exists(INDEX_HTML_GZ_PATH)) {
    File f = LittleFS.open(INDEX_HTML_GZ_PATH, "r");
    server.sendHeader("Cache-Control", "no-cache");
    if (server.method() == HTTP_HEAD) {
      // Only send Content-Encoding & Content-Length once on HEAD.
      server.sendHeader("Content-Encoding", "gzip");
      server.setContentLength(f.size());
      server.send(200, "text/html", "");
    } else {
      // arduino-esp32 WebServer::streamFile() automatically adds Content-Encoding: gzip for .gz files!
      server.streamFile(f, "text/html");
    }
    f.close();
    return;
  }
  if (LittleFS.exists(INDEX_HTML_PATH)) {
    File f = LittleFS.open(INDEX_HTML_PATH, "r");
    server.sendHeader("Cache-Control", "no-cache");
    if (server.method() == HTTP_HEAD) {
      server.setContentLength(f.size());
      server.send(200, "text/html", "");
    } else {
      server.streamFile(f, "text/html");
    }
    f.close();
    return;
  }
  server.send(404, "text/plain", "index.html missing from LittleFS. Run 'pio run -t uploadfs'.");
}

void handleStatus() {
  const auto st = Storage::getStats();
  JsonDocument doc;
  doc["device"] = "ESP32 IR Remote";
  doc["board"] = BOARD_PROFILE_NAME;
  doc["wifi_mode"] = gWifiMode;
  doc["ssid"] = (gWifiMode == "STA") ? WiFi.SSID() : String(WIFI_AP_SSID);
  doc["ip"] = (gWifiMode == "STA") ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
  doc["rssi"] = (gWifiMode == "STA") ? WiFi.RSSI() : 0;
  doc["mdns"] = String(MDNS_HOSTNAME) + ".local";
  doc["udp_port"] = UDP_DISCOVERY_PORT;
  doc["uptime_s"] = millis() / 1000;
  doc["sdk_version"] = ESP.getSdkVersion();
  doc["bssid"] = (gWifiMode == "STA") ? WiFi.BSSIDstr() : "";
  doc["channel"] = (gWifiMode == "STA") ? WiFi.channel() : 0;
  doc["wifi_disc_count"] = gWifiDiscCount;
  doc["last_disc_reason"] = gLastDiscReason;
  doc["last_disc_name"] = gLastDiscName;
  doc["http_req_count"] = gHttpReqCount;
  doc["send_count"] = gSendCount;
  doc["free_heap_bytes"] = ESP.getFreeHeap();
  doc["min_free_heap_bytes"] = ESP.getMinFreeHeap();
  doc["last_send_ms"] = DiagLog::getLastSendMs();
  doc["max_send_ms"] = DiagLog::getMaxSendMs();
  doc["diag_log_enabled"] = DiagLog::isEnabled();
  doc["lan_reachable"] = NetWatch::isReachable();
  doc["lan_fail_count"] = NetWatch::getFailCount();
  doc["fs_used_bytes"] = st.usedBytes;
  doc["fs_total_bytes"] = st.totalBytes;
  doc["ir_rx_pin"] = IR_RX_PIN;
  doc["ir_tx_pin"] = IR_TX_PIN;
  doc["status_led_pin"] = STATUS_LED_PIN;
  doc["capture_state"] = IrHandler::captureStateString();
  doc["reset_reason"] = resetReasonString();
  doc["ota_enabled"] = gOtaReady;
  doc["last_ota_error"] = gLastOtaError;
  sendJson(200, doc);
}

void handleLogs() {
  JsonDocument doc;
  JsonArray arr = doc["logs"].to<JsonArray>();
  for (size_t i = 0; i < gLogCount; i++) {
    const size_t idx = (gLogHead + LOG_RING_SIZE - 1 - i) % LOG_RING_SIZE;
    arr.add(gLogRing[idx]);
  }
  sendJson(200, doc);
}

void handleReboot() {
  WebUi::addLog("Remote reboot requested");
  JsonDocument res;
  res["ok"] = true;
  res["message"] = "Rebooting...";
  sendJson(200, res);
  gRestartAtMs = millis() + 400;
}

void handleGetDiag() {
  JsonDocument doc;
  doc["enabled"] = DiagLog::isEnabled();
  doc["reset_reason"] = resetReasonString();
  doc["min_free_heap_bytes"] = ESP.getMinFreeHeap();
  doc["last_send_ms"] = DiagLog::getLastSendMs();
  doc["max_send_ms"] = DiagLog::getMaxSendMs();
  doc["log"] = DiagLog::readLog();
  sendJson(200, doc);
}

void handleSetDiag() {
  JsonDocument req;
  if (!parseRequestJson(req) || !req["enabled"].is<bool>()) {
    sendError(400, "invalid_json_expected_enabled_bool");
    return;
  }
  if (!DiagLog::setEnabled(req["enabled"].as<bool>())) {
    sendError(500, "nvs_save_failed");
    return;
  }
  handleGetDiag();
}

void handleClearDiag() {
  DiagLog::clearLog();
  JsonDocument res;
  res["ok"] = true;
  sendJson(200, res);
}

void handleGetLed() {
  const auto cfg = StatusLed::getConfig();
  JsonDocument doc;
  doc["pin"] = STATUS_LED_PIN;
  doc["enabled"] = cfg.enabled;
  doc["brightness"] = cfg.brightness;
  doc["style"] = cfg.style;
  sendJson(200, doc);
}

void handleSetLed() {
  JsonDocument req;
  if (!parseRequestJson(req)) {
    sendError(400, "invalid_json");
    return;
  }
  const auto current = StatusLed::getConfig();
  const bool enabled = req["enabled"].is<bool>() ? req["enabled"].as<bool>() : current.enabled;
  const int briRaw = req["brightness"].is<int>() ? req["brightness"].as<int>() : current.brightness;
  const uint8_t bri = static_cast<uint8_t>(constrain(briRaw, 5, 255));
  const String style = req["style"].is<const char*>() ? String(req["style"].as<const char*>()) : current.style;

  if (!StatusLed::setConfig(enabled, bri, style)) {
    sendError(500, "nvs_save_failed");
    return;
  }
  handleGetLed();
}

void handleGetDevices() {
  JsonDocument doc;
  if (!Storage::loadDevices(doc)) {
    sendError(500, "failed_to_load_devices");
    return;
  }
  const auto st = Storage::getStats();
  doc["fs_used_bytes"] = st.usedBytes;
  doc["fs_total_bytes"] = st.totalBytes;
  sendJson(200, doc);
}

void handleAddDevice() {
  JsonDocument req;
  if (!parseRequestJson(req)) {
    sendError(400, "invalid_json");
    return;
  }
  const String name = req["name"] | "";
  if (name.length() == 0) {
    sendError(400, "missing_name");
    return;
  }
  String newId;
  if (!Storage::addDevice(name, req["type"] | "tv", req["icon"] | "tv", newId)) {
    sendError(500, "failed_to_save_device");
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["id"] = newId;
  res["name"] = name;
  sendJson(201, res);
}

void handleDeleteDevice() {
  const String id = server.arg("id");
  if (id.length() == 0) {
    sendError(400, "missing_id");
    return;
  }
  if (!Storage::deleteDevice(id)) {
    sendError(404, "device_not_found");
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["id"] = id;
  sendJson(200, res);
}

void handleAddSignal() {
  JsonDocument req;
  if (!parseRequestJson(req)) {
    sendError(400, "invalid_json");
    return;
  }
  const String deviceId = req["deviceId"] | "";
  const String name = req["name"] | "";
  if (deviceId.length() == 0 || name.length() == 0) {
    sendError(400, "missing_deviceId_or_name");
    return;
  }
  String newId;
  if (!Storage::addSignal(deviceId, req.as<JsonObjectConst>(), newId)) {
    sendError(404, "device_not_found_or_save_failed");
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["deviceId"] = deviceId;
  res["id"] = newId;
  sendJson(201, res);
}

void handlePatchSignal() {
  const String deviceId = server.arg("deviceId");
  const String signalId = server.arg("id");
  if (deviceId.length() == 0 || signalId.length() == 0) {
    sendError(400, "missing_deviceId_or_id");
    return;
  }
  JsonDocument req;
  if (!parseRequestJson(req)) {
    sendError(400, "invalid_json");
    return;
  }
  if (!Storage::updateSignal(deviceId, signalId, req.as<JsonObjectConst>())) {
    sendError(404, "signal_not_found");
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["deviceId"] = deviceId;
  res["id"] = signalId;
  sendJson(200, res);
}

void handleDeleteSignal() {
  const String deviceId = server.arg("deviceId");
  const String signalId = server.arg("id");
  if (deviceId.length() == 0 || signalId.length() == 0) {
    sendError(400, "missing_deviceId_or_id");
    return;
  }
  if (!Storage::deleteSignal(deviceId, signalId)) {
    sendError(404, "signal_not_found");
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["deviceId"] = deviceId;
  res["id"] = signalId;
  sendJson(200, res);
}

void handleCapture() {
  if (strcmp(IrHandler::captureStateString(), "idle") != 0) {
    JsonDocument res;
    res["captured"] = false;
    res["error"] = "busy";
    sendJson(409, res);
    return;
  }

  uint32_t timeoutMs = IR_API_WAIT_TIMEOUT_MS;
  JsonDocument req;
  if (parseRequestJson(req)) {
    timeoutMs = req["timeoutMs"] | IR_API_WAIT_TIMEOUT_MS;
    if (timeoutMs < 1000) timeoutMs = 1000;
    if (timeoutMs > 15000) timeoutMs = 15000;
  }

  StatusLed::setState(LedState::Capturing);
  IrSignalFrame frame;
  JsonDocument res;
  const bool ok = IrHandler::capture(timeoutMs, frame);
  StatusLed::setState(gWifiMode == "STA" ? LedState::StaConnected : LedState::ApMode);

  if (ok) {
    JsonObject obj = res.to<JsonObject>();
    IrHandler::frameToJson(frame, obj);
    obj["captured"] = true;
    WebUi::addLog("RX " + frame.protocol + " " + frame.hex);
    sendJson(200, res);
  } else {
    res["captured"] = false;
    res["error"] = "timeout";
    sendJson(408, res);
  }
}

void handleSend() {
  JsonDocument req;
  if (!parseRequestJson(req)) {
    sendError(400, "invalid_json");
    return;
  }
  const String deviceId = req["deviceId"] | "";
  const String signalId = req["id"] | "";
  if (deviceId.length() == 0 || signalId.length() == 0) {
    sendError(400, "missing_deviceId_or_id");
    return;
  }

  JsonDocument sigDoc;
  if (!Storage::findSignal(deviceId, signalId, sigDoc)) {
    JsonDocument err;
    err["sent"] = false;
    err["error"] = "signal_not_found";
    sendJson(404, err);
    return;
  }

  IrSignalFrame frame;
  if (!IrHandler::jsonToFrame(sigDoc.as<JsonObjectConst>(), frame)) {
    sendError(400, "invalid_signal_data");
    return;
  }

  const uint32_t t0 = millis();
  String mode;
  if (!IrHandler::send(frame, mode)) {
    JsonDocument err;
    err["sent"] = false;
    err["error"] = "transmit_failed";
    sendJson(500, err);
    return;
  }
  StatusLed::flashTx(); // Start flash AFTER blocking IR burst so the full ~180ms is visible
  gSendCount++;
  DiagLog::recordSendDuration(millis() - t0);

  JsonDocument res;
  res["sent"] = true;
  res["deviceId"] = deviceId;
  res["id"] = signalId;
  res["protocol"] = frame.protocol;
  res["hex"] = frame.hex;
  res["mode"] = mode;
  sendJson(200, res);
}

void handleTrigger() {
  String deviceQuery = server.arg("device");
  String buttonQuery = server.arg("button");
  int repeatOverride = server.hasArg("repeat") ? server.arg("repeat").toInt() : -1;

  if (server.method() == HTTP_POST) {
    JsonDocument req;
    if (parseRequestJson(req)) {
      if (req["device"].is<const char*>()) deviceQuery = req["device"].as<const char*>();
      if (req["button"].is<const char*>()) buttonQuery = req["button"].as<const char*>();
      if (req["repeat"].is<int>()) repeatOverride = req["repeat"].as<int>();
    }
  }

  if (buttonQuery.length() == 0) {
    sendError(400, "missing_button", "Pass ?button=power (optional &device=dev-tv&repeat=1)");
    return;
  }

  String devId;
  String sigId;
  JsonDocument sigDoc;
  if (!Storage::findSignalFlexible(deviceQuery, buttonQuery, devId, sigId, sigDoc)) {
    sendError(404, "button_not_found");
    return;
  }

  IrSignalFrame frame;
  if (!IrHandler::jsonToFrame(sigDoc.as<JsonObjectConst>(), frame)) {
    sendError(400, "invalid_signal_data");
    return;
  }
  if (repeatOverride >= 0 && repeatOverride <= 5) {
    frame.repeat = static_cast<uint16_t>(repeatOverride);
  }

  String mode;
  if (!IrHandler::send(frame, mode)) {
    sendError(500, "transmit_failed");
    return;
  }
  StatusLed::flashTx();

  WebUi::addLog("API Trigger " + devId + "/" + buttonQuery + " -> " + frame.hex);
  JsonDocument res;
  res["sent"] = true;
  res["deviceId"] = devId;
  res["id"] = sigId;
  res["button"] = buttonQuery;
  res["protocol"] = frame.protocol;
  res["hex"] = frame.hex;
  res["mode"] = mode;
  sendJson(200, res);
}

void handleSendRaw() {
  JsonDocument req;
  if (!parseRequestJson(req)) {
    sendError(400, "invalid_json");
    return;
  }
  IrSignalFrame frame;
  if (!IrHandler::jsonToFrame(req.as<JsonObjectConst>(), frame)) {
    sendError(400, "invalid_frame");
    return;
  }
  String mode;
  if (!IrHandler::send(frame, mode)) {
    sendError(500, "transmit_failed");
    return;
  }
  StatusLed::flashTx();
  JsonDocument res;
  res["sent"] = true;
  res["protocol"] = frame.protocol;
  res["hex"] = frame.hex;
  res["mode"] = mode;
  sendJson(200, res);
}

void handleExport() {
  JsonDocument doc;
  if (!Storage::loadDevices(doc)) {
    sendError(500, "failed_to_load_devices");
    return;
  }
  server.sendHeader("Content-Disposition", "attachment; filename=\"devices-backup.json\"");
  sendJson(200, doc);
}

void handleImport() {
  JsonDocument doc;
  if (!parseRequestJson(doc) || !doc["devices"].is<JsonArray>()) {
    sendError(400, "invalid_backup_json");
    return;
  }
  if (!Storage::saveDevices(doc)) {
    sendError(500, "failed_to_save_backup");
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["deviceCount"] = doc["devices"].as<JsonArray>().size();
  sendJson(200, res);
}

void handleWifiScan() {
  if (gWifiMode == "AP") {
    WiFi.mode(WIFI_AP_STA);
  }
  const int n = WiFi.scanNetworks(false, false);
  JsonDocument doc;
  JsonArray nets = doc["networks"].to<JsonArray>();
  for (int i = 0; i < n; i++) {
    const String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue;
    JsonObject net = nets.add<JsonObject>();
    net["ssid"] = ssid;
    net["rssi"] = WiFi.RSSI(i);
    net["open"] = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
  }
  WiFi.scanDelete();
  sendJson(200, doc);
}

void handleWifiSave() {
  JsonDocument req;
  if (!parseRequestJson(req)) {
    sendError(400, "invalid_json");
    return;
  }
  const String ssid = req["ssid"] | "";
  const String pass = req["password"] | "";
  if (ssid.length() == 0) {
    sendError(400, "missing_ssid");
    return;
  }
  Preferences prefs;
  if (!prefs.begin("wifi", false)) {
    sendError(500, "nvs_open_failed");
    return;
  }
  prefs.putString("ssid", ssid);
  prefs.putString("pass", pass);
  prefs.end();

  JsonDocument res;
  res["ok"] = true;
  res["ssid"] = ssid;
  res["message"] = "Saved. Rebooting into STA mode.";
  sendJson(200, res);
  gRestartAtMs = millis() + 800;
}

void handleWifiReset() {
  Preferences prefs;
  if (prefs.begin("wifi", false)) {
    prefs.clear();
    prefs.end();
  }
  JsonDocument res;
  res["ok"] = true;
  res["message"] = "Cleared saved Wi-Fi. Rebooting into SoftAP mode.";
  sendJson(200, res);
  gRestartAtMs = millis() + 800;
}

void handleOptions() {
  server.send(204);
}

bool gHttpOtaFailed = false;
String gHttpOtaError = "";

void handleHttpOtaUpload() {
  HTTPUpload& upload = server.upload();
  esp_task_wdt_reset();

  if (upload.status == UPLOAD_FILE_START) {
    gHttpOtaFailed = false;
    gHttpOtaError = "";
    StatusLed::setState(LedState::OtaUpdating);
    StatusLed::loop(); // Set steady solid Purple once
    WebUi::addLog("HTTP OTA started: " + upload.filename);
    DiagLog::logEvent("HTTP_OTA_START");
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      gHttpOtaFailed = true;
      gHttpOtaError = Update.errorString();
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!gHttpOtaFailed && Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      gHttpOtaFailed = true;
      gHttpOtaError = Update.errorString();
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (!gHttpOtaFailed && Update.end(true)) {
      WebUi::addLog("HTTP OTA OK — rebooting");
      DiagLog::logEvent("HTTP_OTA_OK");
    } else {
      gHttpOtaFailed = true;
      if (gHttpOtaError.length() == 0) gHttpOtaError = Update.errorString();
      WebUi::addLog("HTTP OTA failed: " + gHttpOtaError);
      DiagLog::logEvent("HTTP_OTA_ERR " + gHttpOtaError);
      StatusLed::setState(gWifiMode == "STA" ? LedState::StaConnected : LedState::ApMode);
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    gHttpOtaFailed = true;
    gHttpOtaError = "aborted";
    DiagLog::logEvent("HTTP_OTA_ABORTED");
    StatusLed::setState(gWifiMode == "STA" ? LedState::StaConnected : LedState::ApMode);
  }
}

void handleHttpOtaComplete() {
  if (gHttpOtaFailed) {
    sendError(500, "ota_failed", gHttpOtaError.c_str());
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["message"] = "HTTP OTA succeeded. Rebooting...";
  sendJson(200, res);
  gRestartAtMs = millis() + 600;
}

// Single-file wireless Web UI update: replaces ONLY /index.html.gz (never touches /devices.json!)
File gUiUploadFile;
bool gUiUploadFailed = false;
String gUiUploadError = "";

void handleUiUpload() {
  HTTPUpload& upload = server.upload();
  esp_task_wdt_reset();

  if (upload.status == UPLOAD_FILE_START) {
    gUiUploadFailed = false;
    gUiUploadError = "";
    if (gUiUploadFile) gUiUploadFile.close();
    gUiUploadFile = LittleFS.open("/index.tmp.gz", "w");
    if (!gUiUploadFile) {
      gUiUploadFailed = true;
      gUiUploadError = "failed_to_open_temp";
    }
    WebUi::addLog("UI OTA started: " + upload.filename);
    DiagLog::logEvent("UI_OTA_START");
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (!gUiUploadFailed && gUiUploadFile) {
      if (gUiUploadFile.write(upload.buf, upload.currentSize) != upload.currentSize) {
        gUiUploadFailed = true;
        gUiUploadError = "write_failed";
      }
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (gUiUploadFile) {
      gUiUploadFile.flush();
      gUiUploadFile.close();
    }
    if (!gUiUploadFailed) {
      if (LittleFS.exists(INDEX_HTML_GZ_PATH)) {
        LittleFS.remove(INDEX_HTML_GZ_PATH);
      }
      if (!LittleFS.rename("/index.tmp.gz", INDEX_HTML_GZ_PATH)) {
        gUiUploadFailed = true;
        gUiUploadError = "rename_failed";
      } else {
        WebUi::addLog("UI OTA OK (" + String(upload.totalSize) + " B)");
        DiagLog::logEvent("UI_OTA_OK " + String(upload.totalSize) + "B");
      }
    } else {
      LittleFS.remove("/index.tmp.gz");
      DiagLog::logEvent("UI_OTA_ERR " + gUiUploadError);
    }
  } else if (upload.status == UPLOAD_FILE_ABORTED) {
    if (gUiUploadFile) gUiUploadFile.close();
    LittleFS.remove("/index.tmp.gz");
    gUiUploadFailed = true;
    gUiUploadError = "aborted";
    DiagLog::logEvent("UI_OTA_ABORTED");
  }
}

void handleUiUploadComplete() {
  if (gUiUploadFailed) {
    sendError(500, "ui_ota_failed", gUiUploadError.c_str());
    return;
  }
  JsonDocument res;
  res["ok"] = true;
  res["message"] = "Web UI updated wirelessly (devices.json untouched).";
  sendJson(200, res);
}

} // namespace

namespace WebUi {

void addLog(const String& message) {
  const uint32_t s = millis() / 1000;
  gLogRing[gLogHead] = String("[") + String(s) + "s] " + message;
  gLogHead = (gLogHead + 1) % LOG_RING_SIZE;
  if (gLogCount < LOG_RING_SIZE) {
    gLogCount++;
  }
}

void setOtaStatus(bool ready, const String& lastError) {
  gOtaReady = ready;
  gLastOtaError = lastError;
}

void setWifiDiscStats(uint32_t count, int lastReason, const char* lastReasonName) {
  gWifiDiscCount = count;
  gLastDiscReason = lastReason;
  gLastDiscName = lastReasonName;
}

void begin(const char* wifiMode, const String& ipAddress) {
  gWifiMode = wifiMode;
  gIpAddress = ipAddress;

  server.enableCORS(true);

  server.on("/", HTTP_GET, handleRoot);
  server.on("/", HTTP_HEAD, handleRoot);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/logs", HTTP_GET, handleLogs);
  server.on("/api/diag", HTTP_GET, handleGetDiag);
  server.on("/api/diag", HTTP_POST, handleSetDiag);
  server.on("/api/diag", HTTP_DELETE, handleClearDiag);
  server.on("/api/reboot", HTTP_POST, handleReboot);
  server.on("/api/led", HTTP_GET, handleGetLed);
  server.on("/api/led", HTTP_POST, handleSetLed);
  server.on("/api/devices", HTTP_GET, handleGetDevices);
  server.on("/api/devices", HTTP_POST, handleAddDevice);
  server.on("/api/devices", HTTP_DELETE, handleDeleteDevice);
  server.on("/api/signals", HTTP_POST, handleAddSignal);
  server.on("/api/signals", HTTP_PATCH, handlePatchSignal);
  server.on("/api/signals", HTTP_DELETE, handleDeleteSignal);
  server.on("/api/capture", HTTP_POST, handleCapture);
  server.on("/api/send", HTTP_POST, handleSend);
  server.on("/api/send-raw", HTTP_POST, handleSendRaw);
  server.on("/api/trigger", HTTP_GET, handleTrigger);
  server.on("/api/trigger", HTTP_POST, handleTrigger);
  server.on("/api/export", HTTP_GET, handleExport);
  server.on("/api/import", HTTP_POST, handleImport);
  server.on("/api/wifi/scan", HTTP_GET, handleWifiScan);
  server.on("/api/wifi", HTTP_POST, handleWifiSave);
  server.on("/api/wifi", HTTP_DELETE, handleWifiReset);
  server.on("/api/update", HTTP_POST, handleHttpOtaComplete, handleHttpOtaUpload);
  server.on("/api/update-ui", HTTP_POST, handleUiUploadComplete, handleUiUpload);
  server.onNotFound([]() {
    if (server.method() == HTTP_OPTIONS) {
      handleOptions();
    } else {
      sendError(404, "not_found");
    }
  });

  server.begin();
  Serial.printf("[Web] HTTP server started on port %u\n", HTTP_SERVER_PORT);
}

void loop() {
  server.handleClient();
  if (gRestartAtMs > 0 && static_cast<int32_t>(millis() - gRestartAtMs) >= 0) {
    Serial.println("[System] Restarting...");
    delay(100);
    ESP.restart();
  }
}

} // namespace WebUi
