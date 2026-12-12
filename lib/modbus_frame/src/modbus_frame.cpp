#include "modbus_frame.h"

namespace mb {

const char* resultName(Result r) {
  switch (r) {
    case OK: return "ok";
    case ERR_TIMEOUT: return "timeout";
    case ERR_SHORT: return "short frame";
    case ERR_CRC: return "crc mismatch";
    case ERR_LRC: return "lrc mismatch";
    case ERR_FORMAT: return "bad ascii frame";
    case ERR_SLAVE: return "wrong slave id";
    case ERR_FUNC: return "unexpected function";
    case ERR_EXCEPTION: return "modbus exception";
    case ERR_LEN: return "byte count mismatch";
  }
  return "unknown";
}

uint16_t crc16(const uint8_t* data, size_t len) {
  uint16_t crc = 0xFFFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++) crc = (crc & 1) ? (crc >> 1) ^ 0xA001 : (crc >> 1);
  }
  return crc;
}

uint8_t lrc(const uint8_t* data, size_t len) {
  uint8_t sum = 0;
  for (size_t i = 0; i < len; i++) sum += data[i];
  return (uint8_t)(-(int8_t)sum);
}

size_t buildReadHolding(uint8_t slave, uint16_t start, uint16_t count, uint8_t* out) {
  out[0] = slave;
  out[1] = 0x03;
  out[2] = start >> 8;
  out[3] = start & 0xFF;
  out[4] = count >> 8;
  out[5] = count & 0xFF;
  return 6;
}

size_t encodeRtu(const uint8_t* adu, size_t n, uint8_t* out) {
  for (size_t i = 0; i < n; i++) out[i] = adu[i];
  uint16_t c = crc16(adu, n);
  out[n] = c & 0xFF;
  out[n + 1] = c >> 8;
  return n + 2;
}

static const char HEX_CHARS[] = "0123456789ABCDEF";

size_t encodeAscii(const uint8_t* adu, size_t n, char* out) {
  size_t p = 0;
  out[p++] = ':';
  for (size_t i = 0; i < n; i++) {
    out[p++] = HEX_CHARS[adu[i] >> 4];
    out[p++] = HEX_CHARS[adu[i] & 0x0F];
  }
  uint8_t l = lrc(adu, n);
  out[p++] = HEX_CHARS[l >> 4];
  out[p++] = HEX_CHARS[l & 0x0F];
  out[p++] = '\r';
  out[p++] = '\n';
  out[p] = '\0';
  return p;
}

// Shared PDU check on decoded bytes WITHOUT checksum: slave fc bc data...
static Result parsePdu(const uint8_t* b, size_t n, uint8_t slave, uint16_t count, uint16_t* regs,
                       uint8_t* exc) {
  if (n < 3) return ERR_SHORT;
  if (b[0] != slave) return ERR_SLAVE;
  if (b[1] == (0x03 | 0x80)) {
    if (exc) *exc = b[2];
    return ERR_EXCEPTION;
  }
  if (b[1] != 0x03) return ERR_FUNC;
  if (b[2] != 2 * count) return ERR_LEN;
  if (n < (size_t)(3 + 2 * count)) return ERR_SHORT;
  for (uint16_t i = 0; i < count; i++) regs[i] = ((uint16_t)b[3 + 2 * i] << 8) | b[4 + 2 * i];
  return OK;
}

Result parseRtuReadHolding(const uint8_t* buf, size_t n, uint8_t slave, uint16_t count,
                           uint16_t* regs, uint8_t* exc) {
  if (n < 5) return ERR_SHORT;
  // Exception frames are 5 bytes; normal frames are 5 + 2*count.
  size_t frameLen = (buf[1] & 0x80) ? 5 : rtuExpectedLen(count);
  if (n < frameLen) return ERR_SHORT;
  uint16_t got = (uint16_t)buf[frameLen - 2] | ((uint16_t)buf[frameLen - 1] << 8);
  if (crc16(buf, frameLen - 2) != got) return ERR_CRC;
  return parsePdu(buf, frameLen - 2, slave, count, regs, exc);
}

static int hexVal(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

Result parseAsciiReadHolding(const char* line, size_t n, uint8_t slave, uint16_t count,
                             uint16_t* regs, uint8_t* exc) {
  // Strip trailing CR/LF
  while (n && (line[n - 1] == '\r' || line[n - 1] == '\n')) n--;
  // Allow leading garbage before ':'
  size_t s = 0;
  while (s < n && line[s] != ':') s++;
  if (s >= n) return ERR_FORMAT;
  s++;
  size_t hexLen = n - s;
  if (hexLen < 8 || (hexLen & 1)) return ERR_FORMAT;  // slave+fc+x+lrc minimum
  size_t bytes = hexLen / 2;
  if (bytes > 260) return ERR_FORMAT;
  uint8_t b[260];
  for (size_t i = 0; i < bytes; i++) {
    int hi = hexVal(line[s + 2 * i]), lo = hexVal(line[s + 2 * i + 1]);
    if (hi < 0 || lo < 0) return ERR_FORMAT;
    b[i] = (uint8_t)((hi << 4) | lo);
  }
  if (lrc(b, bytes - 1) != b[bytes - 1]) return ERR_LRC;
  return parsePdu(b, bytes - 1, slave, count, regs, exc);
}

}  // namespace mb
