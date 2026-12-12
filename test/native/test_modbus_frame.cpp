// Host-side unit tests for modbus_frame. Build & run:
//   g++ -std=c++17 -Ilib/modbus_frame/src test/native/test_modbus_frame.cpp
//       lib/modbus_frame/src/modbus_frame.cpp -o /tmp/t && /tmp/t
#include <cassert>
#include <cstdio>
#include <cstring>

#include "modbus_frame.h"

static int failures = 0;
#define CHECK(c)                                                  \
  do {                                                            \
    if (!(c)) {                                                   \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);    \
      failures++;                                                 \
    }                                                             \
  } while (0)

int main() {
  // Known vector: 01 03 00 00 00 0A -> CRC C5 CD
  uint8_t req[6], rtu[8];
  mb::buildReadHolding(1, 0x0000, 10, req);
  mb::encodeRtu(req, 6, rtu);
  CHECK(rtu[6] == 0xC5 && rtu[7] == 0xCD);

  // Request for the UPS dynamic block: slave 1, start 10000 (0x2710), 56 regs
  mb::buildReadHolding(1, 10000, 56, req);
  CHECK(req[2] == 0x27 && req[3] == 0x10 && req[5] == 56);

  // ASCII encode: ":010300000001FB\r\n"
  char a[32];
  mb::buildReadHolding(1, 0, 1, req);
  size_t al = mb::encodeAscii(req, 6, a);
  CHECK(al == 17);
  CHECK(std::strcmp(a, ":010300000001FB\r\n") == 0);

  // RTU response: slave 1, fc3, 2 regs: 0x0901 (230.5V*10), 0x1388 (50.00Hz*100)
  uint8_t resp[16] = {0x01, 0x03, 0x04, 0x09, 0x01, 0x13, 0x88};
  uint16_t c = mb::crc16(resp, 7);
  resp[7] = c & 0xFF;
  resp[8] = c >> 8;
  uint16_t regs[2];
  uint8_t exc = 0;
  CHECK(mb::parseRtuReadHolding(resp, 9, 1, 2, regs, &exc) == mb::OK);
  CHECK(regs[0] == 0x0901 && regs[1] == 0x1388);

  // CRC corruption
  resp[4] ^= 0xFF;
  CHECK(mb::parseRtuReadHolding(resp, 9, 1, 2, regs, &exc) == mb::ERR_CRC);
  resp[4] ^= 0xFF;

  // Wrong slave
  CHECK(mb::parseRtuReadHolding(resp, 9, 2, 2, regs, &exc) == mb::ERR_SLAVE);
  // Wrong count requested
  CHECK(mb::parseRtuReadHolding(resp, 9, 1, 3, regs, &exc) == mb::ERR_SHORT ||
        mb::parseRtuReadHolding(resp, 9, 1, 3, regs, &exc) == mb::ERR_CRC);
  // Short
  CHECK(mb::parseRtuReadHolding(resp, 4, 1, 2, regs, &exc) == mb::ERR_SHORT);

  // RTU exception: 01 83 02 + CRC
  uint8_t ex[5] = {0x01, 0x83, 0x02};
  c = mb::crc16(ex, 3);
  ex[3] = c & 0xFF;
  ex[4] = c >> 8;
  CHECK(mb::parseRtuReadHolding(ex, 5, 1, 2, regs, &exc) == mb::ERR_EXCEPTION && exc == 2);

  // ASCII response built from the same payload
  uint8_t payload[7] = {0x01, 0x03, 0x04, 0x09, 0x01, 0x13, 0x88};
  char line[40];
  mb::encodeAscii(payload, 7, line);  // reuse encoder to append LRC
  CHECK(mb::parseAsciiReadHolding(line, std::strlen(line), 1, 2, regs, &exc) == mb::OK);
  CHECK(regs[0] == 0x0901 && regs[1] == 0x1388);
  // lowercase hex accepted
  for (char* p = line; *p; p++)
    if (*p >= 'A' && *p <= 'F') *p = *p - 'A' + 'a';
  CHECK(mb::parseAsciiReadHolding(line, std::strlen(line), 1, 2, regs, &exc) == mb::OK);
  // LRC corruption
  line[5] = (line[5] == '0') ? '1' : '0';
  CHECK(mb::parseAsciiReadHolding(line, std::strlen(line), 1, 2, regs, &exc) == mb::ERR_LRC);
  // Garbage
  CHECK(mb::parseAsciiReadHolding("hello", 5, 1, 2, regs, &exc) == mb::ERR_FORMAT);
  // ASCII exception :018302 + LRC
  uint8_t exa[3] = {0x01, 0x83, 0x02};
  mb::encodeAscii(exa, 3, line);
  CHECK(mb::parseAsciiReadHolding(line, std::strlen(line), 1, 2, regs, &exc) ==
            mb::ERR_EXCEPTION &&
        exc == 2);

  if (failures == 0) std::printf("All modbus_frame tests passed\n");
  return failures ? 1 : 0;
}
