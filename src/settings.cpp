#include "settings.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

#include "config.h"

Settings settings;

static const char* PATH = "/settings.json";

static void copyStr(char* dst, size_t cap, const char* src) {
  strncpy(dst, src ? src : "", cap - 1);
  dst[cap - 1] = 0;
}

void Settings::setDefaults() {
  *this = Settings();
  copyStr(hostname, sizeof(hostname), DEFAULT_HOSTNAME);
  copyStr(adminPass, sizeof(adminPass), DEFAULT_ADMIN_PASS);
  copyStr(mbMode, sizeof(mbMode), DEFAULT_MB_MODE);
  mbBaud = DEFAULT_MB_BAUD;
  mbParity = DEFAULT_MB_PARITY;
  mbDataBits = DEFAULT_MB_DATABITS;
  mbStopBits = DEFAULT_MB_STOPBITS;
  mbSlave = DEFAULT_MB_SLAVE;
  mbTimeoutMs = DEFAULT_MB_TIMEOUT_MS;
  pollMs = DEFAULT_POLL_MS;
}

bool Settings::defaultPassword() const { return strcmp(adminPass, DEFAULT_ADMIN_PASS) == 0; }

bool Settings::load() {
  setDefaults();
  File f = LittleFS.open(PATH, "r");
  if (!f) return false;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, f);
  f.close();
  if (err) return false;

  copyStr(wifiSsid, sizeof(wifiSsid), doc["wifi_ssid"] | "");
  copyStr(wifiPass, sizeof(wifiPass), doc["wifi_pass"] | "");
  copyStr(hostname, sizeof(hostname), doc["hostname"] | DEFAULT_HOSTNAME);
  copyStr(adminPass, sizeof(adminPass), doc["admin_pass"] | DEFAULT_ADMIN_PASS);
  copyStr(apiToken, sizeof(apiToken), doc["api_token"] | "");
  copyStr(ip, sizeof(ip), doc["ip"] | "");
  copyStr(gateway, sizeof(gateway), doc["gateway"] | "");
  copyStr(subnet, sizeof(subnet), doc["subnet"] | "");
  copyStr(dns, sizeof(dns), doc["dns"] | "");
  copyStr(mbMode, sizeof(mbMode), doc["mb_mode"] | DEFAULT_MB_MODE);
  mbBaud = doc["mb_baud"] | (uint32_t)DEFAULT_MB_BAUD;
  const char* par = doc["mb_parity"] | "N";
  mbParity = (par[0] == 'E' || par[0] == 'O') ? par[0] : 'N';
  mbDataBits = (doc["mb_databits"] | 8) == 7 ? 7 : 8;
  mbStopBits = (doc["mb_stopbits"] | 1) == 2 ? 2 : 1;
  mbSlave = doc["mb_slave"] | DEFAULT_MB_SLAVE;
  mbTimeoutMs = doc["mb_timeout_ms"] | DEFAULT_MB_TIMEOUT_MS;
  pollMs = doc["poll_ms"] | (uint32_t)DEFAULT_POLL_MS;
  uartSwap = doc["uart_swap"] | false;
  // v1.3 flipped the ESP32 default pins (TX=IO4, RX=IO5). Settings saved before
  // that (no "pins_v") meant the opposite, so invert to keep the same physical pins.
#if defined(ESP32)
  if ((doc["pins_v"] | 1) < 2) uartSwap = !uartSwap;
#endif

  if (strcmp(mbMode, "rtu") != 0 && strcmp(mbMode, "ascii") != 0) copyStr(mbMode, sizeof(mbMode), "ascii");
  if (pollMs < 1000) pollMs = 1000;
  if (mbTimeoutMs < 100) mbTimeoutMs = 100;
  if (mbSlave < 1 || mbSlave > 247) mbSlave = 1;
  return true;
}

bool Settings::save() const {
  JsonDocument doc;
  doc["wifi_ssid"] = wifiSsid;
  doc["wifi_pass"] = wifiPass;
  doc["hostname"] = hostname;
  doc["admin_pass"] = adminPass;
  doc["api_token"] = apiToken;
  doc["ip"] = ip;
  doc["gateway"] = gateway;
  doc["subnet"] = subnet;
  doc["dns"] = dns;
  doc["mb_mode"] = mbMode;
  doc["mb_baud"] = mbBaud;
  char par[2] = {mbParity, 0};
  doc["mb_parity"] = par;
  doc["mb_databits"] = mbDataBits;
  doc["mb_stopbits"] = mbStopBits;
  doc["mb_slave"] = mbSlave;
  doc["mb_timeout_ms"] = mbTimeoutMs;
  doc["poll_ms"] = pollMs;
  doc["uart_swap"] = uartSwap;
  doc["pins_v"] = 2;
  File f = LittleFS.open(PATH, "w");
  if (!f) return false;
  size_t n = serializeJson(doc, f);
  f.close();
  return n > 0;
}
