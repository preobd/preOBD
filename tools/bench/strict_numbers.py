#!/usr/bin/env python3
"""#819 bench: a mistyped number is refused, says why and changes nothing.

    python3 tools/bench/strict_numbers.py PORT RPM_PIN SPARE_PIN [--expect-old]

Needs a W_PHASE_RPM input on RPM_PIN, any analog input on A0, a
free, unwired analog SPARE_PIN, and no unsaved changes. Sends
typos and compares SYSTEM DUMP JSON before and after; then valid numbers, which
must still work. Works in CONFIG and in RAM only: never SAVEs, ends with a reboot,
and compares the config once more. --expect-old only prints what an older firmware
does. About a minute.
"""
import json, re, sys, time
import serial

if len(sys.argv) < 4:
    sys.exit(__doc__)
port, R, T = sys.argv[1:4]
old = "--expect-old" in sys.argv
s = serial.Serial(port, 115200, timeout=0.05)
fails = 0


def cmd(c, wait=5.0):
    s.reset_input_buffer(); s.write((c + "\r\n").encode())
    o, end = b"", time.time() + wait
    while time.time() < end:
        o += s.read(8192)
        if re.search(rb"(preOBD|CONFIG)[^\n]*> ?$", o) and not s.in_waiting:
            break
    return o.decode(errors="replace").replace("\r", "")


def config():
    t = cmd("SYSTEM DUMP JSON", 15)
    j, _ = json.JSONDecoder().raw_decode(t[t.index("{"):])

    def strip(o):
        if isinstance(o, dict):
            return {k: strip(v) for k, v in o.items() if k not in ("value", "firmware", "mode")}
        return [strip(i) for i in o] if isinstance(o, list) else o
    return strip(j), j["firmware"].get("unsaved")


def check(ok, text):
    global fails
    fails += not ok
    print(("ok    " if ok else "FAIL  ") + text, flush=True)


BAD = f"""SET CAN 268
SET CAN 0x10C
SET {R} OBD_PID 0x10C
SET {R} OBD_PID 1x
SET {R} OBD_LENGTH 2x
SET {R} ALARM MAX 12O
SET {R} ALARM MIN x
SET {R} ALARM 5OO 6500
SET {R} ALARM 500 6,500
SET {R} ALARM nan 6500
RULE ADD {R} ABOVE 22O
RULE ADD {R} BELOW 5e
RULE ADD {R} OUTSIDE 1OO 200
RULE ADD {R} ABOVE 6000 HYST 1O
SET {R} CAL RPM 12x 3.0 2000 100 8000
SET {R} CAL RPM 12 3,0 2000 100 8000
SET {R} CAL RPM 12 3.0 2OOO 100 8000
SET {R} CAL RPM 12 3.0 2000 1OO 8000
SET {R} CAL RPM 12 3.0 2000 100 73536
SET {R} CAL RPM 268 3.0 2000 100 8000
SET {R} CAL RPM 12 3.0 1.O 2000 100 8000
SET A0 CAL BIAS 1OOO
BUS I2C CLOK
BUS I2C 256
BUS I2C CLOCK 4OO
BUS SPI x
BUS SPI CLOCK 4000000Hz
BUS SERIAL 257 BAUDRATE 9600
BUS SERIAL 1x BAUDRATE 9600
BUS SERIAL 1 BAUDRATE 96OO
BUS CAN CAN1 BAUDRATE 500000x
JSON IMPORT 12x
TEST INJECT {R} 65O
AT 1x AT""".splitlines()

# On spare pin T, a temporary input of each type, or its calibration is refused for the type
TYPED = [("VEHICLE_SPEED HALL_SPEED", ["CAL SPEED 100 2OOO 3.73 2000 300", "CAL SPEED 356 2000 3.73 2000 300",
                                       "CAL SPEED 100 2000 3.73 1.O 2000 300"], "CAL SPEED 100 2000 3.73 1.0 2000 300"),
         ("COOLANT_TEMP VDO_120C_STEINHART", ["CAL STEINHART 10000 0.001129 0.0002341 x"],
          "CAL STEINHART 10000 0.001129 0.0002341 0.00000008775"),
         ("COOLANT_TEMP GENERIC_NTC_BETA", ["CAL BETA 10000 39S0 10000 25"], "CAL BETA 10000 3950 10000 25"),
         ("OIL_PRESSURE GENERIC_PRESSURE_150PSI", ["CAL PRESSURE_LINEAR 0.5 2.5 0.0 7,0", "DIVIDER 0.6x"],
          "CAL PRESSURE_LINEAR 0.5 2.5 -1 7.5"),
         ("OIL_PRESSURE VDO_5BAR_CURVE", ["CAL PRESSURE_POLY 184 -6.75e-4 2.54e-6 1.87e-"],
          "CAL PRESSURE_POLY 184 -6.75e-4 2.54e-6 1.87e-9"),
         ("PRIMARY_BATTERY VOLTAGE_DIVIDER", ["CAL VOLTAGE_DIVIDER 100000 68OO", "CAL VOLTAGE_DIVIDER 100000 6800 1.O"],
          "CAL VOLTAGE_DIVIDER 100000 6800 1.01 -0.05")]

# command, what its reply must hold
GOOD = [(f"SET {R} CAL RPM 12 2.8 1.02 1500 90 8000", "calibration set"),
        (f"SET {R} CAL RPM 14 2.5 2000 100 65535", "calibration set"),
        (f"SET {R} OBD_PID 0x0C", "0C"), (f"SET {R} OBD_PID 12", "0x0c"),
        (f"SET {R} OBD_LENGTH 2", "length set"),
        (f"SET {R} ALARM 500.5 6500", "Alarm Rule"), (f"SET {R} ALARM MAX 6.2e3", "Alarm Rule"),
        (f"RULE ADD {R} OUTSIDE -5 7000 HYST 10.5 WARNING", "Rule"),
        ("BUS I2C CLOCK 400", "400"), ("BUS SPI CLOCK 4000000", "4.0MHz"),
        ("BUS SERIAL 1 BAUDRATE 115200", "115200"), (f"TEST INJECT {R} 650", "650.00"),
        (f"TEST INJECT {R} NAN", "Injecting"), ("TEST CLEAR", "")]

time.sleep(0.3)
cmd("CONFIG")
before, unsaved = config()
if unsaved:
    sys.exit("the board has unsaved changes: SAVE or reboot first")
last = before
for i in range(0, len(BAD), 1 if old else 6):
    group = BAD[i:i + (1 if old else 6)]
    for c in group:
        r = cmd(c)
        if "Ready for 12 bytes" in r:
            cmd("x" * 12)   # what an older firmware now waits for
        said = next((l for l in r.split("\n")[1:] if l.strip() and "> " not in l[-9:]), "")
        if old:
            print(f"      {c:55} {said[:70]}", flush=True)
        else:
            check("ERROR" in r and "Ready" not in r, f"{c:52} {said[:80]}")
    now, _ = config()
    if old:
        if now != last:
            print("        ^ changed the config")
        last = now
    else:
        check(now == before, "      config unchanged")
if not old:
    for kind, bad, good in TYPED:
        r = cmd(f"SET {T} {kind}")
        base, _ = config()
        if base == before or "ERROR" in r:
            sys.exit(f"could not set up {kind} on {T}: {r}")
        for c in bad:
            r = cmd(f"SET {T} {c}")
            said = next((l for l in r.split("\n") if "ERROR" in l), "accepted")
            check("is not a" in said or "must be" in said, f"SET {T} {c:47} {said[:80]}")
        check(config()[0] == base, "      config unchanged")
        r = cmd(f"SET {T} {good}")
        check("ERROR" not in r and "set" in r, f"SET {T} {good:47} accepted")
        cmd(f"CLEAR {T}")
    check(config()[0] == before, "temporary inputs gone")
    for c, want in GOOD:
        r = cmd(c)
        check("ERROR" not in r and want in r, f"{c:52} accepted")
        if "ERROR" in r or want not in r:
            print(r)
s.write(b"SYSTEM REBOOT\r\n"); s.close()
end = time.time() + 25
time.sleep(4)
while time.time() < end:
    try:
        s = serial.Serial(port, 115200, timeout=0.05); break
    except serial.SerialException:
        time.sleep(0.3)
time.sleep(4)
after, unsaved = config()
check(after == before and not unsaved, "after the reboot the saved config is as it was")
print("FAILED" if fails else "PASSED")
sys.exit(bool(fails))
