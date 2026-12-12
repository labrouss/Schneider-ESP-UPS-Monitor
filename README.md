# UPS ESP Monitor — Schneider Easy UPS 3S

ESP32-C3 / ESP8266 firmware that polls a **Schneider Electric Easy UPS 3S** over its **RS-485 Modbus** port. It serves:

| Endpoint | What | Auth |
|---|---|---|
| `GET /` | Live dashboard (SSE push, sparklines, three-phase table, alarms) | read |
| `GET /api/status` | Full nested JSON (for Fudo) | read |
| `GET /api/status?flat=1` | Flat `key: number` JSON (one field per metric) | read |
| `GET /metrics` | Prometheus text format, per-phase labels | read |
| `GET /api/health` | ESP + Modbus link health only | read |
| `GET /events` | Server-Sent Events, `status` event after every poll | read |
| `GET /log` | **Live log** page: everything printed to the serial port, plus optional **Modbus trace** (raw TX/RX frames) | read |
| `GET /api/log?since=N` | Log text since sequence `N` (JSON) | read |
| `POST /api/log/trace` | `on=1` / `on=0`: toggle the Modbus raw-frame trace (not persisted) | admin |
| `GET /config` | Settings page (Wi-Fi, Modbus, security, firmware upload) | admin |

**read** = open by default; once an API token is set it requires `Authorization: Bearer <token>`, `?token=<token>`, or the admin login.
**admin** = HTTP basic auth, user `admin`.

The firmware is **read-only toward the UPS**: it only ever sends Modbus function code 03.

---

## 1. Which port on the UPS

The Easy UPS 3S rear panel has a **DB9 RS-232** port and a **3-pin RS-485** terminal.

- **DB9 RS-232**: service port for Schneider's tool. **Not used.**
- **RS-485 terminal (A/B/GND)**: Modbus RTU/ASCII. **Use this.**

### Enable the RS-485 port first
Schneider's register map says the RS-485 port is **disabled by default**. It's enabled through the HMI or Tuner, which may need Schneider field service.
Field reports say the HMI setting **Communication Set** must be **Normal**. If it's set to *Tuner*, RS-485 won't answer.
While you're in that menu, note the **Modbus address**, **mode (ASCII/RTU)** and **baud**.
Schneider's defaults are **9600 baud, ASCII, no parity, 1 stop bit, slave 1**.

## 2. Test with a laptop first (recommended)

Use a USB↔RS-485 adapter (about €5) and `tools/probe.py`:

```bash
pip install pyserial
python tools/probe.py COM5 --scan               # finds mode/baud/framing automatically
python tools/probe.py COM5 --mode ascii --baud 9600 --format 8N1 --slave 1
python tools/probe.py COM5 --raw 10000 56       # raw register dump
```

If `--scan` finds nothing, check these in order:
1. RS-485 enabled on the UPS (Communication Set = Normal).
2. A/B swapped. Vendors label A and B inconsistently, so try both ways.
3. GND connected.
4. Slave address.

Whatever settings `--scan` reports, enter them on the ESP's `/config` page.

## 3. Hardware

### ESP32-C3 (recommended)

| Part | Notes |
|---|---|
| ESP32-C3 dev board (4 MB flash) | Hardware UART1 for RS-485; USB stays free for logs and flashing |
| TTL↔RS-485 module, **auto direction**, 3.3 V/5 V | Power it from **3V3** so its logic levels match the C3 |

```
 Easy UPS 3S RS-485          RS-485 module (auto dir)        ESP32-C3
 ─────────────────           ────────────────────────        ────────
   A (+) ─────────────────────── A+
   B (−) ─────────────────────── B−
   GND ───────────────────────── GND (screw side, if present)
                                 VCC ──────────────────────── 3V3
                                 GND ──────────────────────── GND
                                 TXD ──────────────────────── GPIO4  (UART1 TX)
                                 RXD ──────────────────────── GPIO5  (UART1 RX)
```

- Pins can be changed at build time with `-DUPS_RX_PIN=… -DUPS_TX_PIN=…`. Avoid GPIO2/8/9 (strapping) and GPIO18/19 (USB).
- **Verified on the HW-726 / SZHAD auto-direction module:** its TXD/RXD labels name the *MCU* pin they connect to. ESP TX (IO4) → module **TXD**, ESP RX (IO5) → module **RXD**. Other modules may use the opposite convention. If the UPS never answers, tick **Swap RX/TX pins** on `/config`, or just run auto-detect, which tries both.
- The module's TXD/RXD LEDs sit on the TTL lines, so they blink whenever those lines toggle. They show the ESP is transmitting, not that data reaches the RS-485 pair.
- Logs go to **UART0 (GPIO20/21)** at 115200, which reaches the PC through the board's USB-serial chip. That's the right setting for **ESPC3-12 / ESP-C3-12F** boards like this one. If your board's USB-C is wired straight to the C3 (GPIO18/19, as on the "SuperMini"), set `-DARDUINO_USB_CDC_ON_BOOT=1`. This affects logging only.
- On ESPC3-12 boards, GPIO4/GPIO5 are module pins 6/7, labelled `IO4`/`IO5` on the header.

### ESP8266 (Wemos D1 mini, alternative)

| Part | Notes |
|---|---|
| Wemos D1 mini (ESP8266, 4 MB) | NodeMCU also works (`-e nodemcuv2`) |
| RS-485↔TTL module, **3.3 V, automatic direction** | e.g. "XY-017" or "TTL-RS485 auto flow". With MAX485 DE/RE modules, build with `-DUPS_DE_PIN=12` |
| 5 V USB supply | Keep the ESP next to the UPS. Short twisted-pair cable to the terminal |

```
 Easy UPS 3S RS-485            RS-485 module            D1 mini
 ─────────────────            ──────────────           ─────────
   A (+) ─────────────────────── A
   B (−) ─────────────────────── B
   GND ───────────────────────── GND ─────────────────── GND
                                 VCC ─────────────────── 3V3
                                 TXD/RO ──────────────── D7  (GPIO13, RX)
                                 RXD/DI ──────────────── D8  (GPIO15, TX)
                                                         D4  (GPIO2)  debug log out @115200
```

> **GPIO15 boot caveat:** D8/GPIO15 must be LOW at power-on. Some RS-485 modules have a pull-up on their RX/DI pin, and that stops the ESP from booting. If the board won't start with the module attached, use the **soft-serial build** instead (`d1_mini_softserial`). It puts the module on **D5 (RX) / D6 (TX)** and sends logs to USB serial.

**Termination:** for a single short point-to-point run, leave the 120 Ω terminator off, or fit it only at the far end if communication is unreliable.

## 4. Build & flash

### PlatformIO (recommended)
```bash
pio run -e esp32c3 -t upload            # ESP32-C3, first flash over USB
pio run -e esp32c3_sim -t upload        # ESP32-C3 simulated UPS
pio run -e esp32c3_ota -t upload        # ESP32-C3 over Wi-Fi (edit --auth to your admin password)
# ESP8266:
pio run -e d1_mini -t upload            # first flash over USB
pio run -e d1_mini_sim -t upload        # simulated UPS (test dashboard/Fudo without hardware)
pio run -e d1_mini_softserial -t upload # RS-485 on D5/D6
pio run -e d1_mini_ota -t upload        # later: over Wi-Fi (edit --auth to your admin password)
```

### Prebuilt binaries (`firmware/`)
| File | Variant |
|---|---|
| `ups-monitor-esp32c3-merged.bin` | **ESP32-C3**: full image (bootloader + partitions + app), flash at `0x0` |
| `ups-monitor-esp32c3-ota.bin` | ESP32-C3 app only: for the web upload on `/config` |
| `ups-monitor-esp32c3-SIMULATION-merged.bin` / `-ota.bin` | ESP32-C3 with fake data |
| `ups-monitor-d1mini.bin` | Standard: hardware UART on D7/D8, auto-direction module |
| `ups-monitor-d1mini-softserial.bin` | RS-485 on D5/D6 |
| `ups-monitor-d1mini-de12.bin` | MAX485 module with DE/RE tied to D6 (GPIO12) |
| `ups-monitor-d1mini-SIMULATION.bin` | Fake data; mains failure every 10 min for 90 s |

```bash
pip install esptool
# ESP32-C3 (hold BOOT while plugging in if the port does not appear)
esptool --chip esp32c3 --port COM5 write-flash 0x0 firmware/ups-monitor-esp32c3-merged.bin
# ESP8266
esptool --port COM5 write-flash 0x0 firmware/ups-monitor-d1mini.bin
```
Toolchains and libraries used for the prebuilt binaries:
- **ESP32-C3:** Arduino-ESP32 3.3.9, AsyncTCP 4.0.0. Minimal-SPIFFS partitions: 1.9 MB app ×2 for OTA, 128 KB LittleFS.
- **ESP8266:** Arduino core 3.1.2, ESPAsyncTCP 2.0.0. 4 MB flash, 2 MB file system.
- **Both:** ESPAsyncWebServer 3.12.1, ArduinoJson 7.4.2.

## 5. First-time setup

1. After flashing, the ESP opens the Wi-Fi AP **`UPS-Monitor-XXXX`** (password `upsmonitor`).
2. Browse to **http://192.168.4.1/config** and log in as `admin` / `upsmonitor`.
3. Fill in these settings, then click **Save & restart**:
   - your Wi-Fi network (with a static IP if you want one);
   - a **new admin password**;
   - an optional **API token**;
   - the Modbus settings that `probe.py` found.
4. The device joins your network as **http://ups-monitor.local** (mDNS), or use the IP address.

If Wi-Fi is unreachable for 30 s, the setup AP comes back automatically. It shuts itself off 60 s after the ESP reconnects.

---

## 6. Fudo integration

Point an HTTP/JSON monitor at `http://ups-monitor.local/api/status`. With a token set, add the header `Authorization: Bearer <token>`.

### Suggested checks
| Check | JSON path | Alert when |
|---|---|---|
| UPS reachable | `$.ok` | `false` |
| Overall health | `$.health` | `!= "ok"` (`warning` = bypass/minor alarm, `critical` = on battery/major alarm, `unknown` = no data) |
| On battery | `$.on_battery` | `true` |
| Low battery | `$.low_battery` | `true` |
| Active alarms | `$.alarms_active` | `> 0`. Labels are in `$.alarms[*].label` |

### Suggested graphs
| Series | JSON path |
|---|---|
| Load per phase % | `$.output.load_pct[0..2]` |
| Output kW total | `$.totals.output_kw` |
| Battery charge % | `$.battery.charge_pct` |
| Runtime (s) | `$.battery.runtime_s` |
| Input voltage L1/L2/L3 | `$.input.voltage[0..2]` |
| Input frequency | `$.input.frequency[0]` |
| Battery temperature | `$.battery.temperature_c` |

If Fudo prefers one number per key, use **`/api/status?flat=1`**. It gives keys like `input_voltage_l1`, `output_load_pct_l1`, `battery_charge_pct`, `battery_runtime_s`, `comm_ok`, and so on.

Example (`/api/status`, simulated, abbreviated):
```json
{
  "ok": true, "stale": false, "health": "ok", "ups_status": "OL",
  "online": true, "on_battery": false, "on_bypass": false, "low_battery": false,
  "state": {"load_source": "ups", "battery_state": "float", "rectifier_state": "active", "inverter_state": "active", "...": "..."},
  "alarms_active": 0, "alarms": [],
  "identity": {"model": "Easy UPS 3S", "sku": "E3SUPS10K3", "serial": "…", "type": "3in-1out", "input_phases": 3, "output_phases": 1, "rating_kva": 10},
  "input":  {"phases": 3, "voltage": [231.6, 229.4, 232.1], "current": [5.4, 5.4, 5.4], "frequency": [50.02, 50.02, 50.02], "pf": [0.99, 0.99, 0.99]},
  "output": {"phases": 1, "voltage": [230.1], "current": [16.5], "kw": [3.5], "load_pct": [38.2], "...": "..."},
  "totals": {"output_kw": 3.5, "output_kva": 3.8, "load_pct_max": 38.2},
  "battery": {"charge_pct": 100.0, "runtime_s": 2040, "runtime_min": 34.0, "voltage_pos": 222.0, "temperature_c": 26.5, "...": "..."},
  "comm": {"ok": true, "last_ok_age_s": 2, "polls": 812, "errors": 3, "last_error": "", "mode": "ascii", "baud": 9600},
  "device": {"fw": "1.0.0", "hostname": "ups-monitor", "ip": "10.0.0.50", "rssi_dbm": -61, "uptime_s": 4062}
}
```

`ups_status` uses NUT-style tokens: `OL`, `OB`, `BYPASS`, `OFF`, `LB`, `CHRG`, `CAL` (battery test running) and `ALARM`.

## 7. Prometheus

```yaml
scrape_configs:
  - job_name: ups
    scrape_interval: 15s
    static_configs: [{targets: ["ups-monitor.local:80"]}]
    # authorization: {credentials: "<api token>"}   # if a token is set
```

Metric families (per-phase metrics carry `phase="L1|L2|L3"`):

```
ups_up                                  1 if the UPS answered recently (measurements are only exported when 1)
ups_info{model,sku,serial,type,rectifier_fw,inverter_fw} 1
ups_rating_kva
ups_online / ups_on_battery / ups_on_bypass / ups_low_battery
ups_load_source, ups_battery_state, ups_rectifier_state, ups_inverter_state, ups_generator_input,
ups_battery_test_result, ups_battery_maintain_result         (raw enum; HELP lists values)
ups_alarm{name,severity}                0/1 for 27 alarm conditions
ups_alarms_active
ups_input_{voltage_volts,current_amps,frequency_hertz,power_factor}{phase}
ups_bypass_{voltage_volts,current_amps,frequency_hertz,power_factor}{phase}
ups_output_{voltage_volts,current_amps,frequency_hertz,power_factor,
            apparent_power_kva,active_power_kw,reactive_power_kvar,load_percent}{phase}
ups_output_active_power_total_kw, ups_output_load_max_percent
ups_battery_charge_percent, ups_battery_runtime_seconds
ups_battery_voltage_volts{pole}, ups_battery_current_amps{pole}
ups_battery_temperature_celsius, ups_ambient_temperature_celsius
ups_modbus_polls_total, ups_modbus_errors_total, ups_modbus_last_success_age_seconds
ups_esp_uptime_seconds, ups_esp_wifi_rssi_dbm, ups_esp_free_heap_bytes
```

Example alert rules:
```yaml
- alert: UPSOnBattery
  expr: ups_on_battery == 1
  for: 30s
- alert: UPSCommLost
  expr: ups_up == 0 or absent(ups_up)
  for: 2m
- alert: UPSPhaseOverload
  expr: ups_output_load_percent > 85
  for: 5m
```

## 8. Register map used

Source: Schneider *Modbus Register Map: Easy UPS 3S Pro* (990-66234). It matches the *Easy UPS 3S RS485 Modbus Register Map*. Addresses are on-the-wire values (Modicon 50001 = 10000 = 0x2710), read with FC03.

| Block | Addresses | Content |
|---|---|---|
| Measurements | 10000–10055 (56 regs) | bypass / input / output per phase, battery |
| Identity | 10071–10096 (26 regs) | rectifier/inverter FW, SKU, serial, ratings, UPS type |
| Status | 10108–10141 (34 regs) | load source, battery state, 27 alarm flags |

The poller reads three blocks per cycle (identity is refreshed every 10 min). A block read that starts on a valid register returns zeros for reserved registers.
On **3-in/1-out** models (UPS type 2), only phase A of output and bypass is used. The firmware detects the type and reports `output_phases: 1`.

**Assumptions to verify on the real unit:**
- Battery currents and temperatures are decoded as **signed** 16-bit, in case charging current is reported as negative. The map lists them as UINT16.
- SKU (5 regs) and serial (8 regs) are decoded as ASCII, two characters per register. If they come out as hex, the UPS stores them differently. That's cosmetic only.

## Auto-detect (v1.1)
On `/config` → **Auto-detect Modbus settings** → **Start**. The ESP tries both RX/TX pin orders (ESP32/soft-serial builds), ASCII/RTU × 2400–38400 baud × 8N1/7E1/7N2/8E1/7N1/8N2/7O1/8O1 (and slave 1 if you configured another), reading one register at 10000. It stops at the first answer and, by default, saves the result.
- **Green line:** the UPS answered with these settings.
- **Amber line:** bytes came back but didn't parse. Wiring works; the polarity or format is off.
- **Nothing:** swap A/B on the module and run again; then check GND and `Com set = Normal`.

The same scan is available over HTTP (admin auth): `POST /api/scan` (`apply=0` to only report), `GET /api/scan`, `POST /api/scan/stop`.

### RX/TX pin swap (v1.2)
RS-485 modules don't agree on whether *TXD/RXD* name the module's pins or the MCU pins they connect to. On ESP32-C3 builds, `/config` → **Swap RX/TX pins** exchanges IO4/IO5 in software, so no re-soldering is needed. Auto-detect tries both pin orders.

## 9. Troubleshooting

| Symptom | Fix |
|---|---|
| `comm.last_error` = `timeout` | Port disabled (Communication Set), A/B swapped, wrong baud/mode, wrong slave address |
| `lrc mismatch` / `crc mismatch` | Wiring noise, or wrong data bits/parity. Run `probe.py --scan` |
| `bad ascii frame` | Mode set to ASCII but the UPS is in RTU (or the other way round) |
| `modbus exception 2` | Illegal address. The firmware may not match this register map variant; dump with `probe.py --raw` |
| Which UPS pin is A / B? | With the module disconnected, measure DC volts from the GND pin. The pin reading **higher at idle** (≈5 V on the Easy UPS 3S) is **A/+**; the lower one (≈2 V) is **B/−** |
| ESP won't boot with module attached | GPIO15 pull-up; use the soft-serial build |
| Debug log | Open **http://&lt;esp&gt;/log** in a browser and tick *Modbus trace* to see each frame sent and received. Over cable: ESP32-C3: USB serial 115200. ESP8266: D4 (GPIO2) TX at 115200 via a USB-TTL adapter (soft-serial build: normal USB serial) |

## 10. Project layout

```
platformio.ini
include/config.h             compile-time defaults (pins, thresholds)
src/main.cpp                 Wi-Fi, poller, HTTP routes, auth, OTA
src/platform.h               ESP8266 / ESP32 differences
src/modbus_client.*          RS-485 transport (RTU/ASCII, DE pin, timing)
src/settings.*               LittleFS JSON settings
src/web_pages.h              dashboard + config pages (no external assets)
lib/modbus_frame/            pure C++ framing: CRC16, LRC, encode/parse (host-tested)
lib/ups_model/               register map, decoding, JSON/Prometheus writers, simulator (host-tested)
test/native/                 host unit tests
tools/run_tests.sh           runs host tests + validates JSON & Prometheus output
tools/probe.py               laptop RS-485 probe/scanner
firmware/                    prebuilt .bin files
```
