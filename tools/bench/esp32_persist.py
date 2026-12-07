#!/usr/bin/env python3
"""#704 bench: the configuration survives a reset on an ESP32-S3-DevKitC-1.

    python3 tools/bench/esp32_persist.py /dev/cu.usbserial-XXXX

Run on a unit that already has a SAVEd configuration with at least one input.
One port session (opening the CP2102N port resets the board; see
esp32_serial.py); resets between phases pulse EN over RTS.

  1. baseline SYSTEM DUMP JSON, saved to bench_backups/ first
  2. LOAD drops an unsaved edit, and "Unsaved changes" follows (yes, then no)
  3. SYSTEM RESET CONFIG CONFIRM persists: no inputs after it, nor after a
     hardware reset
  4. JSON IMPORT of the baseline, SAVE, hardware reset: the dump matches the
     baseline

Step 4 SAVEs the baseline back, so the unit ends where it started.
"""
import copy, json, os, re, sys, time
import serial

if len(sys.argv) < 2:
    sys.exit(__doc__)
CSV = re.compile(r"^[A-Za-z][A-Za-z0-9_]*,[-0-9.naNA]+,[^,]*$")

s = serial.Serial()
s.port, s.baudrate, s.timeout = sys.argv[1], 115200, 0.1
s.dtr = s.rts = False
s.open()
results = []


def read_for(budget, until=None):
    t, out = time.time(), b""
    while time.time() - t < budget:
        out += s.read(8192)
        if until and until in out:
            break
    lines = out.decode(errors="replace").splitlines()
    return "\n".join(l for l in lines if not CSV.match(l.strip()))


def wait_boot():
    # The banner's last prompt comes before the mode switch; give it room.
    out = read_for(10, b"Watchdog ")
    return out + read_for(1)


def hw_reset():
    s.reset_input_buffer()
    s.rts = True
    time.sleep(0.1)
    s.rts = False
    return wait_boot()


def cmd(c, wait=1.5):
    s.reset_input_buffer()
    s.write((c + "\r\n").encode())
    return read_for(wait)


def dump():
    text = cmd("SYSTEM DUMP JSON", 4)
    i, j = text.find("{"), text.rfind("}")
    return json.loads(text[i:j + 1])


def comparable(d):
    d = copy.deepcopy(d)
    for k in ("firmware", "exportedAt", "timestamp"):
        d.pop(k, None)
    return d


def check(name, ok, detail=""):
    results.append((name, ok))
    print(f"{'PASS' if ok else 'FAIL'}  {name}" + (f"  ({detail})" if detail and not ok else ""))


def unsaved():
    m = re.search(r"Unsaved changes: (\w+)", cmd("SYSTEM STATUS"))
    return m.group(1) if m else "?"


wait_boot()
cmd("CONFIG")
base = dump()
os.makedirs("bench_backups", exist_ok=True)
snap = time.strftime("bench_backups/esp32-persist-%Y%m%d-%H%M%S.json")
with open(snap, "w") as f:
    json.dump(base, f, indent=1)
print(f"baseline: {len(base.get('inputs', []))} inputs, saved to {snap}")
assert base.get("inputs"), "needs a SAVEd configuration with at least one input"

# 2. LOAD drops an unsaved edit
check("clean after boot", unsaved() == "no")
cmd("SYSTEM UNITS ELEVATION FT")
check("an edit reads unsaved", unsaved() == "yes")
cmd("LOAD", 3)
check("LOAD reads clean again", unsaved() == "no")
check("LOAD restored the saved config", comparable(dump()) == comparable(base))

# 3. SYSTEM RESET CONFIG persists
s.reset_input_buffer()
s.write(b"SYSTEM RESET CONFIG CONFIRM\r\n")
wait_boot()
cmd("CONFIG")
check("no inputs after SYSTEM RESET CONFIG", not dump().get("inputs"))
hw_reset()
cmd("CONFIG")
check("still no inputs after a hardware reset", not dump().get("inputs"))

# 4. JSON IMPORT + SAVE survives a reset
payload = json.dumps(base, separators=(",", ":")).encode()
s.reset_input_buffer()
s.write(f"JSON IMPORT {len(payload)}\n".encode())
head = read_for(3, b"bytes")
s.write(payload)
reply = read_for(8, b"preOBD>")
check("JSON IMPORT applied", "Applied" in reply or "applied" in reply, (head + reply)[-300:])
save = cmd("SAVE", 3)
check("SAVE reported success", "Configuration saved" in save and "NOT saved" not in save, save[-300:])
check("clean after SAVE", unsaved() == "no")
boot = hw_reset()
check("boot loaded the config", "loaded from EEPROM" in boot and "No valid config" not in boot)
cmd("CONFIG")
after = dump()
same = comparable(after) == comparable(base)
if not same:
    for k in sorted(set(comparable(after)) | set(comparable(base))):
        if comparable(after).get(k) != comparable(base).get(k):
            print(f"  differs: {k}")
check("dump after reset matches the baseline", same)
cmd("RUN")

failed = [n for n, ok in results if not ok]
print(f"\n{len(results) - len(failed)}/{len(results)} passed" + (f"; FAILED: {', '.join(failed)}" if failed else ""))
sys.exit(1 if failed else 0)
