#!/usr/bin/env python3
"""
probe.py — talk to the Easy UPS 3S RS-485 Modbus port from a laptop with a
USB-RS485 adapter, BEFORE wiring the ESP. Only needs pyserial.

    pip install pyserial

    # find the right settings automatically (tries ASCII/RTU, baud, framing)
    python probe.py COM5 --scan            # Windows
    python probe.py /dev/ttyUSB0 --scan    # Linux

    # read and decode everything with known settings
    python probe.py COM5 --mode ascii --baud 9600 --format 8N1 --slave 1

    # raw dump of any register range
    python probe.py COM5 --raw 10000 56

Read-only: only function code 03 (read holding registers) is ever sent.
"""
import argparse
import sys
import time

try:
    import serial
except ImportError:
    sys.exit("pyserial missing: pip install pyserial")

# ---------------------------------------------------------------- framing ---
def crc16(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def lrc(data: bytes) -> int:
    return (-sum(data)) & 0xFF


def read_holding(port, mode, slave, start, count, timeout=1.0):
    pdu = bytes([slave, 3, start >> 8, start & 0xFF, count >> 8, count & 0xFF])
    port.reset_input_buffer()
    if mode == "ascii":
        port.write((":" + pdu.hex().upper() + f"{lrc(pdu):02X}\r\n").encode())
    else:
        c = crc16(pdu)
        port.write(pdu + bytes([c & 0xFF, c >> 8]))
    port.flush()

    deadline = time.time() + timeout
    buf = bytearray()
    want = 5 + 2 * count
    while time.time() < deadline:
        chunk = port.read(port.in_waiting or 1)
        if chunk:
            buf += chunk
            if mode == "ascii" and b"\n" in buf and b":" in buf:
                break
            if mode == "rtu" and (len(buf) >= want or (len(buf) >= 5 and buf[1] & 0x80)):
                break
    if not buf:
        raise TimeoutError("no response")

    if mode == "ascii":
        line = bytes(buf)
        line = line[line.index(b":") + 1:].strip()
        raw = bytes.fromhex(line.decode())
        if lrc(raw[:-1]) != raw[-1]:
            raise ValueError("LRC mismatch")
        frame = raw[:-1]
    else:
        n = 5 if buf[1] & 0x80 else want
        if len(buf) < n:
            raise ValueError(f"short frame ({len(buf)} of {n} bytes): {bytes(buf).hex()}")
        if crc16(bytes(buf[: n - 2])) != buf[n - 2] | (buf[n - 1] << 8):
            raise ValueError("CRC mismatch")
        frame = bytes(buf[: n - 2])

    if frame[0] != slave:
        raise ValueError(f"reply from slave {frame[0]}")
    if frame[1] == 0x83:
        raise ValueError(f"Modbus exception {frame[2]}")
    if frame[2] != 2 * count:
        raise ValueError(f"byte count {frame[2]} != {2 * count}")
    return [int.from_bytes(frame[3 + 2 * i: 5 + 2 * i], "big") for i in range(count)]


def open_port(dev, baud, fmt):
    bits, parity, stop = int(fmt[0]), fmt[1], int(fmt[2])
    return serial.Serial(
        dev, baud,
        bytesize=serial.SEVENBITS if bits == 7 else serial.EIGHTBITS,
        parity={"N": serial.PARITY_NONE, "E": serial.PARITY_EVEN, "O": serial.PARITY_ODD}[parity],
        stopbits=serial.STOPBITS_TWO if stop == 2 else serial.STOPBITS_ONE,
        timeout=0.05,
    )

# ------------------------------------------------------------------ decode ---
PH = ("L1", "L2", "L3")
GROUPS = [
    ("Bypass", 0, [("V", 0.1), ("A", 0.1), ("Hz", 0.01), ("PF", 0.01)]),
    ("Input", 12, [("V", 0.1), ("A", 0.1), ("Hz", 0.01), ("PF", 0.01)]),
    ("Output", 24, [("V", 0.1), ("A", 0.1), ("Hz", 0.01), ("PF", 0.01),
                    ("kVA", 0.1), ("kW", 0.1), ("kvar", 0.1), ("Load %", 0.1)]),
]
BATTERY = [
    (48, "Ambient temperature", 0.1, "°C", True), (49, "Battery voltage +", 0.1, "V", False),
    (50, "Battery voltage −", 0.1, "V", False), (51, "Battery current +", 0.1, "A", True),
    (52, "Battery current −", 0.1, "A", True), (53, "Battery temperature", 0.1, "°C", True),
    (54, "Runtime remaining", 0.1, "min", False), (55, "Battery capacity", 0.1, "%", False),
]
STATUS = {
    0: ("Load on source", ["none", "UPS", "bypass"]), 1: ("Battery status", ["inactive", "float", "boost", "discharge"]),
    2: ("Battery connected", ["NO", "yes"]), 3: ("Maintenance CB", ["open", "CLOSED"]), 4: ("EPO", ["no", "YES"]),
    5: ("Generator input", ["disconnected", "connected"]), 6: ("Input voltage fail", ["no", "YES"]),
    7: ("Bypass sequence", ["correct", "INCORRECT"]), 8: ("Bypass voltage", ["ok", "OUT OF TOLERANCE"]),
    9: ("Bypass", ["normal", "ABNORMAL"]), 10: ("Bypass overload", ["no", "YES"]), 11: ("Bypass overload timeout", ["no", "YES"]),
    12: ("Bypass untrack", ["no", "YES"]), 13: ("Transfer limit", ["no", "YES"]), 14: ("Output shorted", ["no", "YES"]),
    15: ("Battery EOD", ["no", "YES"]), 16: ("Battery test", ["none", "success", "not completed", "testing"]),
    17: ("Battery maintain", ["none", "success", "not completed", "running"]), 18: ("Manual bypass", ["no", "YES"]),
    19: ("Battery volt low", ["no", "YES"]), 20: ("Battery wiring", ["ok", "INCORRECT"]),
    21: ("Rectifier", ["off", "soft start", "active"]), 22: ("Inverter", ["off", "soft start", "active"]),
    23: ("Input neutral", ["connected", "LOST"]), 24: ("EOD inhibited", ["no", "YES"]),
    25: ("Rectifier inoperable", ["no", "YES"]), 26: ("Inverter inoperable", ["no", "YES"]),
    27: ("Rectifier overtemp", ["no", "YES"]), 28: ("Fan inoperable", ["no", "YES"]),
    29: ("Inverter overload", ["no", "YES"]), 30: ("Inverter overload timeout", ["no", "YES"]),
    31: ("Inverter overtemp", ["no", "YES"]), 32: ("Inverter protect", ["no", "YES"]), 33: ("Manual shutdown", ["no", "YES"]),
}


def s16(v):
    return v - 65536 if v > 32767 else v


def regs_ascii(regs):
    b = b"".join(r.to_bytes(2, "big") for r in regs).rstrip(b"\x00 ")
    return b.decode("ascii", "replace") if all(32 <= c < 127 or c == 0 for c in b) else b.hex()


def dump_all(port, mode, slave):
    dyn = read_holding(port, mode, slave, 10000, 56)
    time.sleep(0.05)
    st = read_holding(port, mode, slave, 10108, 34)
    time.sleep(0.05)
    try:
        stat = read_holding(port, mode, slave, 10071, 26)
    except Exception as e:  # identity block is optional
        stat = None
        print(f"(identity block failed: {e})")

    if stat:
        types = {1: "3in-3out", 2: "3in-1out", 3: "1in-1out", 4: "1in-3out"}
        print(f"SKU {regs_ascii(stat[4:9])}  serial {regs_ascii(stat[9:17])}  "
              f"{stat[24]} kVA  {types.get(stat[25], stat[25])}  "
              f"rect fw {stat[0]}.{stat[1]}  inv fw {stat[2]}.{stat[3]}  batteries {stat[23]}")
    print()
    for name, base, fields in GROUPS:
        print(f"{name:<7}" + "".join(f"{p:>10}" for p in PH))
        for i, (unit, k) in enumerate(fields):
            vals = [dyn[base + i * 3 + p] * k for p in range(3)]
            print(f"  {unit:<5}" + "".join(f"{v:>10.2f}" for v in vals))
    print()
    for off, label, k, unit, signed in BATTERY:
        v = (s16(dyn[off]) if signed else dyn[off]) * k
        print(f"  {label:<22}{v:8.1f} {unit}")
    print()
    for off, (label, names) in STATUS.items():
        v = st[off]
        txt = names[v] if v < len(names) else f"? ({v})"
        print(f"  {label:<26}{txt}")


def scan(dev, slave, start):
    combos = [(m, b, f) for m in ("ascii", "rtu") for b in (9600, 19200, 4800, 2400)
              for f in ("8N1", "8E1", "8N2", "7E1", "7N2", "7N1", "7O1", "8O1")]
    print(f"Scanning {len(combos)} combinations on {dev}, slave {slave} … (read 1 reg @ {start})")
    for m, b, f in combos:
        try:
            with open_port(dev, b, f) as p:
                regs = read_holding(p, m, slave, start, 1, timeout=0.6)
                print(f"\n✅ FOUND: mode={m} baud={b} format={f} → reg {start} = {regs[0]}")
                print(f"   Use: --mode {m} --baud {b} --format {f} --slave {slave}")
                return (m, b, f)
        except Exception as e:
            print(f"  {m:5} {b:5} {f}: {e}")
    print("\nNo response. Check: RS-485 enabled on the UPS (Communication Set = Normal, not Tuner),"
          "\nA/B polarity (swap them), GND connected, slave address.")
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port")
    ap.add_argument("--mode", choices=["ascii", "rtu"], default="ascii")
    ap.add_argument("--baud", type=int, default=9600)
    ap.add_argument("--format", default="8N1", help="e.g. 8N1, 8E1, 7E1, 7N2")
    ap.add_argument("--slave", type=int, default=1)
    ap.add_argument("--scan", action="store_true", help="try all common settings")
    ap.add_argument("--raw", nargs=2, type=int, metavar=("START", "COUNT"))
    ap.add_argument("--loop", type=float, metavar="SECONDS", help="repeat every N seconds")
    a = ap.parse_args()

    if a.scan:
        found = scan(a.port, a.slave, 10000)
        if not found:
            sys.exit(1)
        a.mode, a.baud, a.format = found
        print()

    with open_port(a.port, a.baud, a.format) as p:
        while True:
            if a.raw:
                regs = read_holding(p, a.mode, a.slave, a.raw[0], a.raw[1])
                for i, v in enumerate(regs):
                    print(f"{a.raw[0] + i:5d} 0x{a.raw[0] + i:04X}  {v:6d}  0x{v:04X}")
            else:
                dump_all(p, a.mode, a.slave)
            if not a.loop:
                break
            time.sleep(a.loop)
            print("-" * 60)


if __name__ == "__main__":
    main()
