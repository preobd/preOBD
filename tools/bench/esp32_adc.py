#!/usr/bin/env python3
"""ESP32-S3 analog accuracy against a multimeter (#721 item 1).

    python3 tools/bench/esp32_adc.py PORT GPIO METER_VOLTS [LOGFILE]

Wiring: a pot across 3.3 V and GND, its wiper on GPIO and on the meter. Leave
the pot still while this runs (about 15 s). It adds a test input on GPIO in
RAM only, reads the raw count through SYSTEM DIAG INPUTS VERBOSE, and prints
the median, the spread, and the error of the firmware's conversion
(raw / 4095 * 3.3 V) against the meter. Never SAVEs, so the saved config is
untouched; it leaves the board in CONFIG mode (buzzer quiet) with the test
input until the next reset. LOGFILE gets one CSV line per point:
meter,raw,min,max,firmware volts.
"""
import re, statistics, sys, time
import serial

if len(sys.argv) < 4:
    sys.exit(__doc__)
port, gpio, meter = sys.argv[1], int(sys.argv[2]), float(sys.argv[3])
SAMPLES = 15

s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 0.05
s.dtr = s.rts = False
s.open()


def reset():
    s.rts = True
    time.sleep(0.1)
    s.rts = False


def until(text, budget):
    end, out = time.time() + budget, ""
    while time.time() < end:
        out += s.read(4096).decode(errors="replace")
        if text in out:
            return out
    sys.exit(f"timed out waiting for {text!r}; got:\n{out[-600:]}")


def cmd(line, expect, budget=4):
    s.write((line + "\r\n").encode())
    return until(expect, budget)


reset()
until("Watchdog 2000 ms (RUN)", 15)
cmd("CONFIG", "ENTERED CONFIG MODE")
cmd(f"SET {gpio} FUEL_PRESSURE VDO_5BAR", "SAVE to persist")
time.sleep(0.5)
s.reset_input_buffer()
raws = []
for _ in range(SAMPLES):
    s.write(b"SYSTEM DIAG INPUTS VERBOSE\r\n")
    time.sleep(0.4)
    text = s.read(s.in_waiting).decode(errors="replace")
    m = re.search(r"FPR\s+pin.*?raw\s+(\d+) / (\d+)", text, re.S)
    if m:
        raws.append(int(m[1]))
        full = int(m[2])
if len(raws) < SAMPLES * 0.8:
    sys.exit(f"only {len(raws)} of {SAMPLES} readings; last reply:\n{text}")
raw = statistics.median(raws)
volts = raw / full * 3.3
print(f"meter {meter:.3f} V  raw {raw:.0f} (min {min(raws)}, max {max(raws)}, n={len(raws)})"
      f"  firmware {volts:.3f} V  error {(volts - meter) * 1000:+.0f} mV"
      + (f" ({(volts / meter - 1) * 100:+.1f}%)" if meter > 0.05 else ""))
if len(sys.argv) > 4:
    with open(sys.argv[4], "a") as f:
        f.write(f"{meter},{raw:.0f},{min(raws)},{max(raws)},{volts:.4f}\n")
