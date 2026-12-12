// sink.h — tiny output abstraction so the same writers work on device (Print /
// AsyncResponseStream / String) and on the host (std::string) for tests.
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

class Sink {
 public:
  virtual ~Sink() {}
  virtual void write(const char* s, size_t n) = 0;
  void puts(const char* s) { write(s, strlen(s)); }
  void printf(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    char buf[160];
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n < 0) {
      va_end(ap2);
      return;
    }
    if ((size_t)n < sizeof(buf)) {
      write(buf, (size_t)n);
    } else {  // rare long line: format again on the heap
      char* big = (char*)malloc((size_t)n + 1);
      if (big) {
        vsnprintf(big, (size_t)n + 1, fmt, ap2);
        write(big, (size_t)n);
        free(big);
      }
    }
    va_end(ap2);
  }
  // JSON string with escaping
  void jstr(const char* s) {
    write("\"", 1);
    for (const char* p = s; *p; p++) {
      char c = *p;
      if (c == '"' || c == '\\') {
        char e[2] = {'\\', c};
        write(e, 2);
      } else if ((unsigned char)c < 0x20) {
        printf("\\u%04x", (unsigned)c);
      } else {
        write(&c, 1);
      }
    }
    write("\"", 1);
  }
};
