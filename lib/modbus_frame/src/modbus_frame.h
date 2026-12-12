// modbus_frame.h — transport-independent Modbus framing (RTU + ASCII), FC03 only.
// Pure C++ with no Arduino dependencies so it can be unit-tested on the host.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace mb {

enum Result : uint8_t {
  OK = 0,
  ERR_TIMEOUT,    // no / incomplete response
  ERR_SHORT,      // frame too short
  ERR_CRC,        // RTU CRC mismatch
  ERR_LRC,        // ASCII LRC mismatch
  ERR_FORMAT,     // ASCII framing / hex error
  ERR_SLAVE,      // response from a different slave id
  ERR_FUNC,       // unexpected function code
  ERR_EXCEPTION,  // slave returned a Modbus exception
  ERR_LEN,        // byte count does not match requested register count
};

const char* resultName(Result r);

uint16_t crc16(const uint8_t* data, size_t len);
uint8_t lrc(const uint8_t* data, size_t len);

// Builds the 6-byte "slave + PDU" for FC03 (read holding registers).
// out must hold >= 6 bytes. Returns 6.
size_t buildReadHolding(uint8_t slave, uint16_t start, uint16_t count, uint8_t* out);

// RTU: appends CRC (low byte first). out must hold n+2 bytes. Returns n+2.
size_t encodeRtu(const uint8_t* adu, size_t n, uint8_t* out);

// ASCII: ':' + hex(adu) + hex(LRC) + "\r\n". out must hold 2n+7 chars
// (includes trailing NUL). Returns the length without the NUL.
size_t encodeAscii(const uint8_t* adu, size_t n, char* out);

// Expected full RTU response length for an FC03 read of `count` registers.
inline size_t rtuExpectedLen(uint16_t count) { return 5 + 2u * count; }

// Parses a complete RTU response (including CRC).
// regs must hold `count` values. exc receives the exception code if any.
Result parseRtuReadHolding(const uint8_t* buf, size_t n, uint8_t slave, uint16_t count,
                           uint16_t* regs, uint8_t* exc);

// Parses a complete ASCII line (starting with ':' — trailing CR/LF optional).
Result parseAsciiReadHolding(const char* line, size_t n, uint8_t slave, uint16_t count,
                             uint16_t* regs, uint8_t* exc);

}  // namespace mb
