#include "modbus_client.h"

static uint8_t s_buf[2 * 256 + 16];  // fits an ASCII response of 125 registers

void ModbusClient::begin(Stream* port, bool ascii, uint32_t baud, uint8_t bitsPerChar, int dePin,
                         uint16_t timeoutMs) {
  port_ = port;
  ascii_ = ascii;
  dePin_ = dePin;
  timeoutMs_ = timeoutMs;
  charUs_ = (1000000UL * bitsPerChar + baud - 1) / baud;
  if (dePin_ >= 0) {
    pinMode(dePin_, OUTPUT);
    digitalWrite(dePin_, LOW);
  }
}

void ModbusClient::drain() {
  while (port_->available()) port_->read();
}

void ModbusClient::send(const uint8_t* data, size_t n) {
  // RTU needs >= 3.5 char times of silence between frames
  uint32_t gap = charUs_ * 4;
  while ((uint32_t)(micros() - lastTxDoneUs_) < gap) yield();
  drain();
  if (dePin_ >= 0) {
    digitalWrite(dePin_, HIGH);
    delayMicroseconds(50);
  }
  port_->write(data, n);
  port_->flush();               // FIFO empty...
  delayMicroseconds(charUs_);   // ...and the last byte has left the shift register
  if (dePin_ >= 0) digitalWrite(dePin_, LOW);
  lastTxDoneUs_ = micros();
}

// Prints bytes as text for ASCII mode (control chars escaped), hex for RTU.
void ModbusClient::traceBytes(const char* tag, const uint8_t* d, size_t n, size_t total) {
  if (!trace_) return;
  char line[64 * 3 + 48];
  int p = snprintf(line, sizeof(line), "[mb] %s %u B: ", tag, (unsigned)total);
  for (size_t i = 0; i < n && p < (int)sizeof(line) - 6; i++) {
    uint8_t c = d[i];
    if (ascii_ && c >= 0x20 && c < 0x7F) line[p++] = (char)c;
    else if (ascii_ && c == '\r') { line[p++] = '\\'; line[p++] = 'r'; }
    else if (ascii_ && c == '\n') { line[p++] = '\\'; line[p++] = 'n'; }
    else p += snprintf(line + p, sizeof(line) - p, ascii_ ? "<%02X>" : "%02X ", c);
  }
  if (total > n) p += snprintf(line + p, sizeof(line) - p, " ...");
  line[p] = 0;
  trace_->println(line);
}

mb::Result ModbusClient::once(uint8_t slave, uint16_t start, uint16_t count, uint16_t* regs,
                              uint8_t* exc) {
  uint8_t adu[6];
  mb::buildReadHolding(slave, start, count, adu);

  if (ascii_) {
    char req[6 * 2 + 8];
    size_t n = mb::encodeAscii(adu, 6, req);
    send((const uint8_t*)req, n);
    traceBytes("TX", (const uint8_t*)req, n, n);
  } else {
    uint8_t req[8];
    size_t n = mb::encodeRtu(adu, 6, req);
    send(req, n);
    traceBytes("TX", req, n, n);
  }

  mb::Result r = receive(slave, count, regs, exc);
  if (trace_) {
    if (rawRx_) traceBytes("RX", rawCap_, rawRx_ < sizeof(rawCap_) ? rawRx_ : sizeof(rawCap_), rawRx_);
    trace_->printf("[mb] -> %s\n", r == mb::ERR_EXCEPTION ? "exception" : mb::resultName(r));
  }
  return r;
}

mb::Result ModbusClient::receive(uint8_t slave, uint16_t count, uint16_t* regs, uint8_t* exc) {
  uint32_t t0 = millis();
  size_t got = 0;
  rawRx_ = 0;
  uint32_t lastByte = 0;
  bool started = false;
  const size_t want = ascii_ ? sizeof(s_buf) : mb::rtuExpectedLen(count);
  // Inter-character gap that ends an RTU frame (lenient: Wi-Fi interrupts jitter)
  const uint32_t rtuGapMs = 20;

  while (millis() - t0 < timeoutMs_) {
    while (port_->available() && got < sizeof(s_buf)) {
      int c = port_->read();
      if (rawRx_ < sizeof(rawCap_)) rawCap_[rawRx_] = (uint8_t)c;
      rawRx_++;
      if (ascii_) {
        if (!started) {
          if (c != ':') continue;  // skip noise until frame start
          started = true;
        }
        s_buf[got++] = (uint8_t)c;
        if (c == '\n') {
          lastTxDoneUs_ = micros();
          return mb::parseAsciiReadHolding((const char*)s_buf, got, slave, count, regs, exc);
        }
      } else {
        s_buf[got++] = (uint8_t)c;
        started = true;
        lastByte = millis();
        if (got == 5 && (s_buf[1] & 0x80)) break;  // exception frame
        if (got >= want) break;
      }
    }
    if (!ascii_ && started &&
        (got >= want || (got == 5 && (s_buf[1] & 0x80)) || millis() - lastByte > rtuGapMs))
      break;
    yield();
  }
  lastTxDoneUs_ = micros();

  if (ascii_) return started ? mb::ERR_SHORT : mb::ERR_TIMEOUT;
  if (!got) return mb::ERR_TIMEOUT;
  return mb::parseRtuReadHolding(s_buf, got, slave, count, regs, exc);
}

mb::Result ModbusClient::readHolding(uint8_t slave, uint16_t start, uint16_t count,
                                     uint16_t* regs, uint8_t* exc) {
  if (!port_ || count == 0 || count > 125) return mb::ERR_LEN;
  mb::Result r = once(slave, start, count, regs, exc);
  if (r == mb::OK || r == mb::ERR_EXCEPTION) return r;
  delay(50);
  return once(slave, start, count, regs, exc);
}
