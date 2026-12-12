// ups_model.h — Schneider Easy UPS 3S / 3S Pro Modbus register map, decoding
// and output writers (JSON, flat JSON, Prometheus).
//
// Source: Schneider "Modbus Register Map: Easy UPS 3S Pro" (990-66234) and
// "Easy UPS 3S RS485 Modbus Register Map". Addresses are the on-the-wire
// (zero-based) addresses: Modicon 50001 == 10000 == 0x2710. FC03 only.
#pragma once
#include <stdint.h>

#include "sink.h"

namespace ups {

// --- Register blocks -------------------------------------------------------
constexpr uint16_t DYN_START = 10000;   // bypass/input/output/battery
constexpr uint16_t DYN_COUNT = 56;      // 10000..10055
constexpr uint16_t STAT_START = 10071;  // versions, SKU, serial, ratings, type
constexpr uint16_t STAT_COUNT = 26;     // 10071..10096
constexpr uint16_t ST_START = 10108;    // status / alarm registers
constexpr uint16_t ST_COUNT = 34;       // 10108..10141

// Offsets inside the DYN block
enum Dyn : uint8_t {
  BYP_V = 0, BYP_I = 3, BYP_F = 6, BYP_PF = 9,
  IN_V = 12, IN_I = 15, IN_F = 18, IN_PF = 21,
  OUT_V = 24, OUT_I = 27, OUT_F = 30, OUT_PF = 33,
  OUT_KVA = 36, OUT_KW = 39, OUT_KVAR = 42, OUT_LOAD = 45,
  BAT_ENV_T = 48, BAT_V_POS = 49, BAT_V_NEG = 50, BAT_I_POS = 51, BAT_I_NEG = 52,
  BAT_T = 53, BAT_RUNTIME = 54, BAT_CAP = 55,
};

// Offsets inside the STAT block
enum Stat : uint8_t {
  RECT_VER1 = 0, RECT_VER2 = 1, INV_VER1 = 2, INV_VER2 = 3,
  SKU0 = 4, SKU_LEN = 5, SERIAL0 = 9, SERIAL_LEN = 8,
  RATE_RECT_V = 17, RATE_RECT_HZ = 18, RATE_BYP_V = 19, RATE_BYP_HZ = 20,
  RATE_OUT_V = 21, RATE_OUT_HZ = 22, BATTERY_NUMBER = 23, RATE_KVA = 24, UPS_TYPE = 25,
};

// Offsets inside the ST block
enum St : uint8_t {
  LOAD_SOURCE = 0, BATTERY_STATE = 1, BATTERY_CONNECTED = 2, MAINT_CB = 3, EPO = 4,
  GENERATOR = 5, INPUT_FAIL = 6, BATTERY_EOD = 15, BATTERY_TEST = 16, BATTERY_MAINT = 17,
  BATTERY_LOW = 19, RECTIFIER = 21, INVERTER = 22,
};

enum Severity : uint8_t { SEV_INFO = 0, SEV_WARN = 1, SEV_CRIT = 2 };

struct AlarmDef {
  uint8_t offset;   // in ST block
  uint16_t okValue; // anything else = active
  Severity sev;
  const char* key;
  const char* label;
};
struct EnumDef {
  uint8_t offset;
  const char* key;
  const char* const* names;
  uint8_t count;
};

extern const AlarmDef ALARMS[];
extern const uint8_t ALARM_COUNT;
extern const EnumDef ENUMS[];
extern const uint8_t ENUM_COUNT;

// --- Snapshot ----------------------------------------------------------------
struct Snapshot {
  bool haveDyn = false, haveSt = false, haveStat = false;
  uint16_t dyn[DYN_COUNT] = {0};
  uint16_t st[ST_COUNT] = {0};
  uint16_t stat[STAT_COUNT] = {0};

  // decoded helpers
  float scaled(uint8_t off, float k) const { return dyn[off] * k; }
  float scaledSigned(uint8_t off, float k) const { return (int16_t)dyn[off] * k; }
  uint8_t inputPhases() const;   // from UPS type (default 3)
  uint8_t outputPhases() const;  // from UPS type (default 3)
  const char* typeName() const;
  void sku(char* out, int cap) const;     // ASCII or hex fallback
  void serial(char* out, int cap) const;  // ASCII or hex fallback
  bool onBattery() const { return haveSt && st[BATTERY_STATE] == 3; }
  bool onBypass() const { return haveSt && st[LOAD_SOURCE] == 2; }
  bool online() const { return haveSt && st[LOAD_SOURCE] == 1 && !onBattery(); }
  bool lowBattery() const { return haveSt && (st[BATTERY_LOW] || st[BATTERY_EOD]); }
  uint32_t runtimeSeconds() const { return (uint32_t)dyn[BAT_RUNTIME] * 6u; }  // 0.1 min
  int worstSeverity() const;      // -1 none, else Severity
  uint8_t activeAlarms() const;
  void nutStatus(char* out, int cap) const;  // "OL CHRG", "OB LB", "BYPASS ALARM", ...
};

// Telemetry about the ESP and the Modbus link, filled by the firmware.
struct DeviceInfo {
  const char* fwVersion = "";
  const char* hostname = "";
  const char* ip = "";
  const char* mac = "";
  int rssi = 0;
  uint32_t uptimeS = 0;
  uint32_t freeHeap = 0;
  bool simulated = false;
  // comm
  bool commOk = false;
  int32_t lastOkAgeS = -1;  // -1 = never
  uint32_t polls = 0;
  uint32_t errors = 0;
  uint32_t consecutiveFail = 0;
  const char* lastError = "";
  const char* mbMode = "";
  uint32_t mbBaud = 0;
  uint8_t mbSlave = 0;
  uint32_t pollMs = 0;
};

void writeStatusJson(Sink& o, const Snapshot& s, const DeviceInfo& d);
void writeFlatJson(Sink& o, const Snapshot& s, const DeviceInfo& d);
void writePrometheus(Sink& o, const Snapshot& s, const DeviceInfo& d);
void writeHealthJson(Sink& o, const DeviceInfo& d);

}  // namespace ups
