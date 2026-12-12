#!/usr/bin/env bash
# Host-side tests: Modbus framing + output writers (JSON validity, Prometheus format).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=$(mktemp -d)
CXX=${CXX:-g++}
FLAGS="-std=c++17 -Wall -Wextra -Werror -Ilib/modbus_frame/src -Ilib/ups_model/src"

$CXX $FLAGS test/native/test_modbus_frame.cpp lib/modbus_frame/src/modbus_frame.cpp -o "$OUT/t_mb"
"$OUT/t_mb"

$CXX $FLAGS test/native/test_ups_model.cpp lib/ups_model/src/ups_model.cpp lib/ups_model/src/ups_sim.cpp -o "$OUT/t_ups"
"$OUT/t_ups" "$OUT"

python3 - "$OUT" <<'PY'
import json, re, sys, glob, os
d = sys.argv[1]
for f in sorted(glob.glob(os.path.join(d, "*.json"))):
    json.load(open(f))
print("JSON: all files parse")
line = re.compile(r'^[a-zA-Z_:][a-zA-Z0-9_:]*(\{([a-zA-Z_][a-zA-Z0-9_]*="[^"\\]*"(,|))*\})? -?[0-9.]+$')
for f in sorted(glob.glob(os.path.join(d, "*_metrics.txt"))):
    for n, l in enumerate(open(f).read().splitlines(), 1):
        if l.startswith("# HELP ") or l.startswith("# TYPE "):
            continue
        assert line.match(l), f"{os.path.basename(f)}:{n}: bad line: {l!r}"
print("Prometheus: all lines valid")
s = json.load(open(os.path.join(d, "outage_status.json")))
assert s["on_battery"] and s["health"] == "critical" and "OB" in s["ups_status"], s["ups_status"]
assert any(a["key"] == "input_fail" for a in s["alarms"])
n = json.load(open(os.path.join(d, "normal_status.json")))
assert n["health"] == "ok" and n["ups_status"] == "OL" and n["identity"]["sku"].startswith("E3SUPS10K")
assert n["output"]["phases"] == 1 and len(n["input"]["voltage"]) == 3
st = json.load(open(os.path.join(d, "stale_status.json")))
assert st["stale"] and not st["ok"] and st["health"] == "unknown"
assert "ups_input_voltage_volts" not in open(os.path.join(d, "stale_metrics.txt")).read()
print("Semantics: normal / outage / stale assertions passed")
PY
echo "Artifacts in $OUT"
