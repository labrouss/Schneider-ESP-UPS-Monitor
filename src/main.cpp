// ESP8266 / ESP32-C3 monitor for Schneider Easy UPS 3S over Modbus (RS-485).
// Web dashboard, JSON API for Fudo, Prometheus /metrics, SSE live push, OTA.
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <ESPAsyncTCP.h>
#include <Updater.h>
#ifdef UPS_UART_SOFTSERIAL
#include <SoftwareSerial.h>
#define LOG_SERIAL Serial
static SoftwareSerial upsPort;
#else
#define LOG_SERIAL Serial1
#define upsPort Serial
#endif

#elif defined(ESP32)
#include <AsyncTCP.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <WiFi.h>
#ifdef UPS_UART_SOFTSERIAL
#error "UPS_UART_SOFTSERIAL is ESP8266-only; ESP32 uses hardware UART1 on any pins"
#endif
#define LOG_SERIAL Serial  // USB (CDC or USB-UART bridge, depending on board)
#define upsPort Serial1 // UART1 on UPS_RX_PIN / UPS_TX_PIN
#else
#error "Unsupported platform"
#endif

#include "platform.h"
#include "weblog.h"

// Everything logged goes to the serial port AND a RAM ring buffer (/log page).
#if defined(ESP32)
static char g_logBuf[8192];
#else
static char g_logBuf[3072];
#endif
static WebLog g_log(LOG_SERIAL, g_logBuf, sizeof(g_logBuf));
#define LOGS g_log

#include "config.h"
#include "modbus_client.h"
#include "settings.h"
#include "ups_model.h"
#include "ups_sim.h"
#include "web_pages.h"

// ---------------------------------------------------------------------------
static AsyncWebServer server(80);
static AsyncEventSource events("/events");
static ModbusClient mbc;
static ups::Snapshot snap;

static uint32_t g_polls = 0, g_errors = 0, g_consecFail = 0;
static uint32_t g_lastOkMs = 0, g_lastPollMs = 0;
[[maybe_unused]] static uint32_t g_lastStaticMs = 0;
static bool g_everOk = false;
static char g_lastError[72] = "";
static uint32_t g_restartAt = 0;

static bool g_apActive = false, g_otaStarted = false;
static uint32_t g_wifiStartMs = 0, g_staUpSince = 0;

#ifdef UPS_SIMULATE
static const bool SIMULATED = true;
#else
static const bool SIMULATED = false;
#endif

// --- Sinks -----------------------------------------------------------------
struct PrintSink : Sink {
  Print& p;
  explicit PrintSink(Print& pr) : p(pr) {}
  void write(const char* s, size_t n) override { p.write((const uint8_t*)s, n); }
};
struct StringSink : Sink {
  String& s;
  explicit StringSink(String& str) : s(str) {}
  void write(const char* d, size_t n) override { s.concat(d, n); }
};

// --- Helpers -----------------------------------------------------------------
static bool commOk() {
  if (!g_everOk || g_consecFail >= COMM_FAIL_THRESHOLD) return false;
  uint32_t maxAge = settings.pollMs * 3 > 15000 ? settings.pollMs * 3 : 15000;
  return millis() - g_lastOkMs < maxAge;
}

static ups::DeviceInfo deviceInfo() {
  static char ip[16], mac[18];
  strncpy(ip, WiFi.isConnected() ? WiFi.localIP().toString().c_str() : WiFi.softAPIP().toString().c_str(),
          sizeof(ip) - 1);
  strncpy(mac, WiFi.macAddress().c_str(), sizeof(mac) - 1);
  ups::DeviceInfo d;
  d.fwVersion = FW_VERSION;
  d.hostname = settings.hostname;
  d.ip = ip;
  d.mac = mac;
  d.rssi = WiFi.isConnected() ? WiFi.RSSI() : 0;
  d.uptimeS = millis() / 1000;
  d.freeHeap = ESP.getFreeHeap();
  d.simulated = SIMULATED;
  d.commOk = commOk();
  d.lastOkAgeS = g_everOk ? (int32_t)((millis() - g_lastOkMs) / 1000) : -1;
  d.polls = g_polls;
  d.errors = g_errors;
  d.consecutiveFail = g_consecFail;
  d.lastError = g_lastError;
  d.mbMode = settings.mbMode;
  d.mbBaud = settings.mbBaud;
  d.mbSlave = settings.mbSlave;
  d.pollMs = settings.pollMs;
  return d;
}

static bool adminAuth(AsyncWebServerRequest* r) {
  if (r->authenticate("admin", settings.adminPass)) return true;
  r->requestAuthentication("UPS Monitor");
  return false;
}

// Read endpoints: open unless an API token is configured.
static bool readAllowed(AsyncWebServerRequest* r) {
  if (!settings.apiToken[0]) return true;
  if (r->hasHeader("Authorization")) {
    String h = r->getHeader("Authorization")->value();
    if (h.startsWith("Bearer ") && h.substring(7) == settings.apiToken) return true;
  }
  if (r->hasParam("token") && r->getParam("token")->value() == settings.apiToken) return true;
  return r->authenticate("admin", settings.adminPass);
}
static bool readAuth(AsyncWebServerRequest* r) {
  if (readAllowed(r)) return true;
  r->requestAuthentication("UPS Monitor");
  return false;
}

// --- UART ----------------------------------------------------------------------
struct MbCfg {
  bool ascii;
  uint32_t baud;
  uint8_t dataBits;  // 7 | 8
  char parity;       // N | E | O
  uint8_t stopBits;  // 1 | 2
  uint8_t slave;
  bool swap;         // RX/TX pins swapped
};

// Pin swapping works where pins are assignable: ESP32 (GPIO matrix) and soft-serial.
#if defined(ESP32) || defined(UPS_UART_SOFTSERIAL)
static const bool CAN_SWAP = true;
#else
static const bool CAN_SWAP = false;  // ESP8266 hardware UART: fixed GPIO13/15
#endif

static MbCfg cfgFromSettings() {
  return MbCfg{settings.isAscii(), settings.mbBaud, settings.mbDataBits, settings.mbParity,
               settings.mbStopBits, settings.mbSlave, CAN_SWAP && settings.uartSwap};
}

static void applyUart(const MbCfg& m, uint16_t timeoutMs) {
  const bool p7 = m.dataBits == 7, s2 = m.stopBits == 2;
  const char par = m.parity;
#ifdef UPS_UART_SOFTSERIAL
  using namespace EspSoftwareSerial;
  Config c = p7 ? (par == 'E' ? (s2 ? SWSERIAL_7E2 : SWSERIAL_7E1)
                              : par == 'O' ? (s2 ? SWSERIAL_7O2 : SWSERIAL_7O1)
                                           : (s2 ? SWSERIAL_7N2 : SWSERIAL_7N1))
                : (par == 'E' ? (s2 ? SWSERIAL_8E2 : SWSERIAL_8E1)
                              : par == 'O' ? (s2 ? SWSERIAL_8O2 : SWSERIAL_8O1)
                                           : (s2 ? SWSERIAL_8N2 : SWSERIAL_8N1));
  upsPort.end();
  upsPort.begin(m.baud, c, m.swap ? UPS_SOFT_TX_PIN : UPS_SOFT_RX_PIN,
                m.swap ? UPS_SOFT_RX_PIN : UPS_SOFT_TX_PIN, false, 256);
#else
  SerialConfig c = p7 ? (par == 'E' ? (s2 ? SERIAL_7E2 : SERIAL_7E1)
                                    : par == 'O' ? (s2 ? SERIAL_7O2 : SERIAL_7O1)
                                                 : (s2 ? SERIAL_7N2 : SERIAL_7N1))
                      : (par == 'E' ? (s2 ? SERIAL_8E2 : SERIAL_8E1)
                                    : par == 'O' ? (s2 ? SERIAL_8O2 : SERIAL_8O1)
                                                 : (s2 ? SERIAL_8N2 : SERIAL_8N1));
#if defined(ESP8266)
  Serial.end();
  Serial.begin(m.baud, c);  // begin() resets pins to GPIO1/3 ...
  Serial.swap();            // ... so swap -> GPIO13 (RX) / GPIO15 (TX)
  Serial.setRxBufferSize(1024);
#else
  Serial1.end();
  Serial1.setRxBufferSize(1024);
  Serial1.begin(m.baud, c, m.swap ? UPS_TX_PIN : UPS_RX_PIN, m.swap ? UPS_RX_PIN : UPS_TX_PIN);
#endif
#endif
  const uint8_t bits = 1 + m.dataBits + (m.parity == 'N' ? 0 : 1) + m.stopBits;
  mbc.begin(&upsPort, m.ascii, m.baud, bits, UPS_DE_PIN, timeoutMs);
}

static void beginUart() { applyUart(cfgFromSettings(), settings.mbTimeoutMs); }

// --- Auto-detect ------------------------------------------------------------------
// Tries every mode / baud / character format / slave combination with a single
// 1-register read of 10000 and stops at the first device answer. Normal polling
// is paused while it runs. Driven one combination per loop() pass.
#if defined(ESP8266)
static const uint8_t SCAN_MAX = 100;  // RAM is tight on ESP8266 (covers slave 1 = 96 combos)
#else
static const uint8_t SCAN_MAX = 200;
#endif
static const uint16_t SCAN_TIMEOUT_MS = 600;
static struct {
  bool running = false, done = false, applied = false, found = false, apply = true;
  uint16_t idx = 0, total = 0;
  MbCfg combos[SCAN_MAX];
  MbCfg hit;
  char log[SCAN_MAX][72];
  uint16_t activity = 0;  // combos where any byte came back
  uint32_t startedMs = 0, endedMs = 0;
} g_scan;

static void fmtCfg(const MbCfg& m, char* out, size_t cap) {
  snprintf(out, cap, "%s %lu %u%c%u s%u%s", m.ascii ? "ascii" : "rtu", (unsigned long)m.baud,
           m.dataBits, m.parity, m.stopBits, m.slave, m.swap ? " pins-swapped" : "");
}

static void scanStart(bool apply) {
  static const uint32_t BAUDS[] = {9600, 19200, 4800, 2400, 38400};
  static const char* FMTS[] = {"8N1", "7E1", "7N2", "8E1", "7N1", "8N2", "7O1", "8O1"};
  uint8_t slaves[2] = {settings.mbSlave, 1};
  uint8_t nSlaves = settings.mbSlave == 1 ? 1 : 2;
  uint32_t bauds[6];
  uint8_t nb = 0;
  bauds[nb++] = settings.mbBaud;  // configured baud first
  for (uint32_t b : BAUDS)
    if (b != settings.mbBaud) bauds[nb++] = b;

  // pin orders: configured first, then swapped (where possible)
  bool swaps[2] = {CAN_SWAP && settings.uartSwap, !(CAN_SWAP && settings.uartSwap)};
  uint8_t nSwaps = CAN_SWAP ? 2 : 1;

  uint16_t n = 0;
  for (uint8_t si = 0; si < nSlaves; si++)
    for (uint8_t wi = 0; wi < nSwaps; wi++)
      for (uint8_t bi = 0; bi < nb; bi++)
        for (const char* f : FMTS)
          for (int mode = 0; mode < 2 && n < SCAN_MAX; mode++) {
            // configured mode first
            bool ascii = (mode == 0) ? settings.isAscii() : !settings.isAscii();
            g_scan.combos[n++] = MbCfg{ascii, bauds[bi], (uint8_t)(f[0] - '0'), f[1],
                                       (uint8_t)(f[2] - '0'), slaves[si], swaps[wi]};
          }
  g_scan.total = n;
  g_scan.idx = 0;
  g_scan.running = true;
  g_scan.done = g_scan.found = g_scan.applied = false;
  g_scan.apply = apply;
  g_scan.activity = 0;
  g_scan.startedMs = millis();
  g_scan.endedMs = 0;
  LOGS.printf("[scan] start: %u combinations\n", n);
}

static void scanFinish() {
  g_scan.running = false;
  g_scan.done = true;
  g_scan.endedMs = millis();
  if (g_scan.found && g_scan.apply) {
    const MbCfg& h = g_scan.hit;
    strncpy(settings.mbMode, h.ascii ? "ascii" : "rtu", sizeof(settings.mbMode) - 1);
    settings.mbBaud = h.baud;
    settings.mbDataBits = h.dataBits;
    settings.mbParity = h.parity;
    settings.mbStopBits = h.stopBits;
    settings.mbSlave = h.slave;
    settings.uartSwap = h.swap;
    g_scan.applied = settings.save();
  }
  beginUart();  // back to (possibly updated) settings
  g_consecFail = 0;
  g_lastError[0] = 0;
  g_lastPollMs = 0;  // poll right away
  LOGS.printf("[scan] done: %s\n", g_scan.found ? "FOUND" : "nothing answered");
}

static void scanStep() {
  if (g_scan.idx >= g_scan.total) return scanFinish();
  const uint16_t i = g_scan.idx++;
  const MbCfg& m = g_scan.combos[i];
  applyUart(m, SCAN_TIMEOUT_MS);
  delay(30);
  uint16_t reg = 0;
  uint8_t exc = 0;
  mb::Result r = mbc.readHoldingOnce(m.slave, ups::DYN_START, 1, &reg, &exc);
  size_t rx = mbc.lastRxBytes();
  if (rx) g_scan.activity++;
  char c[44];
  fmtCfg(m, c, sizeof(c));
  if (r == mb::ERR_EXCEPTION)
    snprintf(g_scan.log[i], sizeof(g_scan.log[i]), "%s: exception %u (%u B)", c, exc, (unsigned)rx);
  else
    snprintf(g_scan.log[i], sizeof(g_scan.log[i]), "%s: %s (%u B)", c, mb::resultName(r), (unsigned)rx);
  LOGS.printf("[scan] %s\n", g_scan.log[i]);
  // OK or a Modbus exception both prove the framing/mode/baud/slave are right.
  if (r == mb::OK || r == mb::ERR_EXCEPTION) {
    g_scan.found = true;
    g_scan.hit = m;
    scanFinish();
  }
}

static void scanJson(Sink& o) {
  o.printf("{\"running\":%s,\"done\":%s,\"found\":%s,\"applied\":%s,\"tried\":%u,\"total\":%u,"
           "\"activity\":%u,\"elapsed_s\":%lu,",
           g_scan.running ? "true" : "false", g_scan.done ? "true" : "false",
           g_scan.found ? "true" : "false", g_scan.applied ? "true" : "false", g_scan.idx,
           g_scan.total, g_scan.activity,
           (unsigned long)(((g_scan.running ? millis() : g_scan.endedMs) - g_scan.startedMs) / 1000));
  char c[44] = "";
  if (g_scan.found) {
    const MbCfg& h = g_scan.hit;
    o.printf("\"result\":{\"mode\":\"%s\",\"baud\":%lu,\"databits\":%u,\"parity\":\"%c\","
             "\"stopbits\":%u,\"slave\":%u,\"swap\":%s},",
             h.ascii ? "ascii" : "rtu", (unsigned long)h.baud, h.dataBits, h.parity, h.stopBits,
             h.slave, h.swap ? "true" : "false");
  } else {
    o.puts("\"result\":null,");
  }
  if (g_scan.running && g_scan.idx < g_scan.total) fmtCfg(g_scan.combos[g_scan.idx], c, sizeof(c));
  o.puts("\"current\":");
  o.jstr(c);
  o.puts(",\"log\":[");
  for (uint16_t i = 0; i < g_scan.idx && i < g_scan.total; i++) {
    if (i) o.puts(",");
    o.jstr(g_scan.log[i]);
  }
  o.puts("]}");
}

// --- Polling ---------------------------------------------------------------------
[[maybe_unused]] static void setError(const char* block, mb::Result r, uint8_t exc) {
  if (r == mb::ERR_EXCEPTION)
    snprintf(g_lastError, sizeof(g_lastError), "%s: modbus exception %u", block, exc);
  else
    snprintf(g_lastError, sizeof(g_lastError), "%s: %s", block, mb::resultName(r));
}

static void pollUps() {
  g_polls++;
#ifdef UPS_SIMULATE
  ups::simulate(snap, millis());
  g_lastOkMs = millis();
  g_everOk = true;
  g_consecFail = 0;
  return;
#else
  static uint16_t buf[ups::DYN_COUNT];
  uint8_t exc = 0;
  const uint8_t slave = settings.mbSlave;

  mb::Result r = mbc.readHolding(slave, ups::DYN_START, ups::DYN_COUNT, buf, &exc);
  if (r != mb::OK) {
    setError("measurements", r, exc);
    goto fail;
  }
  memcpy(snap.dyn, buf, sizeof(snap.dyn));
  snap.haveDyn = true;

  r = mbc.readHolding(slave, ups::ST_START, ups::ST_COUNT, buf, &exc);
  if (r != mb::OK) {
    setError("status", r, exc);
    goto fail;
  }
  memcpy(snap.st, buf, sizeof(snap.st));
  snap.haveSt = true;

  if (!snap.haveStat || millis() - g_lastStaticMs > STATIC_REFRESH_MS) {
    r = mbc.readHolding(slave, ups::STAT_START, ups::STAT_COUNT, buf, &exc);
    if (r == mb::OK) {
      memcpy(snap.stat, buf, sizeof(snap.stat));
      snap.haveStat = true;
      g_lastStaticMs = millis();
    } else {
      setError("identity", r, exc);  // not fatal for the cycle
    }
  }
  g_lastOkMs = millis();
  g_everOk = true;
  g_consecFail = 0;
  return;

fail:
  g_errors++;
  g_consecFail++;
  LOGS.printf("[poll] %s\n", g_lastError);
#endif
}

static void pushEvents() {
  if (!events.count()) return;
  String body;
  body.reserve(1800);
  StringSink s(body);
  ups::writeStatusJson(s, snap, deviceInfo());
  events.send(body.c_str(), "status", millis());
}

// --- Wi-Fi -----------------------------------------------------------------------------
static void startAp() {
  if (g_apActive) return;
  char ssid[32];
  snprintf(ssid, sizeof(ssid), "UPS-Monitor-%04X", (unsigned)chipId16());
  const char* pass = strlen(settings.adminPass) >= 8 ? settings.adminPass : DEFAULT_ADMIN_PASS;
  WiFi.mode(settings.wifiSsid[0] ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(ssid, pass);
  g_apActive = true;
  LOGS.printf("[wifi] setup AP '%s' at %s\n", ssid, WiFi.softAPIP().toString().c_str());
}

static void startWifi() {
  WiFi.persistent(false);
  setWifiHostname(settings.hostname);
  WiFi.setAutoReconnect(true);
  if (!settings.wifiSsid[0]) {
    startAp();
    return;
  }
  WiFi.mode(WIFI_STA);
  IPAddress ip, gw, sn, dns;
  if (ip.fromString(settings.ip) && gw.fromString(settings.gateway) && sn.fromString(settings.subnet)) {
    if (!dns.fromString(settings.dns)) dns = gw;
    WiFi.config(ip, gw, sn, dns);
  }
  WiFi.begin(settings.wifiSsid, settings.wifiPass);
  g_wifiStartMs = millis();
}

static void startOta() {
  if (g_otaStarted) return;
  ArduinoOTA.setHostname(settings.hostname);
  ArduinoOTA.setPassword(settings.adminPass);
  ArduinoOTA.onStart([]() { LOGS.println("[ota] start"); });
  ArduinoOTA.onError([](ota_error_t e) { LOGS.printf("[ota] error %u\n", e); });
  ArduinoOTA.begin();  // also starts mDNS
  MDNS.addService("http", "tcp", 80);
  g_otaStarted = true;
}

static void wifiLoop() {
  if (WiFi.isConnected()) {
    if (!g_staUpSince) {
      g_staUpSince = millis();
      LOGS.printf("[wifi] connected %s (%d dBm)\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
      startOta();
    }
    if (g_apActive && millis() - g_staUpSince > AP_LINGER_AFTER_STA_MS) {
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      g_apActive = false;
      LOGS.println("[wifi] setup AP stopped");
    }
  } else {
    g_staUpSince = 0;
    if (!g_apActive && settings.wifiSsid[0] && millis() - g_wifiStartMs > WIFI_CONNECT_TIMEOUT_MS)
      startAp();
  }
  if (g_apActive) startOta();
}

// --- HTTP ----------------------------------------------------------------------------------
static void sendWriter(AsyncWebServerRequest* r, const char* type,
                       void (*fn)(Sink&, const ups::Snapshot&, const ups::DeviceInfo&)) {
  AsyncResponseStream* res = r->beginResponseStream(type);
  res->addHeader("Cache-Control", "no-store");
  res->addHeader("Access-Control-Allow-Origin", "*");
  PrintSink s(*res);
  fn(s, snap, deviceInfo());
  r->send(res);
}

static void configJson(AsyncWebServerRequest* r) {
  AsyncResponseStream* res = r->beginResponseStream("application/json");
  PrintSink s(*res);
  s.puts("{\"wifi_ssid\":");
  s.jstr(settings.wifiSsid);
  s.puts(",\"hostname\":");
  s.jstr(settings.hostname);
  s.puts(",\"api_token\":");
  s.jstr(settings.apiToken);
  s.puts(",\"ip\":");
  s.jstr(settings.ip);
  s.puts(",\"gateway\":");
  s.jstr(settings.gateway);
  s.puts(",\"subnet\":");
  s.jstr(settings.subnet);
  s.puts(",\"dns\":");
  s.jstr(settings.dns);
  s.printf(",\"mb_mode\":\"%s\",\"mb_baud\":%lu,\"mb_parity\":\"%c\",\"mb_databits\":%u,"
           "\"mb_stopbits\":%u,\"mb_slave\":%u,\"mb_timeout_ms\":%u,\"poll_ms\":%lu,"
           "\"uart_swap\":%s,\"can_swap\":%s}",
           settings.mbMode, (unsigned long)settings.mbBaud, settings.mbParity, settings.mbDataBits,
           settings.mbStopBits, settings.mbSlave, settings.mbTimeoutMs,
           (unsigned long)settings.pollMs, settings.uartSwap ? "true" : "false",
           CAN_SWAP ? "true" : "false");
  r->send(res);
}

static void copyParam(AsyncWebServerRequest* r, const char* name, char* dst, size_t cap) {
  if (!r->hasParam(name, true)) return;
  String v = r->getParam(name, true)->value();
  v.trim();
  strncpy(dst, v.c_str(), cap - 1);
  dst[cap - 1] = 0;
}
static long numParam(AsyncWebServerRequest* r, const char* name, long def) {
  return r->hasParam(name, true) ? r->getParam(name, true)->value().toInt() : def;
}

static void saveConfig(AsyncWebServerRequest* r) {
  Settings n = settings;
  copyParam(r, "wifi_ssid", n.wifiSsid, sizeof(n.wifiSsid));
  copyParam(r, "wifi_pass", n.wifiPass, sizeof(n.wifiPass));
  copyParam(r, "hostname", n.hostname, sizeof(n.hostname));
  copyParam(r, "api_token", n.apiToken, sizeof(n.apiToken));
  copyParam(r, "ip", n.ip, sizeof(n.ip));
  copyParam(r, "gateway", n.gateway, sizeof(n.gateway));
  copyParam(r, "subnet", n.subnet, sizeof(n.subnet));
  copyParam(r, "dns", n.dns, sizeof(n.dns));
  copyParam(r, "mb_mode", n.mbMode, sizeof(n.mbMode));
  if (r->hasParam("admin_pass", true)) {
    String p = r->getParam("admin_pass", true)->value();
    if (p.length() > 0 && p.length() < 8) return r->send(400, "text/plain", "admin password must be >= 8 chars");
    if (p.length()) copyParam(r, "admin_pass", n.adminPass, sizeof(n.adminPass));
  }
  n.mbBaud = numParam(r, "mb_baud", n.mbBaud);
  n.mbDataBits = numParam(r, "mb_databits", n.mbDataBits) == 7 ? 7 : 8;
  n.mbStopBits = numParam(r, "mb_stopbits", n.mbStopBits) == 2 ? 2 : 1;
  n.mbSlave = constrain(numParam(r, "mb_slave", n.mbSlave), 1, 247);
  n.mbTimeoutMs = constrain(numParam(r, "mb_timeout_ms", n.mbTimeoutMs), 100, 5000);
  n.pollMs = constrain(numParam(r, "poll_ms", n.pollMs), 1000, 600000);
  if (r->hasParam("mb_parity", true)) {
    char c = r->getParam("mb_parity", true)->value()[0];
    n.mbParity = (c == 'E' || c == 'O') ? c : 'N';
  }
  n.uartSwap = r->hasParam("uart_swap", true) && r->getParam("uart_swap", true)->value() == "1";
  if (strcmp(n.mbMode, "rtu") && strcmp(n.mbMode, "ascii")) return r->send(400, "text/plain", "bad mb_mode");
  if (n.mbBaud < 1200 || n.mbBaud > 115200) return r->send(400, "text/plain", "bad baud");
  if (!n.hostname[0]) strcpy(n.hostname, DEFAULT_HOSTNAME);
  settings = n;
  if (!settings.save()) return r->send(500, "text/plain", "save failed");
  r->send(200, "text/plain", "saved");
  g_restartAt = millis() + 1500;
}

static void setupHttp() {
  server.on("/", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!readAuth(r)) return;
    r->send(200, "text/html", (const uint8_t*)PAGE_DASHBOARD, strlen_P(PAGE_DASHBOARD));
  });
  server.on("/config", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!adminAuth(r)) return;
    r->send(200, "text/html", (const uint8_t*)PAGE_CONFIG, strlen_P(PAGE_CONFIG));
  });
  server.on("/api/status", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!readAuth(r)) return;
    bool flat = r->hasParam("flat") && r->getParam("flat")->value() != "0";
    sendWriter(r, "application/json", flat ? ups::writeFlatJson : ups::writeStatusJson);
  });
  server.on("/metrics", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!readAuth(r)) return;
    sendWriter(r, "text/plain; version=0.0.4; charset=utf-8", ups::writePrometheus);
  });
  server.on("/api/health", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!readAuth(r)) return;
    AsyncResponseStream* res = r->beginResponseStream("application/json");
    PrintSink s(*res);
    ups::writeHealthJson(s, deviceInfo());
    r->send(res);
  });
  server.on("/api/meta", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!readAuth(r)) return;
    char b[96];
    snprintf(b, sizeof(b), "{\"default_password\":%s,\"token_required\":%s,\"simulated\":%s}",
             settings.defaultPassword() ? "true" : "false", settings.apiToken[0] ? "true" : "false",
             SIMULATED ? "true" : "false");
    r->send(200, "application/json", b);
  });
  server.on("/api/config", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (adminAuth(r)) configJson(r);
  });
  server.on("/api/config", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (adminAuth(r)) saveConfig(r);
  });
  server.on("/api/scan", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!adminAuth(r)) return;
    if (g_scan.running) return r->send(409, "text/plain", "scan already running");
    bool apply = !(r->hasParam("apply", true) && r->getParam("apply", true)->value() == "0");
    scanStart(apply);
    r->send(202, "text/plain", "scan started");
  });
  server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!adminAuth(r)) return;
    AsyncResponseStream* res = r->beginResponseStream("application/json");
    PrintSink s(*res);
    scanJson(s);
    r->send(res);
  });
  server.on("/api/scan/stop", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!adminAuth(r)) return;
    if (g_scan.running) scanFinish();
    r->send(200, "text/plain", "stopped");
  });
  server.on("/log", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!readAuth(r)) return;
    r->send(200, "text/html", (const uint8_t*)PAGE_LOG, strlen_P(PAGE_LOG));
  });
  server.on("/api/log", HTTP_GET, [](AsyncWebServerRequest* r) {
    if (!readAuth(r)) return;
    uint32_t since = r->hasParam("since") ? strtoul(r->getParam("since")->value().c_str(), nullptr, 10) : 0;
    char* tmp = (char*)malloc(g_log.capacity());
    if (!tmp) return r->send(503, "text/plain", "low memory");
    size_t n = 0;
    bool reset = false, truncated = false;
    uint32_t seq = g_log.read(since, tmp, g_log.capacity(), &n, &reset, &truncated);
    AsyncResponseStream* res = r->beginResponseStream("application/json");
    res->addHeader("Cache-Control", "no-store");
    PrintSink s(*res);
    s.printf("{\"seq\":%lu,\"reset\":%s,\"truncated\":%s,\"trace\":%s,\"text\":", (unsigned long)seq,
             reset ? "true" : "false", truncated ? "true" : "false", mbc.tracing() ? "true" : "false");
    // JSON-escape the chunk
    s.write("\"", 1);
    for (size_t i = 0; i < n; i++) {
      char c = tmp[i];
      if (c == '"' || c == '\\') { char e[2] = {'\\', c}; s.write(e, 2); }
      else if (c == '\n') s.write("\\n", 2);
      else if ((unsigned char)c < 0x20) s.printf("\\u%04x", (unsigned)(unsigned char)c);
      else s.write(&c, 1);
    }
    s.write("\"}", 2);
    free(tmp);
    r->send(res);
  });
  server.on("/api/log/trace", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!adminAuth(r)) return;
    bool on = r->hasParam("on", true) && r->getParam("on", true)->value() == "1";
    mbc.setTrace(on ? &g_log : nullptr);
    LOGS.printf("[log] Modbus trace %s\n", on ? "ON" : "OFF");
    r->send(200, "text/plain", on ? "trace on" : "trace off");
  });
  server.on("/api/reboot", HTTP_POST, [](AsyncWebServerRequest* r) {
    if (!adminAuth(r)) return;
    r->send(200, "text/plain", "rebooting");
    g_restartAt = millis() + 500;
  });
  server.on(
      "/update", HTTP_POST,
      [](AsyncWebServerRequest* r) {
        if (!adminAuth(r)) return;
        bool ok = !Update.hasError();
        r->send(ok ? 200 : 500, "text/plain", ok ? "Update OK — rebooting" : "Update FAILED");
        if (ok) g_restartAt = millis() + 1500;
      },
      [](AsyncWebServerRequest* r, const String&, size_t index, uint8_t* data, size_t len, bool final) {
        if (!r->authenticate("admin", settings.adminPass)) return;
        if (!index) {
          LOGS.println("[update] start");
          if (!otaBegin()) Update.printError(LOGS);
        }
        if (!Update.hasError() && Update.write(data, len) != len) Update.printError(LOGS);
        if (final && !Update.end(true)) Update.printError(LOGS);
      });

  events.setFilter([](AsyncWebServerRequest* r) { return readAllowed(r); });
  events.onConnect([](AsyncEventSourceClient* c) { c->send("hello", "hello", millis(), 5000); });
  server.addHandler(&events);
  server.onNotFound([](AsyncWebServerRequest* r) { r->send(404, "text/plain", "not found"); });
  server.begin();
}

// --- Arduino ------------------------------------------------------------------------
void setup() {
#if defined(ESP32) || defined(UPS_UART_SOFTSERIAL)
  Serial.begin(LOG_BAUD);
#if defined(ESP32) && ARDUINO_USB_CDC_ON_BOOT
  Serial.setTxTimeoutMs(0);  // never block when no USB host is attached
#endif
#else
  Serial1.begin(LOG_BAUD);  // GPIO2 / D4
#endif
  LOGS.printf("\n[boot] UPS monitor %s on %s%s\n", FW_VERSION, PLATFORM_NAME,
              SIMULATED ? " (SIMULATION)" : "");
  if (!LittleFS.begin()) {
    LOGS.println("[fs] mount failed, formatting");
    LittleFS.format();
    LittleFS.begin();
  }
  if (!settings.load()) LOGS.println("[cfg] no settings file, using defaults");
  beginUart();
  LOGS.printf("[mb] %s %lu %u%c%u slave %u%s\n", settings.mbMode, (unsigned long)settings.mbBaud,
              settings.mbDataBits, settings.mbParity, settings.mbStopBits, settings.mbSlave,
              (CAN_SWAP && settings.uartSwap) ? " (RX/TX pins swapped)" : "");
  startWifi();
  setupHttp();
}

void loop() {
  wifiLoop();
  if (g_otaStarted) {
    ArduinoOTA.handle();
    mdnsLoop();
  }
  if (g_scan.running) {
    scanStep();
  } else if (millis() - g_lastPollMs >= settings.pollMs || g_polls == 0) {
    g_lastPollMs = millis();
    pollUps();
    pushEvents();
  }
  if (g_restartAt && (int32_t)(millis() - g_restartAt) >= 0) ESP.restart();
}
