#include "ups_sim.h"

#include <math.h>

namespace ups {

static uint16_t u(float v, float k) { return (uint16_t)lroundf(v / k); }

void simulate(Snapshot& s, uint32_t nowMs) {
  float t = nowMs / 1000.0f;
  uint32_t cyc = (nowMs / 1000) % 600;     // 10-minute cycle
  bool outage = cyc >= 300 && cyc < 390;   // 90 s on battery
  float outageS = outage ? (float)(cyc - 300) : 0.0f;

  // Static: 3S 10 kVA, 3in-1out
  if (!s.haveStat) {
    const char* sku = "E3SUPS10K3I";
    const char* ser = "SIM0000000000042";
    for (int i = 0; i < SKU_LEN; i++)
      s.stat[SKU0 + i] = ((uint16_t)(uint8_t)sku[2 * i] << 8) | (uint8_t)sku[2 * i + 1];
    for (int i = 0; i < SERIAL_LEN; i++)
      s.stat[SERIAL0 + i] = ((uint16_t)(uint8_t)ser[2 * i] << 8) | (uint8_t)ser[2 * i + 1];
    s.stat[RECT_VER1] = 55; s.stat[RECT_VER2] = 8;
    s.stat[INV_VER1] = 55;  s.stat[INV_VER2] = 8;
    s.stat[RATE_RECT_V] = 400; s.stat[RATE_RECT_HZ] = 50;
    s.stat[RATE_BYP_V] = 230;  s.stat[RATE_BYP_HZ] = 50;
    s.stat[RATE_OUT_V] = 230;  s.stat[RATE_OUT_HZ] = 50;
    s.stat[BATTERY_NUMBER] = 32; s.stat[RATE_KVA] = 10; s.stat[UPS_TYPE] = 2;
    s.haveStat = true;
  }

  float load = 38.0f + 6.0f * sinf(t / 47.0f) + 2.0f * sinf(t / 7.0f);  // % of 10 kVA
  float kva = load / 100.0f * 10.0f;
  float outV = 230.0f + 0.4f * sinf(t / 13.0f);
  float pf = 0.92f;

  for (int p = 0; p < 3; p++) {
    float ph = p * 2.1f;
    float inV = outage ? 0.0f : 231.0f + 2.5f * sinf(t / 31.0f + ph);
    float inI = outage ? 0.0f : (kva * 1000.0f / 0.96f) / (3.0f * inV);
    s.dyn[IN_V + p] = u(inV, 0.1f);
    s.dyn[IN_I + p] = u(inI, 0.1f);
    s.dyn[IN_F + p] = u(outage ? 0.0f : 50.0f + 0.02f * sinf(t / 11.0f), 0.01f);
    s.dyn[IN_PF + p] = u(outage ? 0.0f : 0.99f, 0.01f);
  }
  // single-phase output (phase A); B/C reserved = 0
  float outI = kva * 1000.0f / outV;
  s.dyn[OUT_V] = u(outV, 0.1f);
  s.dyn[OUT_I] = u(outI, 0.1f);
  s.dyn[OUT_F] = u(50.0f, 0.01f);
  s.dyn[OUT_PF] = u(pf, 0.01f);
  s.dyn[OUT_KVA] = u(kva, 0.1f);
  s.dyn[OUT_KW] = u(kva * pf, 0.1f);
  s.dyn[OUT_KVAR] = u(kva * sqrtf(1 - pf * pf), 0.1f);
  s.dyn[OUT_LOAD] = u(load, 0.1f);
  s.dyn[BYP_V] = u(outage ? 0.0f : 230.5f, 0.1f);
  s.dyn[BYP_F] = u(outage ? 0.0f : 50.0f, 0.01f);

  float cap = outage ? 100.0f - outageS * 0.35f : 100.0f;
  float vb = outage ? 218.0f - outageS * 0.05f : 222.0f;
  s.dyn[BAT_CAP] = u(cap, 0.1f);
  s.dyn[BAT_RUNTIME] = u(outage ? 32.0f - outageS * 0.1f : 34.0f, 0.1f);
  s.dyn[BAT_V_POS] = u(vb, 0.1f);
  s.dyn[BAT_V_NEG] = u(vb, 0.1f);
  s.dyn[BAT_I_POS] = (uint16_t)(int16_t)lroundf((outage ? 19.0f : 0.3f) / 0.1f);
  s.dyn[BAT_I_NEG] = s.dyn[BAT_I_POS];
  s.dyn[BAT_T] = u(26.5f + 0.5f * sinf(t / 300.0f), 0.1f);
  s.dyn[BAT_ENV_T] = u(24.0f + 0.3f * sinf(t / 200.0f), 0.1f);
  s.haveDyn = true;

  for (int i = 0; i < ST_COUNT; i++) s.st[i] = 0;
  s.st[LOAD_SOURCE] = 1;
  s.st[BATTERY_STATE] = outage ? 3 : 1;
  s.st[BATTERY_CONNECTED] = 1;
  s.st[INPUT_FAIL] = outage ? 1 : 0;
  s.st[RECTIFIER] = outage ? 0 : 2;
  s.st[INVERTER] = 2;
  s.haveSt = true;
}

}  // namespace ups
