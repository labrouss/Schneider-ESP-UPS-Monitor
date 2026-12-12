// weblog.h — Print that tees everything to the serial log AND a RAM ring buffer,
// so the log can be read over HTTP (/log page, /api/log).
#pragma once
#include <Arduino.h>

class WebLog : public Print {
 public:
  WebLog(Print& out, char* buf, size_t cap) : out_(out), buf_(buf), cap_(cap) {}

  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* d, size_t n) override;

  // Copies everything written after sequence number `since` into dst.
  // Returns the new sequence number. `reset` = client's seq is from before a
  // reboot; `truncated` = some bytes were overwritten before the client read them.
  uint32_t read(uint32_t since, char* dst, size_t dstCap, size_t* outLen, bool* reset,
                bool* truncated);
  uint32_t seq() const { return total_; }
  size_t capacity() const { return cap_; }

 private:
  void put(char c) {
    buf_[total_ % cap_] = c;
    total_++;
  }
  Print& out_;
  char* buf_;
  size_t cap_;
  volatile uint32_t total_ = 0;
  bool lineStart_ = true;
};
