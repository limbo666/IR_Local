#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>

struct StorageStats {
  size_t usedBytes = 0;
  size_t totalBytes = 0;
};

// Persistent LittleFS storage with in-memory JSON cache for fast (~<1ms) IR lookups.
namespace Storage {

bool begin();
StorageStats getStats();

// Ensures /devices.json exists (seeded with default empty TV device if missing).
bool ensureDevicesFile();

// Loads /devices.json (from RAM cache when loaded).
bool loadDevices(JsonDocument& doc);

// Safely writes doc to /devices.tmp, replaces /devices.json, and updates RAM cache.
bool saveDevices(const JsonDocument& doc);

// Device CRUD
bool addDevice(const String& name, const String& type, const String& icon, String& outId);
bool deleteDevice(const String& deviceId);

// Signal CRUD
bool addSignal(const String& deviceId, JsonObjectConst signalObj, String& outId);
bool updateSignal(const String& deviceId, const String& signalId, JsonObjectConst patchObj);
bool deleteSignal(const String& deviceId, const String& signalId);

// Fast cached lookup by exact deviceId + signalId
bool findSignal(const String& deviceId, const String& signalId, JsonDocument& outDoc);

// External trigger lookup: matches device by id/name (or activeDeviceId if empty),
// and button by role/name/id (case-insensitive).
bool findSignalFlexible(const String& deviceQuery,
                        const String& buttonQuery,
                        String& outDeviceId,
                        String& outSignalId,
                        JsonDocument& outDoc);

} // namespace Storage
