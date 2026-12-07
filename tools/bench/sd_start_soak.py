#!/usr/bin/env python3
"""Count SD log write failures across reboots, card left in (#692).

    python3 tools/bench/sd_start_soak.py /dev/cu.usbmodemXXXX [cycles] [seconds]

Each cycle: CONFIG, SYSTEM REBOOT, wait for the port, RUN, log for `seconds`
(default 30), then SYSTEM SD. Prints one line per cycle (file, rows, errors,
any [SD] ERROR lines) and a total. Needs a saved config with a CSV-on-SD
output and inputs routed to it; never sends SAVE or changes settings.
Run it on two builds from the same card state to compare failure rates.
"""
import sys, time
import serial

port = sys.argv[1] if len(sys.argv) > 1 else sys.exit(__doc__)
cycles = int(sys.argv[2]) if len(sys.argv) > 2 else 10
secs = float(sys.argv[3]) if len(sys.argv) > 3 else 30.0

def open_port(timeout=30.0):
    t = time.time()
    while time.time() - t < timeout:
        try:
            s = serial.Serial(port, 115200, timeout=0.1)
            time.sleep(0.3)
            s.reset_input_buffer()
            return s
        except (serial.SerialException, OSError):
            time.sleep(0.5)
    sys.exit(f"port {port} did not come back")

def talk(s, cmd, wait):
    s.write((cmd + "\r\n").encode())
    t, out = time.time(), b""
    while time.time() - t < wait:
        out += s.read(8192)
    return out.decode(errors="replace").splitlines()

failed = 0
for c in range(1, cycles + 1):
    s = open_port()
    talk(s, "CONFIG", 1.0)
    try:
        s.write(b"SYSTEM REBOOT\r\n")
        time.sleep(0.5)
        s.close()
    except (serial.SerialException, OSError):
        pass
    time.sleep(4.0)
    s = open_port()
    time.sleep(3.0)
    lines = talk(s, "RUN", secs)
    sd = [l for l in talk(s, "SYSTEM SD", 1.5) if l.startswith("SD:")]
    errs = [l.strip() for l in lines if "[ERROR][SD]" in l]   # TRACE lines from an instrumented build too
    status = sd[0] if sd else "SD: (no reply)"
    if not status.startswith("SD: logging") and not errs:
        # Nothing was logged, so this cycle says nothing about failures
        sys.exit(f"cycle {c}: not logging ({status}); is the card mounted? stopping")
    bad = bool(errs) or " 0 errors" not in status
    failed += bad
    print(f"cycle {c:2d} {'FAIL' if bad else 'ok  '}  {status}", flush=True)
    for e in errs:
        print(f"           {e}", flush=True)
    s.close()
print(f"TOTAL: {failed}/{cycles} cycles with an SD write failure", flush=True)
