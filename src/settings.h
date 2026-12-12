#pragma once
#include <Arduino.h>

struct Settings {
  char wifiSsid[33] = "";
  char wifiPass[65] = "";
  char hostname[33] = "";
  char adminPass[33] = "";
  char apiToken[49] = "";  // empty = read endpoints are open
  // static IP (all empty = DHCP)
  char ip[16] = "", gateway[16] = "", subnet[16] = "", dns[16] = "";
  // Modbus
  char mbMode[6] = "";  // "ascii" | "rtu"
  uint32_t mbBaud = 0;
  char mbParity = 'N';  // N | E | O
  uint8_t mbDataBits = 8;
  uint8_t mbStopBits = 1;
  uint8_t mbSlave = 1;
  uint16_t mbTimeoutMs = 1000;
  uint32_t pollMs = 5000;
  bool uartSwap = false;  // swap ESP RX/TX pins (ESP32 / soft-serial builds)

  void setDefaults();
  bool load();  // returns false if no file (defaults applied)
  bool save() const;
  bool isAscii() const { return strcmp(mbMode, "ascii") == 0; }
  bool defaultPassword() const;
};

extern Settings settings;
