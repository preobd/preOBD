#!/usr/bin/env python3
"""Capture the firmware replies the app's CAN buses screen depends on (app #115).

    python3 tools/bench/can_buses_contract.py /dev/cu.usbmodemXXXX > capture.txt

Expects the bench teensy40 layout: CAN input on CAN1, CAN2's pins held by
Serial1 (the nRF), CAN3 free and unwired, an OBD output (any id) on CAN1.
Runs every command a CAN-buses screen would send, and the refusals around them,
on CAN3 as the gauge bus. Prints each command with its full reply, verbatim, so
the replies can go into the app's fixtures word for word.

Never SAVEs. Ends with REBOOT, which reloads the saved config, then checks that
OUTPUT LIST and BUS CAN are as they were before the run.
"""
import re, sys, time
import serial

if len(sys.argv) != 2:
    sys.exit(__doc__)
PORT = sys.argv[1]
CSV = re.compile(r"^[A-Za-z][A-Za-z0-9_]*,[-0-9.naNA]+,[^,]*$")


def open_port():
    s = serial.Serial(PORT, 115200, timeout=0.1)
    time.sleep(0.3)
    s.reset_input_buffer()
    return s


def run(s, cmd, wait=1.2, show=True):
    s.write((cmd + "\r\n").encode())
    t, out = time.time(), b""
    while time.time() - t < wait:
        out += s.read(8192)
    lines = [l for l in out.decode(errors="replace").splitlines() if not CSV.match(l.strip())]
    text = "\n".join(lines)
    if show:
        print(f">>> {cmd}\n{text}\n")
    return text


def added_id(text):
    m = re.search(r"Output (\d+) added", text)
    return m.group(1) if m else None


s = open_port()
before = (run(s, "OUTPUT LIST", show=False), run(s, "BUS CAN", show=False))
obd = re.search(r"^(\d+): OBD on CAN1", before[0], re.M)
if not obd:
    sys.exit("No OBD output on CAN1: this script expects the bench layout in its docstring")
obd = obd.group(1)

print("##### reads (RUN)")
for c in ("BUS CAN JSON", "BUS CAN", "OUTPUT LIST JSON", f"OUTPUT {obd}"):
    run(s, c)

print("##### gauges on the car's bus, a bus whose pins are taken, a bus that is off")
run(s, "CONFIG", 2.0)
run(s, f"OUTPUT {obd} ENABLE")
run(s, "BUS CAN CAN2 ENABLE")
run(s, f"OUTPUT {obd} TRANSPORT CAN3")
run(s, f"OUTPUT {obd} ENABLE")

print("##### gauges on their own bus")
run(s, "BUS CAN CAN3 ENABLE")
run(s, f"OUTPUT {obd} ENABLE")
run(s, "BUS CAN JSON")
run(s, "OUTPUT LIST JSON")

print("##### what one job per bus refuses")
run(s, "BUS CAN CAN3 INPUT ENABLE")
run(s, f"OUTPUT {obd} TRANSPORT CAN1")
run(s, "BUS CAN CAN3 DISABLE")
run(s, "BUS CAN CAN3 LISTEN")

print("##### the car's computer: sends on its own (LISTEN), then back; poll rate")
run(s, "BUS CAN CAN1 LISTEN")
run(s, "BUS CAN JSON")
run(s, "BUS CAN CAN1 ENABLE")
run(s, "BUS CAN POLL 200")
run(s, "BUS CAN POLL 100")

print("##### changing what the gauges speak: OBD -> HALTECH -> PREOBD -> OBD")
run(s, f"OUTPUT DEL {obd}")
run(s, "OUTPUT ADD HALTECH CAN3")
run(s, "BUS CAN CAN3 BAUDRATE 1000000")
hal = added_id(run(s, "OUTPUT ADD HALTECH CAN3"))
run(s, "OUTPUT LIST JSON")
run(s, "BUS CAN JSON")
run(s, "BUS CAN CAN3 BAUDRATE 500000")
run(s, "OUTPUT ADD HALTECH CAN3")
if hal:
    run(s, f"OUTPUT {hal}")
    run(s, f"OUTPUT DEL {hal}")
pre = added_id(run(s, "OUTPUT ADD PREOBD CAN3"))
if pre:
    run(s, f"OUTPUT {pre}")
    run(s, f"OUTPUT DEL {pre}")
run(s, "BUS CAN CAN3 BAUDRATE 500000")
new = added_id(run(s, "OUTPUT ADD OBD CAN3"))
if new:
    run(s, f"OUTPUT {new}")
run(s, "OUTPUT ADD OBD CAN3")

print("##### moving the car to another bus (INPUT ENABLE on the new bus moves it)")
if new:
    run(s, f"OUTPUT {new} DISABLE")
run(s, "BUS CAN CAN3 INPUT ENABLE")
run(s, "BUS CAN JSON")
run(s, "BUS CAN CAN1 INPUT ENABLE")

print("##### the car job off")
run(s, "BUS CAN CAN1 INPUT DISABLE")
run(s, "BUS CAN JSON")

print("##### restore: REBOOT reloads the saved config (nothing was SAVEd)")
s.write(b"REBOOT\r\n")
try:
    s.close()
except (OSError, serial.SerialException):
    pass
time.sleep(8)
for _ in range(20):
    try:
        s = open_port()
        break
    except serial.SerialException:
        time.sleep(1)
time.sleep(3)
after = (run(s, "OUTPUT LIST", show=False), run(s, "BUS CAN", show=False))
strip = lambda t: [l for l in t.splitlines() if l.strip() and not l.startswith("preOBD>")]
ok = all(strip(a) == strip(b) for a, b in zip(before, after))
print("RESTORE:", "OK" if ok else "DIFFERS")
if not ok:
    print("before:\n" + before[0] + "\n" + before[1] + "\nafter:\n" + after[0] + "\n" + after[1])
sys.exit(0 if ok else 1)
