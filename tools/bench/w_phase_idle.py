#!/usr/bin/env python3
"""#733 bench: how steady and how quick the W-phase RPM reading is.

    python3 tools/bench/w_phase_idle.py GENERATOR_PORT BOARD_PORT

A Teensy 4.0 running tools/bench/rpm_pulse_gen makes an engine's pulses on pin 20
(3.3 V); wire it to the board's RPM pin and join the grounds. The board needs one
W_PHASE_RPM input with the default calibration (12 poles, 3:1). Run it on the
firmware before and after a change: it prints figures, and only the steady speeds,
the first reading and the stop have a pass or fail. About a minute. Only reads the
board (LIST INPUTS): never SAVEs.
"""
import re, statistics as st, sys, time
import serial

if len(sys.argv) != 3:
    sys.exit(__doc__)
gen = serial.Serial(sys.argv[1], 115200, timeout=0.5)
dut = serial.Serial(sys.argv[2], 115200, timeout=0.02)
time.sleep(0.3)
fails = 0


def g(cmd):
    gen.reset_input_buffer(); gen.write((cmd + "\n").encode())
    r = gen.readline().decode().strip()
    if r != "OK":
        sys.exit(f"generator: {cmd!r} -> {r!r}")
    return time.time()


def rpm():
    dut.reset_input_buffer(); dut.write(b"LIST INPUTS\r\n")
    o, end = b"", time.time() + 1
    while time.time() < end:
        o += dut.read(4096)
        m = re.search(rb"\(ENGINE_RPM\) = (\S+) rpm|\(Engine RPM\) = (\S+) rpm", o)
        if m:
            v = (m.group(1) or m.group(2)).decode()
            time.sleep(0.02)
            return float("nan") if v == "ERROR" else float(v)
    sys.exit("no RPM input in LIST INPUTS")


def watch(seconds, t0=None):
    t0 = t0 or time.time(); got = []
    while time.time() - t0 < seconds:
        v = rpm(); got.append((time.time() - t0, v))
    return got


def check(ok, text):
    global fails
    fails += not ok
    print(("ok    " if ok else "FAIL  ") + text, flush=True)


try:
    for s in (650, 3000, 6000):
        g(f"E {s} 0 4 0"); time.sleep(2)
        v = [x for _, x in watch(1.5)]
        check(all(abs(x - s) <= s * 0.001 + 0.05 for x in v), f"steady {s}: {min(v):.2f} to {max(v):.2f}")
    for name, a, p in (("650, even cylinders", "650 60 4 0", 18), ("650, rough", "650 120 4 30", 18),
                       ("700, warm", "700 40 4 15", 18), ("650, 1 cylinder", "650 60 1 0", 18),
                       ("650, 6 cylinders", "650 120 6 20", 18), ("650 rough, real ratio 2.8", "650 120 4 30", 16.8)):
        g(f"P {p}"); g(f"E {a}"); time.sleep(2)
        v = [x for _, x in watch(4)]
        print(f"      idle {name}: mean {st.mean(v):.1f}, sd {st.pstdev(v):.2f}, {min(v):.0f} to {max(v):.0f}, "
              f"{len(v)} reads", flush=True)
    g("P 18")
    for a, b, ms in ((700, 2500, 400), (2500, 700, 1000)):
        g(f"E {a} 0 4 0"); time.sleep(2)
        got = watch(2.5, g(f"R {b} {ms}"))
        err = [abs(v - (a + (b - a) * min(1, t * 1000 / ms))) for t, v in got if t < 1.5]
        near = next((t for t, v in got if abs(v - b) < abs(b - a) * 0.05), None)
        print(f"      revs {a} to {b} in {ms} ms: mean error {st.mean(err):.0f} rpm, within 5% after {near:.2f} s", flush=True)
    g("E 650 60 4 15"); time.sleep(1.5)
    got = watch(3, g("X"))
    print("      signal cut at 650: " + " ".join(f"{t:.1f}s:{v:.0f}" for t, v in got[::max(1, len(got) // 12)]))
    check(got[-1][1] == 0 and any(v == 0 for t, v in got if t < 2.3), "0 within 2.3 s of the cut")
    got = watch(1, g("E 200 60 4 0"))
    first = next((t for t, v in got if v > 0), 9)
    check(first < 0.25, f"cranking at 200: first reading after {first:.2f} s, {next((v for _, v in got if v > 0), 0):.0f} rpm")
    g("E 650 0 4 0"); time.sleep(1.5)
    got = watch(3.5, g("R 0 500"))
    print("      coasting to a stop in 0.5 s: " + " ".join(f"{t:.1f}s:{v:.0f}" for t, v in got[::max(1, len(got) // 14)]))
    check(got[-1][1] == 0, "ends at 0")
finally:
    g("P 18"); g("X")
print("FAILED" if fails else "PASSED")
sys.exit(bool(fails))
