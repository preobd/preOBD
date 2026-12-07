#!/usr/bin/env python3
"""User-button bench on an ESP32-S3-DevKitC-1 (button from USER_BUTTON_PIN to GND).

    python3 tools/bench/esp32_button.py /dev/cu.usbserial-XXXX [SECONDS]

Holds the console open (opening it resets the board; esp32_serial.py) and,
for SECONDS (default 150), polls ALARM STATUS every 2 s and prints, with
the time since start:
  - each change in the buzzer / acknowledged lines (short press = ack)
  - "Display toggled ON/OFF" (long press, >= 2 s)
  - a reboot, and whether the boot came up in CONFIG (button held at boot)

Needs a Rule that alarms (the bench's #0 on A1 alarms once WARMUP ends).
Person at the bench, once the buzzer line says sounding:
  1. short press        2. long press (hold 3 s)
  3. hold the button, tap the board's RST, keep holding 3 s, release
Read-only: sends nothing but ALARM STATUS.
"""
import re, sys, time
import serial

if len(sys.argv) < 2:
    sys.exit(__doc__)
budget = float(sys.argv[2]) if len(sys.argv) > 2 else 150
s = serial.Serial()
s.port, s.baudrate, s.timeout = sys.argv[1], 115200, 0.05
s.dtr = s.rts = False
s.open()
t0 = time.time()
CSV = re.compile(r"^[A-Za-z][A-Za-z0-9_]*,[-0-9.naNA]+,[^,]*$")
WATCH = re.compile(r"Display toggled|ENTERED CONFIG|Starting in|CONFIG mode|Button|rst:0x|Last reset|button", re.I)
state, buf, last_poll = {}, b"", 0.0


def say(text):
    print(f"{time.time() - t0:6.1f}s  {text}", flush=True)


while time.time() - t0 < budget:
    buf += s.read(8192)
    *lines, buf = buf.split(b"\n")
    for raw in lines:
        l = raw.decode(errors="replace").strip()
        if not l or CSV.match(l):
            continue
        m = re.match(r"(Buzzer|Acknowledged|System severity):\s*(.+)", l)
        if m:
            if state.get(m.group(1)) != m.group(2):
                state[m.group(1)] = m.group(2)
                say(f"{m.group(1)}: {m.group(2)}")
        elif WATCH.search(l):
            say(l)
    if time.time() - last_poll > 2:
        s.write(b"ALARM STATUS\r\n")
        last_poll = time.time()
say("done")
