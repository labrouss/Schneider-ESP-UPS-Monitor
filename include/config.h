// config.h — compile-time defaults. Runtime settings live in LittleFS
// (/settings.json) and are edited from the web UI at /config.
#pragma once

#define FW_VERSION "1.3.0"

// ---- UART to the RS-485 module -------------------------------------------
// Default: hardware UART0 swapped to GPIO13 (RX, D7) / GPIO15 (TX, D8).
// This frees the USB serial pins; debug logs go to Serial1 (GPIO2, D4, TX only).
// Build with -DUPS_UART_SOFTSERIAL to use EspSoftwareSerial on D5/D6 instead
// (use this if your board will not boot with the RS-485 module attached — see README).
#ifndef UPS_SOFT_RX_PIN
#define UPS_SOFT_RX_PIN 14  // D5
#endif
#ifndef UPS_SOFT_TX_PIN
#define UPS_SOFT_TX_PIN 12  // D6
#endif

// ESP32 / ESP32-C3: hardware UART1 on these pins (avoid C3 strapping pins 2, 8, 9
// and USB pins 18/19). Logs go to the USB serial port.
// HW-726 / SZHAD-style modules label TXD/RXD by the MCU pin they connect to
// (verified on hardware): ESP TX -> module "TXD", ESP RX -> module "RXD".
#ifndef UPS_TX_PIN
#define UPS_TX_PIN 4  // -> module TXD
#endif
#ifndef UPS_RX_PIN
#define UPS_RX_PIN 5  // <- module RXD
#endif

// Driver-enable pin for MAX485-style modules with DE/RE. -1 = auto-direction module.
#ifndef UPS_DE_PIN
#define UPS_DE_PIN -1
#endif

// ---- Defaults (overridable at runtime) -------------------------------------
#define DEFAULT_HOSTNAME "ups-monitor"
#define DEFAULT_ADMIN_PASS "upsmonitor"  // CHANGE ME — also Wi-Fi AP + OTA password
#define DEFAULT_MB_MODE "ascii"          // Schneider default: ASCII, 9600, N, 1
#define DEFAULT_MB_BAUD 9600
#define DEFAULT_MB_PARITY 'N'
#define DEFAULT_MB_DATABITS 8
#define DEFAULT_MB_STOPBITS 1
#define DEFAULT_MB_SLAVE 1
#define DEFAULT_MB_TIMEOUT_MS 1000
#define DEFAULT_POLL_MS 5000

// ---- Behaviour ---------------------------------------------------------------
#define COMM_FAIL_THRESHOLD 3          // consecutive failed cycles before comm_ok=false
#define STATIC_REFRESH_MS (10UL * 60UL * 1000UL)
#define WIFI_CONNECT_TIMEOUT_MS 30000
#define AP_LINGER_AFTER_STA_MS 60000   // keep the setup AP this long after STA connects
#define LOG_BAUD 115200
