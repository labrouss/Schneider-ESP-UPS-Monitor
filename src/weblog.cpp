#include "weblog.h"

#if defined(ESP32)
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
#define LOG_LOCK() portENTER_CRITICAL(&s_mux)
#define LOG_UNLOCK() portEXIT_CRITICAL(&s_mux)
#else  // ESP8266: async callbacks run in the same (SYS) context between loop() yields
#define LOG_LOCK()
#define LOG_UNLOCK()
#endif

size_t WebLog::write(const uint8_t* d, size_t n) {
  out_.write(d, n);  // serial first, outside the lock (may block)
  char ts[16];
  int tsl = 0;
  uint32_t ms = millis();
  tsl = snprintf(ts, sizeof(ts), "%5lu.%03lu ", (unsigned long)(ms / 1000), (unsigned long)(ms % 1000));
  LOG_LOCK();
  for (size_t i = 0; i < n; i++) {
    char c = (char)d[i];
    if (c == '\r') continue;
    if (lineStart_ && c != '\n') {
      for (int k = 0; k < tsl; k++) put(ts[k]);
      lineStart_ = false;
    }
    put(c);
    if (c == '\n') lineStart_ = true;
  }
  LOG_UNLOCK();
  return n;
}

uint32_t WebLog::read(uint32_t since, char* dst, size_t dstCap, size_t* outLen, bool* reset,
                      bool* truncated) {
  *reset = *truncated = false;
  LOG_LOCK();
  uint32_t total = total_;
  if (since > total) {  // client seq from a previous boot
    since = 0;
    *reset = true;
  }
  if (total - since > cap_) {
    since = total - cap_;
    *truncated = true;
  }
  size_t n = total - since;
  if (n > dstCap) n = dstCap;
  for (size_t i = 0; i < n; i++) dst[i] = buf_[(since + i) % cap_];
  LOG_UNLOCK();
  *outLen = n;
  return since + n;
}
