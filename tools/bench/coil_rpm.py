#!/usr/bin/env python3
"""#816 bench: COIL_RPM reads ignition pulses, and a ringing coil isn't counted twice.

    python3 tools/bench/coil_rpm.py GENERATOR_PORT BOARD_PORT RPM_PIN

A Teensy 4.0 running tools/bench/rpm_pulse_gen makes the sparks on pin 20 (3.3 V);
wire it to the board's RPM pin and join the grounds. The board needs an input for
ENGINE_RPM on RPM_PIN and no unsaved changes. The sensor is changed in RAM only:
never SAVEs, ends with a reboot and compares the config. About a minute.
The ringing is simulated, not a real coil's.
"""
import json, re, statistics as st, sys, time
import serial

if len(sys.argv) != 4:
    sys.exit(__doc__)
gen = serial.Serial(sys.argv[1], 115200, timeout=0.5)
port, R = sys.argv[2:]
s = serial.Serial(port, 115200, timeout=0.02)
time.sleep(0.3)
fails = 0


def g(c):
    gen.reset_input_buffer(); gen.write((c + "\n").encode())
    r = gen.readline().decode().strip()
    if r != "OK":
        sys.exit(f"generator: {c!r} -> {r!r}")
    return time.time()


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


def rpm():
    m = re.search(r"\((?:ENGINE_RPM|Engine RPM)\) = (\S+) rpm", cmd("LIST INPUTS", 1))
    if not m:
        sys.exit("no RPM input in LIST INPUTS")
    return float("nan") if m.group(1) == "ERROR" else float(m.group(1))


def watch(seconds, t0=None):
    t0 = t0 or time.time(); got = []
    while time.time() - t0 < seconds:
        v = rpm(); got.append((time.time() - t0, v))
    return got


def cal(sparks):
    cmd("CONFIG")
    r = cmd(f"SET {R} CAL COIL {sparks}")
    if "calibration set" not in r:
        sys.exit(r)
    cmd("RUN"); g(f"P {sparks / 2}")


before, unsaved = config()
if unsaved:
    sys.exit("the board has unsaved changes")
try:
    g("X"); cmd("CONFIG")
    r = cmd(f"SET {R} CAL COIL 4")
    check("doesn't apply" in r, "CAL COIL is refused on another sensor")
    cmd(f"SET {R} SENSOR COIL_RPM")
    for bad in ("0", "17", "4x", "4 2000", "4 2000 900 800", "4 99 100 8000"):
        check("ERROR" in cmd(f"SET {R} CAL COIL {bad}"), f"CAL COIL {bad} is refused")
    for n in (1, 2, 3, 4, 5, 6, 8, 12):
        cal(n); bad = []
        for v in (300, 700, 3000, 7000):
            ring = int(min(2500, 0.25 * 120e6 / n / v))   # a quarter of the gap, 2.5 ms at most
            for us in (0, ring):
                g(f"G {us}"); g(f"E {v} 0 4 0"); time.sleep(max(0.25, 390 / v))
                x = [rpm() for _ in range(3)]
                if not all(abs(y - v) <= v * 0.002 + 0.1 for y in x):
                    bad.append(f"{v} rpm, ringing {us} us: {x}")
        check(not bad, f"{n} sparks: 300 to 7000 rpm, clean and ringing " + "; ".join(bad))
    for n in (4, 1, 3):
        cal(n); g("G 2500"); g(f"E 700 60 {n} 20"); time.sleep(1)
        v = [x for _, x in watch(2)]
        check(st.pstdev(v) < 3 and abs(st.mean(v) - 697) < 6, f"{n} cylinders, rough idle, ringing: mean {st.mean(v):.1f}, sd {st.pstdev(v):.2f}")
        g("X"); time.sleep(2.3)
        check(rpm() == 0, "0 within 2.3 s of the last spark")
        got = watch(1.2, g(f"E 200 0 {n} 0"))
        first = next(((t, v) for t, v in got if v > 0), (9, 0))
        check(first[0] < 0.25 + 120 / 200 / n and all(v < 210 for _, v in got),
              f"cranking at 200, ringing: first reading {first[1]:.0f} after {first[0]:.2f} s, highest {max(v for _, v in got):.0f}")
    cal(4); g("G 800"); g("E 700 0 4 0"); time.sleep(1)
    got = watch(1.2, g("R 6000 400"))
    near = next((t for t, v in got if abs(v - 6000) < 270), 9)
    check(near < 0.8 and all(v < 6060 for _, v in got), f"revs 700 to 6000 in 400 ms, ringing: there after {near:.2f} s")
finally:
    for c in ("G 0", "P 18", "X"):
        g(c)
    cmd("CONFIG"); s.write(b"SYSTEM REBOOT\r\n"); time.sleep(1)
    s.close()
    for _ in range(100):
        time.sleep(0.3)
        try:
            s = serial.Serial(port, 115200, timeout=0.05); time.sleep(3); break
        except OSError:
            pass
    check(config()[0] == before, "after a reboot the config is as it was")
print("FAILED" if fails else "PASSED")
sys.exit(bool(fails))
