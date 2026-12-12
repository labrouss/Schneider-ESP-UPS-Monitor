// modbus_client.h — blocking (yielding) Modbus master for FC03 over a Stream,
// RTU or ASCII, with optional RS-485 driver-enable pin.
#pragma once
#include <Arduino.h>

#include "modbus_frame.h"

class ModbusClient {
 public:
  void begin(Stream* port, bool ascii, uint32_t baud, uint8_t bitsPerChar, int dePin,
             uint16_t timeoutMs);
  // Reads `count` (<=125) holding registers. Retries once on failure.
  mb::Result readHolding(uint8_t slave, uint16_t start, uint16_t count, uint16_t* regs,
                         uint8_t* exc = nullptr);
  // Single attempt, no retry (used by auto-detect).
  mb::Result readHoldingOnce(uint8_t slave, uint16_t start, uint16_t count, uint16_t* regs,
                             uint8_t* exc = nullptr) {
    return once(slave, start, count, regs, exc);
  }
  // Raw bytes seen on the line during the last request (incl. noise) — a non-zero
  // value with a failed parse means "something is answering, settings are off".
  size_t lastRxBytes() const { return rawRx_; }
  // Raw line trace (TX frame + first bytes received) to this Print; nullptr = off.
  void setTrace(Print* p) { trace_ = p; }
  bool tracing() const { return trace_ != nullptr; }

 private:
  mb::Result once(uint8_t slave, uint16_t start, uint16_t count, uint16_t* regs, uint8_t* exc);
  mb::Result receive(uint8_t slave, uint16_t count, uint16_t* regs, uint8_t* exc);
  void traceBytes(const char* tag, const uint8_t* d, size_t n, size_t total);
  void send(const uint8_t* data, size_t n);
  void drain();

  Stream* port_ = nullptr;
  bool ascii_ = true;
  int dePin_ = -1;
  uint16_t timeoutMs_ = 1000;
  uint32_t charUs_ = 1042;     // one character time
  uint32_t lastTxDoneUs_ = 0;
  size_t rawRx_ = 0;
  Print* trace_ = nullptr;
  uint8_t rawCap_[64];
};
