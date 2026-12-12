#include "ups_model.h"

#include <string.h>

namespace ups {

// ---------------------------------------------------------------------------
// Status register semantics (ST block, 10108..10141)
// ---------------------------------------------------------------------------
const AlarmDef ALARMS[] = {
    {2, 1, SEV_CRIT, "battery_disconnected", "Battery not connected"},
    {3, 0, SEV_WARN, "maintenance_bypass_closed", "Maintenance bypass breaker closed"},
    {4, 0, SEV_CRIT, "epo_active", "Emergency power off active"},
    {6, 0, SEV_CRIT, "input_fail", "Input (mains) voltage failure"},
    {7, 0, SEV_WARN, "bypass_sequence_incorrect", "Bypass phase sequence incorrect"},
    {8, 0, SEV_WARN, "bypass_out_of_tolerance", "Bypass voltage out of tolerance"},
    {9, 0, SEV_WARN, "bypass_abnormal", "Bypass abnormal"},
    {10, 0, SEV_CRIT, "bypass_overload", "Bypass overload"},
    {11, 0, SEV_CRIT, "bypass_overload_timeout", "Bypass overload timeout"},
    {12, 0, SEV_WARN, "bypass_untrack", "Bypass not tracked (sync lost)"},
    {13, 0, SEV_WARN, "bypass_transfer_limit", "Transfer-to-bypass limit reached"},
    {14, 0, SEV_CRIT, "output_shorted", "Output short circuit"},
    {15, 0, SEV_CRIT, "battery_eod", "Battery end of discharge"},
    {18, 0, SEV_WARN, "manual_bypass", "Manual transfer to bypass"},
    {19, 0, SEV_CRIT, "battery_low", "Battery voltage low"},
    {20, 0, SEV_CRIT, "battery_wiring_incorrect", "Battery wiring incorrect"},
    {23, 0, SEV_CRIT, "input_neutral_lost", "Input neutral lost"},
    {24, 0, SEV_WARN, "eod_inhibited", "EOD system shutdown inhibited"},
    {25, 0, SEV_CRIT, "rectifier_inoperable", "Rectifier inoperable"},
    {26, 0, SEV_CRIT, "inverter_inoperable", "Inverter inoperable"},
    {27, 0, SEV_CRIT, "rectifier_overtemp", "Rectifier over temperature"},
    {28, 0, SEV_WARN, "fan_inoperable", "Fan inoperable"},
    {29, 0, SEV_CRIT, "inverter_overload", "Inverter overload"},
    {30, 0, SEV_CRIT, "inverter_overload_timeout", "Inverter overload timeout"},
    {31, 0, SEV_CRIT, "inverter_overtemp", "Inverter over temperature"},
    {32, 0, SEV_CRIT, "inverter_protect", "Inverter protection active"},
    {33, 0, SEV_WARN, "manual_shutdown", "Manual shutdown"},
};
const uint8_t ALARM_COUNT = sizeof(ALARMS) / sizeof(ALARMS[0]);

static const char* const E_LOAD[] = {"none", "ups", "bypass"};
static const char* const E_BATT[] = {"inactive", "float", "boost", "discharge"};
static const char* const E_GEN[] = {"disconnected", "connected"};
static const char* const E_TEST[] = {"none", "success", "not_completed", "testing"};
static const char* const E_MAINT[] = {"none", "success", "not_completed", "running"};
static const char* const E_PWR[] = {"off", "soft_start", "active"};

const EnumDef ENUMS[] = {
    {0, "load_source", E_LOAD, 3},
    {1, "battery_state", E_BATT, 4},
    {5, "generator_input", E_GEN, 2},
    {16, "battery_test_result", E_TEST, 4},
    {17, "battery_maintain_result", E_MAINT, 4},
    {21, "rectifier_state", E_PWR, 3},
    {22, "inverter_state", E_PWR, 3},
};
const uint8_t ENUM_COUNT = sizeof(ENUMS) / sizeof(ENUMS[0]);

static const char* enumName(const EnumDef& e, uint16_t v) {
  return v < e.count ? e.names[v] : "unknown";
}

static const char* sevName(Severity s) {
  return s == SEV_CRIT ? "critical" : s == SEV_WARN ? "warning" : "info";
}

// ---------------------------------------------------------------------------
// Snapshot helpers
// ---------------------------------------------------------------------------
uint8_t Snapshot::inputPhases() const {
  if (!haveStat) return 3;
  uint16_t t = stat[UPS_TYPE];
  return (t == 3 || t == 4) ? 1 : 3;
}
uint8_t Snapshot::outputPhases() const {
  if (!haveStat) return 3;
  uint16_t t = stat[UPS_TYPE];
  return (t == 2 || t == 3) ? 1 : 3;
}
const char* Snapshot::typeName() const {
  if (!haveStat) return "unknown";
  switch (stat[UPS_TYPE]) {
    case 1: return "3in-3out";
    case 2: return "3in-1out";
    case 3: return "1in-1out";
    case 4: return "1in-3out";
  }
  return "unknown";
}

// Registers hold two ASCII chars each (high byte first). If anything is not
// printable we fall back to hex so nothing is silently lost.
static void regsToString(const uint16_t* r, int n, char* out, int cap) {
  bool printable = true;
  int len = 0;
  for (int i = 0; i < n; i++) {
    uint8_t c[2] = {(uint8_t)(r[i] >> 8), (uint8_t)(r[i] & 0xFF)};
    for (uint8_t ch : c) {
      if (ch == 0) continue;
      if (ch < 0x20 || ch > 0x7E) printable = false;
    }
  }
  if (printable) {
    for (int i = 0; i < n && len < cap - 1; i++) {
      uint8_t c[2] = {(uint8_t)(r[i] >> 8), (uint8_t)(r[i] & 0xFF)};
      for (uint8_t ch : c)
        if (ch && len < cap - 1) out[len++] = (char)ch;
    }
    // trim trailing spaces
    while (len > 0 && out[len - 1] == ' ') len--;
    out[len] = 0;
  } else {
    for (int i = 0; i < n && len + 4 < cap; i++) len += snprintf(out + len, cap - len, "%04X", r[i]);
    out[len] = 0;
  }
}
void Snapshot::sku(char* out, int cap) const {
  if (!haveStat) { out[0] = 0; return; }
  regsToString(&stat[SKU0], SKU_LEN, out, cap);
}
void Snapshot::serial(char* out, int cap) const {
  if (!haveStat) { out[0] = 0; return; }
  regsToString(&stat[SERIAL0], SERIAL_LEN, out, cap);
}

int Snapshot::worstSeverity() const {
  if (!haveSt) return -1;
  int worst = -1;
  for (uint8_t i = 0; i < ALARM_COUNT; i++)
    if (st[ALARMS[i].offset] != ALARMS[i].okValue && (int)ALARMS[i].sev > worst)
      worst = ALARMS[i].sev;
  return worst;
}
uint8_t Snapshot::activeAlarms() const {
  if (!haveSt) return 0;
  uint8_t n = 0;
  for (uint8_t i = 0; i < ALARM_COUNT; i++)
    if (st[ALARMS[i].offset] != ALARMS[i].okValue) n++;
  return n;
}

void Snapshot::nutStatus(char* out, int cap) const {
  out[0] = 0;
  if (!haveSt) { snprintf(out, cap, "UNKNOWN"); return; }
  int len = 0;
  auto add = [&](const char* t) {
    if (len) len += snprintf(out + len, cap - len, " ");
    len += snprintf(out + len, cap - len, "%s", t);
  };
  if (online()) add("OL");
  if (onBattery()) add("OB");
  if (onBypass()) add("BYPASS");
  if (st[LOAD_SOURCE] == 0) add("OFF");
  if (lowBattery()) add("LB");
  if (st[BATTERY_STATE] == 2) add("CHRG");
  if (st[BATTERY_TEST] == 3) add("CAL");
  if (activeAlarms()) add("ALARM");
  if (!len) add("UNKNOWN");
}

// ---------------------------------------------------------------------------
// Writers
// ---------------------------------------------------------------------------
struct PhaseMetric {
  const char* json;   // json key inside group
  const char* prom;   // prometheus metric suffix
  const char* help;
  uint8_t off;
  float k;
  const char* fmt;
};

static const PhaseMetric BYPASS_M[] = {
    {"voltage", "voltage_volts", "Bypass voltage", BYP_V, 0.1f, "%.1f"},
    {"current", "current_amps", "Bypass current", BYP_I, 0.1f, "%.1f"},
    {"frequency", "frequency_hertz", "Bypass frequency", BYP_F, 0.01f, "%.2f"},
    {"pf", "power_factor", "Bypass power factor", BYP_PF, 0.01f, "%.2f"},
};
static const PhaseMetric INPUT_M[] = {
    {"voltage", "voltage_volts", "Input voltage", IN_V, 0.1f, "%.1f"},
    {"current", "current_amps", "Input current", IN_I, 0.1f, "%.1f"},
    {"frequency", "frequency_hertz", "Input frequency", IN_F, 0.01f, "%.2f"},
    {"pf", "power_factor", "Input power factor", IN_PF, 0.01f, "%.2f"},
};
static const PhaseMetric OUTPUT_M[] = {
    {"voltage", "voltage_volts", "Output voltage", OUT_V, 0.1f, "%.1f"},
    {"current", "current_amps", "Output current", OUT_I, 0.1f, "%.1f"},
    {"frequency", "frequency_hertz", "Output frequency", OUT_F, 0.01f, "%.2f"},
    {"pf", "power_factor", "Output power factor", OUT_PF, 0.01f, "%.2f"},
    {"kva", "apparent_power_kva", "Output apparent power", OUT_KVA, 0.1f, "%.1f"},
    {"kw", "active_power_kw", "Output active power", OUT_KW, 0.1f, "%.1f"},
    {"kvar", "reactive_power_kvar", "Output reactive power", OUT_KVAR, 0.1f, "%.1f"},
    {"load_pct", "load_percent", "Output load per phase", OUT_LOAD, 0.1f, "%.1f"},
};

#define COUNT_OF(a) (sizeof(a) / sizeof((a)[0]))

static void numFmt(Sink& o, const char* fmt, float v) { o.printf(fmt, (double)v); }

static float sumPhases(const Snapshot& s, uint8_t off, uint8_t n, float k) {
  float t = 0;
  for (uint8_t i = 0; i < n; i++) t += s.dyn[off + i] * k;
  return t;
}
static float maxPhases(const Snapshot& s, uint8_t off, uint8_t n, float k) {
  float m = 0;
  for (uint8_t i = 0; i < n; i++)
    if (s.dyn[off + i] * k > m) m = s.dyn[off + i] * k;
  return m;
}

static void jsonPhaseGroup(Sink& o, const char* name, const Snapshot& s, const PhaseMetric* m,
                           size_t mc, uint8_t phases) {
  o.printf("\"%s\":{\"phases\":%u", name, phases);
  for (size_t i = 0; i < mc; i++) {
    o.printf(",\"%s\":[", m[i].json);
    for (uint8_t p = 0; p < phases; p++) {
      if (p) o.puts(",");
      numFmt(o, m[i].fmt, s.dyn[m[i].off + p] * m[i].k);
    }
    o.puts("]");
  }
  o.puts("}");
}

static void jsonComm(Sink& o, const DeviceInfo& d) {
  o.puts("\"comm\":{");
  o.printf("\"ok\":%s,\"last_ok_age_s\":%ld,\"polls\":%lu,\"errors\":%lu,\"consecutive_fail\":%lu,",
           d.commOk ? "true" : "false", (long)d.lastOkAgeS, (unsigned long)d.polls,
           (unsigned long)d.errors, (unsigned long)d.consecutiveFail);
  o.puts("\"last_error\":");
  o.jstr(d.lastError);
  o.puts(",\"mode\":");
  o.jstr(d.mbMode);
  o.printf(",\"baud\":%lu,\"slave\":%u,\"poll_ms\":%lu}", (unsigned long)d.mbBaud, d.mbSlave,
           (unsigned long)d.pollMs);
}

static void jsonDevice(Sink& o, const DeviceInfo& d) {
  o.puts("\"device\":{\"fw\":");
  o.jstr(d.fwVersion);
  o.puts(",\"hostname\":");
  o.jstr(d.hostname);
  o.puts(",\"ip\":");
  o.jstr(d.ip);
  o.puts(",\"mac\":");
  o.jstr(d.mac);
  o.printf(",\"rssi_dbm\":%d,\"uptime_s\":%lu,\"free_heap\":%lu,\"simulated\":%s}", d.rssi,
           (unsigned long)d.uptimeS, (unsigned long)d.freeHeap, d.simulated ? "true" : "false");
}

static const char* healthName(const Snapshot& s, const DeviceInfo& d) {
  if (!d.commOk || !s.haveSt) return "unknown";
  int w = s.worstSeverity();
  if (s.onBattery() || w == SEV_CRIT) return "critical";
  if (s.onBypass() || w == SEV_WARN) return "warning";
  return "ok";
}

void writeStatusJson(Sink& o, const Snapshot& s, const DeviceInfo& d) {
  char buf[48];
  bool fresh = d.commOk && s.haveDyn && s.haveSt;
  o.printf("{\"ok\":%s,\"stale\":%s,\"health\":\"%s\",", fresh ? "true" : "false",
           (s.haveDyn && !d.commOk) ? "true" : "false", healthName(s, d));

  s.nutStatus(buf, sizeof(buf));
  o.puts("\"ups_status\":");
  o.jstr(buf);
  o.printf(",\"online\":%s,\"on_battery\":%s,\"on_bypass\":%s,\"low_battery\":%s,",
           s.online() ? "true" : "false", s.onBattery() ? "true" : "false",
           s.onBypass() ? "true" : "false", s.lowBattery() ? "true" : "false");

  // enums
  o.puts("\"state\":{");
  for (uint8_t i = 0; i < ENUM_COUNT; i++) {
    if (i) o.puts(",");
    o.printf("\"%s\":", ENUMS[i].key);
    if (s.haveSt) o.jstr(enumName(ENUMS[i], s.st[ENUMS[i].offset]));
    else o.puts("null");
  }
  o.puts("},");

  // alarms
  o.printf("\"alarms_active\":%u,\"alarms\":[", s.activeAlarms());
  bool first = true;
  if (s.haveSt)
    for (uint8_t i = 0; i < ALARM_COUNT; i++) {
      const AlarmDef& a = ALARMS[i];
      if (s.st[a.offset] == a.okValue) continue;
      if (!first) o.puts(",");
      first = false;
      o.printf("{\"key\":\"%s\",\"label\":", a.key);
      o.jstr(a.label);
      o.printf(",\"severity\":\"%s\"}", sevName(a.sev));
    }
  o.puts("],");

  // identity
  o.puts("\"identity\":{");
  if (s.haveStat) {
    char sku[24], ser[40];
    s.sku(sku, sizeof(sku));
    s.serial(ser, sizeof(ser));
    o.puts("\"model\":\"Easy UPS 3S\",\"sku\":");
    o.jstr(sku);
    o.puts(",\"serial\":");
    o.jstr(ser);
    o.printf(
        ",\"type\":\"%s\",\"input_phases\":%u,\"output_phases\":%u,\"rating_kva\":%u,"
        "\"battery_number\":%u,\"rectifier_fw\":\"%u.%u\",\"inverter_fw\":\"%u.%u\","
        "\"rated\":{\"rectifier_v\":%u,\"rectifier_hz\":%u,\"bypass_v\":%u,\"bypass_hz\":%u,"
        "\"output_v\":%u,\"output_hz\":%u}",
        s.typeName(), s.inputPhases(), s.outputPhases(), s.stat[RATE_KVA], s.stat[BATTERY_NUMBER],
        s.stat[RECT_VER1], s.stat[RECT_VER2], s.stat[INV_VER1], s.stat[INV_VER2],
        s.stat[RATE_RECT_V], s.stat[RATE_RECT_HZ], s.stat[RATE_BYP_V], s.stat[RATE_BYP_HZ],
        s.stat[RATE_OUT_V], s.stat[RATE_OUT_HZ]);
  }
  o.puts("},");

  if (s.haveDyn) {
    uint8_t ip = s.inputPhases(), op = s.outputPhases();
    jsonPhaseGroup(o, "input", s, INPUT_M, COUNT_OF(INPUT_M), ip);
    o.puts(",");
    jsonPhaseGroup(o, "bypass", s, BYPASS_M, COUNT_OF(BYPASS_M), op);
    o.puts(",");
    jsonPhaseGroup(o, "output", s, OUTPUT_M, COUNT_OF(OUTPUT_M), op);
    o.puts(",\"totals\":{\"output_kw\":");
    numFmt(o, "%.1f", sumPhases(s, OUT_KW, op, 0.1f));
    o.puts(",\"output_kva\":");
    numFmt(o, "%.1f", sumPhases(s, OUT_KVA, op, 0.1f));
    o.puts(",\"load_pct_max\":");
    numFmt(o, "%.1f", maxPhases(s, OUT_LOAD, op, 0.1f));
    o.puts("},\"battery\":{\"charge_pct\":");
    numFmt(o, "%.1f", s.scaled(BAT_CAP, 0.1f));
    o.printf(",\"runtime_s\":%lu,\"runtime_min\":", (unsigned long)s.runtimeSeconds());
    numFmt(o, "%.1f", s.scaled(BAT_RUNTIME, 0.1f));
    o.puts(",\"voltage_pos\":");
    numFmt(o, "%.1f", s.scaled(BAT_V_POS, 0.1f));
    o.puts(",\"voltage_neg\":");
    numFmt(o, "%.1f", s.scaled(BAT_V_NEG, 0.1f));
    o.puts(",\"current_pos\":");
    numFmt(o, "%.1f", s.scaledSigned(BAT_I_POS, 0.1f));
    o.puts(",\"current_neg\":");
    numFmt(o, "%.1f", s.scaledSigned(BAT_I_NEG, 0.1f));
    o.puts(",\"temperature_c\":");
    numFmt(o, "%.1f", s.scaledSigned(BAT_T, 0.1f));
    o.puts(",\"ambient_temperature_c\":");
    numFmt(o, "%.1f", s.scaledSigned(BAT_ENV_T, 0.1f));
    o.puts("},");
  }

  jsonComm(o, d);
  o.puts(",");
  jsonDevice(o, d);
  o.puts("}");
}

// Flat key/value JSON — easiest for simple pollers (one numeric field per key).
void writeFlatJson(Sink& o, const Snapshot& s, const DeviceInfo& d) {
  char buf[48];
  s.nutStatus(buf, sizeof(buf));
  o.printf("{\"comm_ok\":%d,\"health\":\"%s\",\"ups_status\":", d.commOk ? 1 : 0, healthName(s, d));
  o.jstr(buf);
  o.printf(",\"online\":%d,\"on_battery\":%d,\"on_bypass\":%d,\"low_battery\":%d,\"alarms_active\":%u",
           s.online(), s.onBattery(), s.onBypass(), s.lowBattery(), s.activeAlarms());
  if (s.haveDyn && d.commOk) {
    static const char* PH[] = {"l1", "l2", "l3"};
    struct G { const char* n; const PhaseMetric* m; size_t c; uint8_t p; } groups[] = {
        {"input", INPUT_M, COUNT_OF(INPUT_M), s.inputPhases()},
        {"bypass", BYPASS_M, COUNT_OF(BYPASS_M), s.outputPhases()},
        {"output", OUTPUT_M, COUNT_OF(OUTPUT_M), s.outputPhases()},
    };
    for (auto& g : groups)
      for (size_t i = 0; i < g.c; i++)
        for (uint8_t p = 0; p < g.p; p++) {
          o.printf(",\"%s_%s_%s\":", g.n, g.m[i].json, PH[p]);
          numFmt(o, g.m[i].fmt, s.dyn[g.m[i].off + p] * g.m[i].k);
        }
    uint8_t op = s.outputPhases();
    o.puts(",\"output_kw_total\":");
    numFmt(o, "%.1f", sumPhases(s, OUT_KW, op, 0.1f));
    o.puts(",\"load_pct_max\":");
    numFmt(o, "%.1f", maxPhases(s, OUT_LOAD, op, 0.1f));
    o.puts(",\"battery_charge_pct\":");
    numFmt(o, "%.1f", s.scaled(BAT_CAP, 0.1f));
    o.printf(",\"battery_runtime_s\":%lu", (unsigned long)s.runtimeSeconds());
    o.puts(",\"battery_voltage_pos\":");
    numFmt(o, "%.1f", s.scaled(BAT_V_POS, 0.1f));
    o.puts(",\"battery_voltage_neg\":");
    numFmt(o, "%.1f", s.scaled(BAT_V_NEG, 0.1f));
    o.puts(",\"battery_temperature_c\":");
    numFmt(o, "%.1f", s.scaledSigned(BAT_T, 0.1f));
    o.puts(",\"ambient_temperature_c\":");
    numFmt(o, "%.1f", s.scaledSigned(BAT_ENV_T, 0.1f));
  }
  o.printf(",\"last_ok_age_s\":%ld,\"uptime_s\":%lu,\"rssi_dbm\":%d}", (long)d.lastOkAgeS,
           (unsigned long)d.uptimeS, d.rssi);
}

// --- Prometheus -------------------------------------------------------------
static void promHead(Sink& o, const char* name, const char* type, const char* help) {
  o.printf("# HELP %s %s\n# TYPE %s %s\n", name, help, name, type);
}
static void promVal(Sink& o, const char* name, const char* fmt, float v) {
  o.printf("%s ", name);
  numFmt(o, fmt, v);
  o.puts("\n");
}

static void promPhaseGroup(Sink& o, const char* group, const Snapshot& s, const PhaseMetric* m,
                           size_t mc, uint8_t phases) {
  static const char* PH[] = {"L1", "L2", "L3"};
  char name[64];
  for (size_t i = 0; i < mc; i++) {
    snprintf(name, sizeof(name), "ups_%s_%s", group, m[i].prom);
    promHead(o, name, "gauge", m[i].help);
    for (uint8_t p = 0; p < phases; p++) {
      o.printf("%s{phase=\"%s\"} ", name, PH[p]);
      numFmt(o, m[i].fmt, s.dyn[m[i].off + p] * m[i].k);
      o.puts("\n");
    }
  }
}

void writePrometheus(Sink& o, const Snapshot& s, const DeviceInfo& d) {
  bool fresh = d.commOk && s.haveDyn && s.haveSt;

  promHead(o, "ups_up", "gauge", "1 if the UPS answered Modbus recently");
  o.printf("ups_up %d\n", fresh ? 1 : 0);
  promHead(o, "ups_modbus_polls_total", "counter", "Modbus poll cycles");
  o.printf("ups_modbus_polls_total %lu\n", (unsigned long)d.polls);
  promHead(o, "ups_modbus_errors_total", "counter", "Failed Modbus poll cycles");
  o.printf("ups_modbus_errors_total %lu\n", (unsigned long)d.errors);
  promHead(o, "ups_modbus_last_success_age_seconds", "gauge", "Seconds since last good poll (-1 never)");
  o.printf("ups_modbus_last_success_age_seconds %ld\n", (long)d.lastOkAgeS);
  promHead(o, "ups_esp_uptime_seconds", "counter", "ESP uptime");
  o.printf("ups_esp_uptime_seconds %lu\n", (unsigned long)d.uptimeS);
  promHead(o, "ups_esp_wifi_rssi_dbm", "gauge", "ESP Wi-Fi signal");
  o.printf("ups_esp_wifi_rssi_dbm %d\n", d.rssi);
  promHead(o, "ups_esp_free_heap_bytes", "gauge", "ESP free heap");
  o.printf("ups_esp_free_heap_bytes %lu\n", (unsigned long)d.freeHeap);

  if (s.haveStat) {
    char sku[24], ser[40];
    s.sku(sku, sizeof(sku));
    s.serial(ser, sizeof(ser));
    promHead(o, "ups_info", "gauge", "Static UPS identification");
    o.printf("ups_info{model=\"Easy UPS 3S\",sku=\"%s\",serial=\"%s\",type=\"%s\","
             "rectifier_fw=\"%u.%u\",inverter_fw=\"%u.%u\"} 1\n",
             sku, ser, s.typeName(), s.stat[RECT_VER1], s.stat[RECT_VER2], s.stat[INV_VER1],
             s.stat[INV_VER2]);
    promHead(o, "ups_rating_kva", "gauge", "Rated power");
    o.printf("ups_rating_kva %u\n", s.stat[RATE_KVA]);
  }

  if (!fresh) return;  // never export stale measurements

  promHead(o, "ups_online", "gauge", "Load on inverter, mains OK");
  o.printf("ups_online %d\n", s.online());
  promHead(o, "ups_on_battery", "gauge", "Battery discharging");
  o.printf("ups_on_battery %d\n", s.onBattery());
  promHead(o, "ups_on_bypass", "gauge", "Load on bypass");
  o.printf("ups_on_bypass %d\n", s.onBypass());
  promHead(o, "ups_low_battery", "gauge", "Battery low or end of discharge");
  o.printf("ups_low_battery %d\n", s.lowBattery());

  char name[64], help[96];
  for (uint8_t i = 0; i < ENUM_COUNT; i++) {
    const EnumDef& e = ENUMS[i];
    snprintf(name, sizeof(name), "ups_%s", e.key);
    int hl = snprintf(help, sizeof(help), "Raw state:");
    for (uint8_t v = 0; v < e.count && hl < (int)sizeof(help) - 1; v++)
      hl += snprintf(help + hl, sizeof(help) - hl, " %u=%s", v, e.names[v]);
    promHead(o, name, "gauge", help);
    o.printf("%s %u\n", name, s.st[e.offset]);
  }

  promHead(o, "ups_alarm", "gauge", "1 if the alarm condition is active");
  for (uint8_t i = 0; i < ALARM_COUNT; i++) {
    const AlarmDef& a = ALARMS[i];
    o.printf("ups_alarm{name=\"%s\",severity=\"%s\"} %d\n", a.key, sevName(a.sev),
             s.st[a.offset] != a.okValue ? 1 : 0);
  }
  promHead(o, "ups_alarms_active", "gauge", "Number of active alarms");
  o.printf("ups_alarms_active %u\n", s.activeAlarms());

  uint8_t ip = s.inputPhases(), op = s.outputPhases();
  promPhaseGroup(o, "input", s, INPUT_M, COUNT_OF(INPUT_M), ip);
  promPhaseGroup(o, "bypass", s, BYPASS_M, COUNT_OF(BYPASS_M), op);
  promPhaseGroup(o, "output", s, OUTPUT_M, COUNT_OF(OUTPUT_M), op);

  promHead(o, "ups_output_active_power_total_kw", "gauge", "Sum of output kW");
  promVal(o, "ups_output_active_power_total_kw", "%.1f", sumPhases(s, OUT_KW, op, 0.1f));
  promHead(o, "ups_output_load_max_percent", "gauge", "Highest per-phase load");
  promVal(o, "ups_output_load_max_percent", "%.1f", maxPhases(s, OUT_LOAD, op, 0.1f));

  promHead(o, "ups_battery_charge_percent", "gauge", "Battery capacity");
  promVal(o, "ups_battery_charge_percent", "%.1f", s.scaled(BAT_CAP, 0.1f));
  promHead(o, "ups_battery_runtime_seconds", "gauge", "Estimated remaining runtime");
  o.printf("ups_battery_runtime_seconds %lu\n", (unsigned long)s.runtimeSeconds());
  promHead(o, "ups_battery_voltage_volts", "gauge", "Battery string voltage");
  o.puts("ups_battery_voltage_volts{pole=\"positive\"} ");
  numFmt(o, "%.1f", s.scaled(BAT_V_POS, 0.1f));
  o.puts("\nups_battery_voltage_volts{pole=\"negative\"} ");
  numFmt(o, "%.1f", s.scaled(BAT_V_NEG, 0.1f));
  o.puts("\n");
  promHead(o, "ups_battery_current_amps", "gauge", "Battery string current");
  o.puts("ups_battery_current_amps{pole=\"positive\"} ");
  numFmt(o, "%.1f", s.scaledSigned(BAT_I_POS, 0.1f));
  o.puts("\nups_battery_current_amps{pole=\"negative\"} ");
  numFmt(o, "%.1f", s.scaledSigned(BAT_I_NEG, 0.1f));
  o.puts("\n");
  promHead(o, "ups_battery_temperature_celsius", "gauge", "Battery temperature");
  promVal(o, "ups_battery_temperature_celsius", "%.1f", s.scaledSigned(BAT_T, 0.1f));
  promHead(o, "ups_ambient_temperature_celsius", "gauge", "Environment (battery room) temperature");
  promVal(o, "ups_ambient_temperature_celsius", "%.1f", s.scaledSigned(BAT_ENV_T, 0.1f));
}

void writeHealthJson(Sink& o, const DeviceInfo& d) {
  o.puts("{");
  jsonComm(o, d);
  o.puts(",");
  jsonDevice(o, d);
  o.puts("}");
}

}  // namespace ups
