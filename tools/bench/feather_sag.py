#!/usr/bin/env python3
"""#813 bench: lower a logging Feather STM32F405's supply slowly and watch it
reset and come back. Runs on the Pi, with a Python that has pyserial.

    python3 feather_sag.py ramp  [--low 2.0] [--rate 0.15]      down and back up, V/s
    python3 feather_sag.py dips  [--from 4.0] [--to 2.4] [--step 0.1] [--hold 1.5]
    python3 feather_sag.py hover --at V [--width 0.15] [--seconds 25]
    options: --out FILE (every sample, CSV)

Wiring: Korad KD3005P + to the Feather's USB pin (5 V, never 3V3), - to GND, and
NO USB cable in the Feather. Feather 3V3 to A0 (pin 14) of a Teensy 4.1 running
preOBD, through 10k; grounds joined. A CSV-on-SD output saved and a card in: the
console isn't reachable, so the card has the other half of the answer (one new
log a restart, rows going on to the end).

Set the Korad's panel to 0 V before connecting it: it powers up with its output on.
Never sets more than 5 V; ends at 5 V, 0.3 A, with the Feather running. Sends the
Teensy only SYSTEM DIAG PINS.
"""
import argparse, glob, random, re, time
import serial

p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
p.add_argument("mode", choices=["ramp", "dips", "hover"])
p.add_argument("--low", type=float, default=2.0)
p.add_argument("--rate", type=float, default=0.15)
p.add_argument("--from", dest="top", type=float, default=4.0)
p.add_argument("--to", type=float, default=2.4)
p.add_argument("--step", type=float, default=0.1)
p.add_argument("--hold", type=float, default=1.5)
p.add_argument("--at", type=float)
p.add_argument("--width", type=float, default=0.15)
p.add_argument("--seconds", type=float, default=25)
p.add_argument("--out", default="/tmp/feather_sag.csv")
a = p.parse_args()

korad = serial.Serial(glob.glob("/dev/serial/by-id/usb-Nuvoton*")[0], 9600, timeout=0.3)
teensy = serial.Serial(glob.glob("/dev/serial/by-id/usb-Teensyduino*")[0], 115200, timeout=0.02)
teensy.write(b"\n"); time.sleep(0.4)
out = open(a.out, "w")
out.write("t,vset,vout,amps,rail\n")
t0 = time.time()
vset = 5.0


def put(v):
    global vset
    vset = max(0.0, min(5.0, v))
    korad.write(f"VSET1:{vset:.2f}".encode()); time.sleep(0.05)


def ask(c):
    korad.reset_input_buffer(); korad.write(c.encode())
    try:
        return float(korad.read(5))
    except ValueError:
        return float("nan")


def sample():
    """(t, Korad volts, amps, Feather 3.3 V rail); about 70 ms."""
    v, i = ask("VOUT1?"), ask("IOUT1?")
    teensy.reset_input_buffer(); teensy.write(b"SYSTEM DIAG PINS JSON\r\n")
    o, end = b"", time.time() + 1
    while time.time() < end and b"preOBD>" not in o:
        o += teensy.read(4096)
    m = re.search(rb'"label":"A0".*?"voltage":([\d.]+)', o)
    r = float(m.group(1)) if m else float("nan")
    s = (time.time() - t0, v, i, r)
    out.write(f"{s[0]:.2f},{vset:.2f},{v:.2f},{i:.3f},{r:.3f}\n")
    return s


def watch(seconds):
    end, got = time.time() + seconds, []
    while time.time() < end:
        got.append(sample())
    return got


def ramp(to):
    got, start, t = [], vset, time.time()
    way = 1 if to > start else -1
    while vset != to:
        v = start + way * a.rate * (time.time() - t)
        put(to if (v - to) * way >= 0 else round(v, 2))
        got.append(sample())
    return got


def describe(got):
    """The voltages at which the current changes level: stops, starts, boots."""
    last = None
    for t, v, i, r in got:
        level = "off" if i < 0.015 else "reset" if i < 0.045 else "running" if i < 0.072 else "starting"
        if level != last:
            print(f"  {t:6.2f} s  Korad {v:.2f} V  rail {r:.2f} V  {i*1000:3.0f} mA  {level}")
        last = level


try:
    idle = watch(1)
    if not all(s[3] > 3.2 and s[2] > 0.04 for s in idle[-3:]):
        raise SystemExit(f"the Feather isn't running at 5 V: {idle[-1]}")
    if a.mode == "ramp":
        got = ramp(a.low) + watch(1) + ramp(5.0) + watch(6)
        describe(got)
    elif a.mode == "dips":
        v = a.top
        while v >= a.to - 0.001:
            put(v); low = watch(a.hold)
            put(5.0); back = watch(6)
            settled = [s for s in low if s[0] > low[0][0] + 0.4]
            boot = sum(1 for s in back if s[2] > 0.072)
            print(f"dip to {v:.2f} V: rail {min(s[3] for s in settled):.2f} V, "
                  f"{min(s[2] for s in settled)*1000:.0f}-{max(s[2] for s in settled)*1000:.0f} mA; back at 5 V: "
                  f"{'restarted' if boot > 10 else 'no restart'}, ends {back[-1][2]*1000:.0f} mA", flush=True)
            v -= a.step
    else:
        end, got = time.time() + a.seconds, []
        while time.time() < end:
            put(round(a.at + random.uniform(-a.width, a.width), 2))
            got.append(sample())
        put(5.0)
        describe(got + watch(6))
finally:
    put(5.0)
    out.close()
