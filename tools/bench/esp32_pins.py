#!/usr/bin/env python3
"""#595 bench: the ESP32-S3's default bus pins on hardware (DevKitC-1).

    python3 tools/bench/esp32_pins.py /dev/cu.usbserial-XXXX

Wiring: jumpers 15<->16 (Serial1 RX/TX) and 17<->18 (Serial2 RX/TX).

No command shows bytes arriving on a port, so the loopback proof is this: a
port looped back on itself and used as the console reads its own output as
commands and answers forever, loop() never leaves it, and the watchdog resets
the board (#716). A CSV output on the port sends the first bytes once in RUN.

A saved console secondary of SERIAL1 with 15<->16 jumpered loops at every
boot (the banner is the first byte), so every boot here first moves the
secondary to NONE in RAM, and the restore at the end puts the saved one back.

  1. boot: note the console secondary, move it to NONE; no reset for 12 s
  2. SYSTEM PINS: Serial1 on 15/16
  3. BUS SERIAL 2 ENABLE says RX=17, TX=18; USB console still answers;
     SYSTEM PINS: Serial2 on 17/18; 21 not claimed by Wire or serial
  4. Serial2 loop: console secondary SERIAL2 + CSV on SERIAL2, RUN -> reset
  5. Serial1 loop: console secondary SERIAL1 + CSV on SERIAL1, RUN -> reset
  6. BUS I2C 0 takes effect at boot: back up the config to bench_backups/
     (with the saved console secondary), BUS I2C 0, SAVE, reset; SYSTEM PINS:
     Wire on 8/9 beside Serial1 on 15/16; BUS I2C says it is up
  7. restore: JSON IMPORT the backup, the noted console secondary, SAVE;
     the dump matches the backup

Ends in RUN with the console secondary at NONE in RAM.
"""
import json, os, re, sys, time
import serial

if len(sys.argv) < 2:
    sys.exit(__doc__)
CSV = re.compile(r"^[A-Za-z][A-Za-z0-9_]*,[-0-9.naNA]+,[^,]*$")
s = serial.Serial()
s.port, s.baudrate, s.timeout = sys.argv[1], 115200, 0.05
s.dtr = s.rts = False
s.open()
results = []


def read_for(budget, until=None):
    t, out = time.time(), b""
    while time.time() - t < budget:
        out += s.read(8192)
        if until and until in out:
            break
    return "\n".join(l for l in out.decode(errors="replace").splitlines() if not CSV.match(l.strip()))


def cmd(c, wait=1.5):
    s.reset_input_buffer()
    s.write((c + "\r\n").encode())
    return read_for(wait)


def check(name, ok, detail=""):
    results.append((name, ok))
    print(f"{'PASS' if ok else 'FAIL'}  {name}" + (f"  ({detail.strip()[-300:]})" if detail and not ok else ""))


def boot():
    """Reset, then move the console secondary off any looped port before it
    hangs loop(). Returns the secondary the board booted with."""
    time.sleep(2)       # let a watchdog reboot finish first, or the board boots twice
    s.reset_input_buffer()
    s.rts = True
    time.sleep(0.1)
    s.rts = False
    read_for(12, b"Initialization complete")
    cmd("CONFIG", 1)
    st = cmd("CONSOLE STATUS", 1)
    m = re.search(r"Console:\s+\S+(?: \+ (\S+))?", st)   # "USB" or "USB + SERIAL1"
    r = cmd("CONSOLE TRANSPORT NONE SECONDARY", 1)
    if "Console secondary: NONE" not in r:
        sys.exit("could not move the console secondary to NONE:\n" + r[-400:])
    return (m.group(1) or "NONE") if m else None


def dump():
    s.reset_input_buffer()
    s.write(b"SYSTEM DUMP JSON\r\n")
    text = read_for(10, b"}\r\npreOBD>")
    i, j = text.find("{"), text.rfind("}")
    if i < 0 or j < i:
        sys.exit("no JSON in SYSTEM DUMP JSON reply:\n" + text[-500:])
    return json.loads(text[i:j + 1])


def pins():
    return {int(m.group(1)): m.group(2).strip()
            for m in re.finditer(r"Pin\s+(\d+):\s+.*?\s+-\s+(.+)", cmd("SYSTEM PINS", 2))}


def loop_resets(port):
    r = cmd(f"CONSOLE TRANSPORT {port} SECONDARY") + cmd(f"OUTPUT ADD CSV {port}")
    check(f"console secondary + CSV on {port} accepted", "ERROR" not in r, r)
    s.write(b"RUN\r\n")
    out = read_for(15, b"task_wdt")
    check(f"{port} loopback: the console reads its own output, watchdog resets", "task_wdt" in out, out[-300:])


# 1. boot and escape
saved_secondary = boot()
print(f"      console secondary at boot: {saved_secondary}")
check("console secondary noted at boot", saved_secondary is not None)
out = read_for(12)
check("no reset for 12 s with the secondary at NONE", "task_wdt" not in out and "Rebooting" not in out, out)

# 2. Serial1
p = pins()
check("SYSTEM PINS: Serial1 on 15/16", p.get(15) == "Serial1" and p.get(16) == "Serial1", str(p))

# 3. Serial2
r = cmd("BUS SERIAL 2 ENABLE", 2)
check("BUS SERIAL 2 ENABLE on RX=17, TX=18", "RX=17, TX=18" in r, r)
check("USB console still answers after Serial2 starts", "Firmware" in cmd("VERSION", 2))
p = pins()
check("SYSTEM PINS: Serial2 on 17/18", p.get(17) == "Serial2" and p.get(18) == "Serial2", str(p))
check("SYSTEM PINS: 21 not claimed by Wire or serial",
      not any(k in p.get(21, "") for k in ("Wire", "Serial")), str(p.get(21)))
print("      claims: " + ", ".join(f"{k}={p[k]}" for k in sorted(p) if not 26 <= k <= 37))

# 4. Serial2 loop
loop_resets("SERIAL2")

# 5. Serial1 loop
boot()
loop_resets("SERIAL1")

# 6. Wire beside Serial1, after a SAVE + reset
boot()
base = dump()
os.makedirs("bench_backups", exist_ok=True)
snap = time.strftime("bench_backups/esp32-pins-%Y%m%d-%H%M%S.json")
with open(snap, "w") as f:
    json.dump({"console_secondary": saved_secondary, "dump": base}, f, indent=1)
print(f"      config backed up to {snap} (console secondary {saved_secondary})")
r = cmd("BUS I2C 0", 2)
check("BUS I2C 0 accepted (SDA=8, SCL=9)", "SDA=8, SCL=9" in r, r)
check("SAVE", "Configuration saved" in cmd("SAVE", 3))
boot()
p = pins()
check("after reboot SYSTEM PINS: Wire on 8/9 beside Serial1 on 15/16",
      p.get(8) == "Wire" and p.get(9) == "Wire" and p.get(15) == "Serial1" and p.get(16) == "Serial1", str(p))
r = cmd("BUS I2C", 2)
check("BUS I2C says Wire is up on 8/9", "Active: Wire (SDA=8, SCL=9)" in r, r)

# 7. restore
payload = json.dumps(base, separators=(",", ":")).encode()
s.reset_input_buffer()
s.write(f"JSON IMPORT {len(payload)}\n".encode())
read_for(3, b"bytes")
s.write(payload)
r = read_for(8, b"preOBD>")
check("restore: JSON IMPORT applied", "pplied" in r, r)
if saved_secondary and saved_secondary != "NONE":
    r = cmd(f"CONSOLE TRANSPORT {saved_secondary} SECONDARY")
    check(f"restore: console secondary {saved_secondary}", "ERROR" not in r, r)
check("restore: SAVE", "Configuration saved" in cmd("SAVE", 3))
after_secondary = boot()
after = dump()
strip = lambda d: {k: v for k, v in d.items() if k not in ("firmware", "exportedAt", "timestamp")}
check("restore: dump matches the backup", strip(after) == strip(base))
check("restore: saved console secondary as at the start", after_secondary == saved_secondary,
      f"{after_secondary} vs {saved_secondary}")
cmd("RUN")

failed = [n for n, ok in results if not ok]
print(f"\n{len(results) - len(failed)}/{len(results)} passed" + (f"; FAILED: {', '.join(failed)}" if failed else ""))
sys.exit(1 if failed else 0)
