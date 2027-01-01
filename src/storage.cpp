#include "storage.h"
#include "config.h"

#include <LittleFS.h>

namespace {

JsonDocument gCache;
bool gCacheLoaded = false;

String makeSlug(const String& input) {
  String out;
  bool lastDash = false;
  for (size_t i = 0; i < input.length() && out.length() < 24; i++) {
    char c = input[i];
    if (c >= 'A' && c <= 'Z') {
      c = static_cast<char>(c - 'A' + 'a');
    }
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
      out += c;
      lastDash = false;
    } else if (!lastDash && out.length() > 0) {
      out += '-';
      lastDash = true;
    }
  }
  while (out.endsWith("-")) {
    out.remove(out.length() - 1);
  }
  if (out.length() == 0) {
    out = "item";
  }
  return out;
}

bool equalsIgnoreCaseStr(const char* a, const String& b) {
  if (!a) return false;
  String sa(a);
  return sa.equalsIgnoreCase(b);
}

bool deviceIdExists(JsonArrayConst devices, const String& id) {
  for (JsonObjectConst dev : devices) {
    if (id == (dev["id"] | "")) return true;
  }
  return false;
}

bool signalIdExists(JsonArrayConst signals, const String& id) {
  for (JsonObjectConst sig : signals) {
    if (id == (sig["id"] | "")) return true;
  }
  return false;
}

JsonObject findDeviceObj(JsonArray devices, const String& deviceId) {
  for (JsonObject dev : devices) {
    if (deviceId == (dev["id"] | "")) return dev;
  }
  return JsonObject();
}

bool loadFromFlashToCache() {
  File f = LittleFS.open(DEVICES_FILE_PATH, "r");
  if (!f) {
    Serial.println("[Storage] ERROR: Could not open /devices.json for read");
    return false;
  }
  gCache.clear();
  const DeserializationError err = deserializeJson(gCache, f);
  f.close();
  if (err) {
    Serial.printf("[Storage] ERROR: JSON parse failed: %s\n", err.c_str());
    gCacheLoaded = false;
    return false;
  }
  gCacheLoaded = true;
  return true;
}

bool ensureCache() {
  if (gCacheLoaded) return true;
  return loadFromFlashToCache();
}

} // namespace

namespace Storage {

bool begin() {
  if (!LittleFS.begin(true)) {
    Serial.println("[Storage] ERROR: Failed to mount LittleFS");
    return false;
  }
  const auto st = getStats();
  Serial.printf("[Storage] LittleFS mounted (%u / %u bytes used)\n",
                static_cast<unsigned>(st.usedBytes),
                static_cast<unsigned>(st.totalBytes));
  if (!ensureDevicesFile()) {
    return false;
  }
  if (loadFromFlashToCache()) {
    Serial.println("[Storage] RAM cache warmed");
    return true;
  }
  return false;
}

StorageStats getStats() {
  StorageStats stats;
  stats.usedBytes = LittleFS.usedBytes();
  stats.totalBytes = LittleFS.totalBytes();
  return stats;
}

bool ensureDevicesFile() {
  if (LittleFS.exists(DEVICES_FILE_PATH)) {
    return true;
  }
  JsonDocument doc;
  doc["version"] = 1;
  doc["activeDeviceId"] = "dev-tv";
  JsonArray devices = doc["devices"].to<JsonArray>();
  JsonObject tv = devices.add<JsonObject>();
  tv["id"] = "dev-tv";
  tv["name"] = "Living Room TV";
  tv["type"] = "tv";
  tv["icon"] = "tv";
  tv["signals"].to<JsonArray>();

  Serial.println("[Storage] Creating default /devices.json");
  return saveDevices(doc);
}

bool loadDevices(JsonDocument& doc) {
  if (!ensureCache()) return false;
  doc.set(gCache);
  return true;
}

bool saveDevices(const JsonDocument& doc) {
  File f = LittleFS.open(DEVICES_TEMP_PATH, "w");
  if (!f) {
    Serial.println("[Storage] ERROR: Could not open temp file for write");
    return false;
  }
  if (serializeJson(doc, f) == 0) {
    Serial.println("[Storage] ERROR: Failed to serialize JSON");
    f.close();
    LittleFS.remove(DEVICES_TEMP_PATH);
    return false;
  }
  f.flush();
  f.close();

  if (LittleFS.exists(DEVICES_FILE_PATH)) {
    LittleFS.remove(DEVICES_FILE_PATH);
  }
  if (!LittleFS.rename(DEVICES_TEMP_PATH, DEVICES_FILE_PATH)) {
    return false;
  }

  gCache.set(doc);
  gCacheLoaded = true;
  return true;
}

bool addDevice(const String& name, const String& type, const String& icon, String& outId) {
  if (!ensureCache()) return false;
  JsonDocument doc;
  doc.set(gCache);
  JsonArray devices = doc["devices"].is<JsonArray>()
                        ? doc["devices"].as<JsonArray>()
                        : doc["devices"].to<JsonArray>();

  const String base = "dev-" + makeSlug(name);
  String id = base;
  int suffix = 2;
  while (deviceIdExists(devices, id)) {
    id = base + "-" + String(suffix++);
  }

  JsonObject dev = devices.add<JsonObject>();
  dev["id"] = id;
  dev["name"] = name;
  dev["type"] = type.length() ? type : "tv";
  dev["icon"] = icon.length() ? icon : "tv";
  dev["signals"].to<JsonArray>();

  if (devices.size() == 1 || strlen(doc["activeDeviceId"] | "") == 0) {
    doc["activeDeviceId"] = id;
  }

  if (!saveDevices(doc)) return false;
  outId = id;
  return true;
}

bool deleteDevice(const String& deviceId) {
  if (!ensureCache()) return false;
  JsonDocument doc;
  doc.set(gCache);
  JsonArray devices = doc["devices"].as<JsonArray>();
  bool removed = false;
  for (size_t i = 0; i < devices.size(); i++) {
    if (deviceId == (devices[i]["id"] | "")) {
      devices.remove(i);
      removed = true;
      break;
    }
  }
  if (!removed) return false;
  if (deviceId == (doc["activeDeviceId"] | "")) {
    doc["activeDeviceId"] = (devices.size() > 0) ? (devices[0]["id"] | "") : "";
  }
  return saveDevices(doc);
}

bool addSignal(const String& deviceId, JsonObjectConst signalObj, String& outId) {
  if (!ensureCache()) return false;
  JsonDocument doc;
  doc.set(gCache);
  JsonObject dev = findDeviceObj(doc["devices"].as<JsonArray>(), deviceId);
  if (dev.isNull()) return false;

  JsonArray signals = dev["signals"].is<JsonArray>()
                        ? dev["signals"].as<JsonArray>()
                        : dev["signals"].to<JsonArray>();

  const String name = signalObj["name"] | "Button";
  const String role = signalObj["role"] | "custom";

  if (role != "custom" && role.length() > 0) {
    for (size_t i = 0; i < signals.size(); ) {
      if (role == (signals[i]["role"] | "")) {
        signals.remove(i);
      } else {
        i++;
      }
    }
  }

  const String base = "sig-" + makeSlug(name);
  String id = base;
  int suffix = 2;
  while (signalIdExists(signals, id)) {
    id = base + "-" + String(suffix++);
  }

  JsonObject sig = signals.add<JsonObject>();
  sig["id"] = id;
  sig["name"] = name;
  sig["role"] = role;
  sig["protocol"] = signalObj["protocol"] | "UNKNOWN";
  sig["hex"] = signalObj["hex"] | "0x0";
  sig["bits"] = signalObj["bits"] | 0;
  sig["freqKhz"] = signalObj["freqKhz"] | IR_DEFAULT_FREQ_KHZ;
  sig["repeat"] = signalObj["repeat"] | 0;

  JsonArray rawOut = sig["raw"].to<JsonArray>();
  if (signalObj["raw"].is<JsonArrayConst>()) {
    for (JsonVariantConst v : signalObj["raw"].as<JsonArrayConst>()) {
      rawOut.add(v.as<uint16_t>());
    }
  }

  if (!saveDevices(doc)) return false;
  outId = id;
  return true;
}

bool updateSignal(const String& deviceId, const String& signalId, JsonObjectConst patchObj) {
  if (!ensureCache()) return false;
  JsonDocument doc;
  doc.set(gCache);
  JsonObject dev = findDeviceObj(doc["devices"].as<JsonArray>(), deviceId);
  if (dev.isNull()) return false;

  JsonArray signals = dev["signals"].as<JsonArray>();
  JsonObject target;
  for (JsonObject sig : signals) {
    if (signalId == (sig["id"] | "")) {
      target = sig;
      break;
    }
  }
  if (target.isNull()) return false;

  if (patchObj["name"].is<const char*>()) {
    target["name"] = patchObj["name"].as<const char*>();
  }
  if (patchObj["role"].is<const char*>()) {
    const String newRole = patchObj["role"].as<const char*>();
    if (newRole != "custom" && newRole.length() > 0) {
      for (JsonObject sig : signals) {
        if (signalId != (sig["id"] | "") && newRole == (sig["role"] | "")) {
          sig["role"] = "custom";
        }
      }
    }
    target["role"] = newRole;
  }
  if (patchObj["repeat"].is<int>()) {
    target["repeat"] = patchObj["repeat"].as<int>();
  }

  return saveDevices(doc);
}

bool deleteSignal(const String& deviceId, const String& signalId) {
  if (!ensureCache()) return false;
  JsonDocument doc;
  doc.set(gCache);
  JsonObject dev = findDeviceObj(doc["devices"].as<JsonArray>(), deviceId);
  if (dev.isNull()) return false;

  JsonArray signals = dev["signals"].as<JsonArray>();
  bool removed = false;
  for (size_t i = 0; i < signals.size(); i++) {
    if (signalId == (signals[i]["id"] | "")) {
      signals.remove(i);
      removed = true;
      break;
    }
  }
  if (!removed) return false;
  return saveDevices(doc);
}

bool findSignal(const String& deviceId, const String& signalId, JsonDocument& outDoc) {
  if (!ensureCache()) return false;
  JsonArrayConst devices = gCache["devices"].as<JsonArrayConst>();
  for (JsonObjectConst dev : devices) {
    if (deviceId == (dev["id"] | "")) {
      JsonArrayConst signals = dev["signals"].as<JsonArrayConst>();
      for (JsonObjectConst sig : signals) {
        if (signalId == (sig["id"] | "")) {
          outDoc.set(sig);
          return true;
        }
      }
      return false;
    }
  }
  return false;
}

bool findSignalFlexible(const String& deviceQuery,
                        const String& buttonQuery,
                        String& outDeviceId,
                        String& outSignalId,
                        JsonDocument& outDoc) {
  if (!ensureCache()) return false;
  JsonArrayConst devices = gCache["devices"].as<JsonArrayConst>();
  if (devices.size() == 0) return false;

  String targetDev = deviceQuery;
  targetDev.trim();
  if (targetDev.length() == 0) {
    targetDev = gCache["activeDeviceId"] | "";
  }

  JsonObjectConst matchedDev;
  for (JsonObjectConst dev : devices) {
    if (equalsIgnoreCaseStr(dev["id"] | "", targetDev) ||
        equalsIgnoreCaseStr(dev["name"] | "", targetDev)) {
      matchedDev = dev;
      break;
    }
  }
  if (matchedDev.isNull() && deviceQuery.length() == 0) {
    matchedDev = devices[0];
  }
  if (matchedDev.isNull()) return false;

  outDeviceId = matchedDev["id"] | "";
  JsonArrayConst signals = matchedDev["signals"].as<JsonArrayConst>();
  for (JsonObjectConst sig : signals) {
    if (equalsIgnoreCaseStr(sig["role"] | "", buttonQuery) ||
        equalsIgnoreCaseStr(sig["id"] | "", buttonQuery) ||
        equalsIgnoreCaseStr(sig["name"] | "", buttonQuery)) {
      outSignalId = sig["id"] | "";
      outDoc.set(sig);
      return true;
    }
  }
  return false;
}

} // namespace Storage
