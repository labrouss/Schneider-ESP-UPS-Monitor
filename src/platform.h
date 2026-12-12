// platform.h — the handful of calls that differ between ESP8266 and ESP32.
#pragma once
#include <Arduino.h>

#if defined(ESP8266)
#define PLATFORM_NAME "ESP8266"
inline uint32_t chipId16() { return ESP.getChipId() & 0xFFFF; }
inline void setWifiHostname(const char* h) { WiFi.hostname(h); }
inline void mdnsLoop() { MDNS.update(); }
inline bool otaBegin() {
  Update.runAsync(true);
  uint32_t maxSpace = (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000;
  return Update.begin(maxSpace);
}
#elif defined(ESP32)
#if defined(CONFIG_IDF_TARGET_ESP32C3)
#define PLATFORM_NAME "ESP32-C3"
#else
#define PLATFORM_NAME "ESP32"
#endif
inline uint32_t chipId16() { return (uint32_t)(ESP.getEfuseMac() >> 32) & 0xFFFF; }
inline void setWifiHostname(const char* h) { WiFi.setHostname(h); }
inline void mdnsLoop() {}
inline bool otaBegin() { return Update.begin(UPDATE_SIZE_UNKNOWN); }
#endif
