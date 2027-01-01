#!/usr/bin/env python3
"""#829 bench: pulse RPM on a Mega 2560, with no wiring.

    python3 tools/bench/mega_rpm.py MEGA_PORT

Needs a throwaway build: `git apply tools/bench/mega_rpm_pulses.patch`, build
mega2560 without BUZZER_PIN in wiring.ini, flash it, then `git apply -R`. The
patch makes Timer3 drive pin 3 itself; the pin's interrupt sees an output's edges
too. Pulses and reading share one crystal, so this checks the arithmetic, not the
clock or a real alternator's signal. Checks W_PHASE_RPM on its default calibration
(12 poles, 3:1), with a custom one and back, and COIL_RPM. Nothing may be wired to
pin 3, and the board must have no input on it. Standard library only (the Pi has
no pyserial). Never SAVEs; opening the port resets the Mega. Under a minute.
"""
import os, re, select, sys, termios, time, tty

if len(sys.argv) != 2:
    sys.exit(__doc__)
fd = os.open(sys.argv[1], os.O_RDWR | os.O_NOCTTY)
tty.setraw(fd)
a = termios.tcgetattr(fd)
a[4] = a[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, a)
fails = 0


def read(seconds, stop=None):
    out, end = b"", time.time() + seconds
    while time.time() < end:
        if select.select([fd], [], [], 0.05)[0]:
            out += os.read(fd, 4096)
        if stop and re.search(stop, out):
            break
    return out.decode(errors="replace")


def cmd(c, wait=1.0, stop=None):
    read(0.05); os.write(fd, (c + "\r\n").encode())
    return read(wait, stop)


def rpm():
    t = cmd("LIST INPUTS", 2, rb"\((?:ENGINE_RPM|Engine RPM)\) = \S+[ \r\n]")
    m = re.search(r"\((?:ENGINE_RPM|Engine RPM)\) = (\S+)", t)
    if not m:
        sys.exit("no RPM input in LIST INPUTS:\n" + t)
    return float("nan") if m.group(1) == "ERROR" else float(m.group(1))


def check(name, pulses_per_turn, speeds):
    """Set each speed, and compare with the RPM of the pulses really sent."""
    global fails
    for want in speeds:
        n = round(60e6 / (want * pulses_per_turn)) - 1
        real = 60e6 / ((n + 1) * pulses_per_turn)
        cmd(f"BP {n}", 0.2); time.sleep(1.5)
        got = [rpm() for _ in range(3)]
        ok = all(abs(v - real) <= real * 0.01 for v in got)
        fails += not ok
        print(f"{'ok   ' if ok else 'FAIL '} {name}: {real:.0f} rpm reads {got}", flush=True)


def setup(*cmds):
    cmd("CONFIG", 0.4)
    for c in cmds:
        r = cmd(c, 0.6)
        if "ERROR" in r or "Unknown" in r:
            sys.exit(f"{c}: {r}")
    cmd("RUN", 0.6)


boot = read(6)
print(next((l for l in cmd("VERSION").splitlines() if "preOBD" in l), boot[-200:]))
try:
    setup("SET 3 ENGINE_RPM W_PHASE_RPM")
    check("W_PHASE_RPM default", 18, (650, 3000, 6000))
    cmd("BP 0", 0.2); time.sleep(3)
    v = rpm(); fails += v != 0
    print(f"{'ok   ' if v == 0 else 'FAIL '} pulses stopped: reads {v}")
    setup("SET 3 CAL RPM 14 2.5 2000 100 10000")
    check("W_PHASE_RPM custom 14 poles 2.5:1", 17.5, (3000,))
    setup("CLEAR 3 CALIBRATION")
    check("W_PHASE_RPM back on the default", 18, (3000,))
    setup("CLEAR 3", "SET 3 ENGINE_RPM COIL_RPM")
    check("COIL_RPM default", 2, (650, 3000, 6000))
finally:
    cmd("BP 0", 0.2)
print("FAILED" if fails else "PASSED", fails)
sys.exit(bool(fails))
