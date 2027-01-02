#pragma once

#include <Arduino.h>

// HTTP static file server + REST API.
namespace WebUi {

void begin(const char* wifiMode, const String& ipAddress);
void loop();

void addLog(const String& message);
void setOtaStatus(bool ready, const String& lastError);
void setWifiDiscStats(uint32_t count, int lastReason, const char* lastReasonName);

} // namespace WebUi
