#!/usr/bin/env python3
"""preOBD console over an ESP32-S3-DevKitC-1's UART port (CP2102N), without
resetting the board by accident.

    python3 tools/bench/esp32_serial.py PORT WAIT CMD [CMD ...]
    python3 tools/bench/esp32_serial.py PORT WAIT --reset [CMD ...]

The DevKitC wires the bridge's DTR/RTS to EN/IO0 (esptool's auto-reset), so a
plain pyserial open can pulse EN or hold the chip in reset. This opens the port
with both lines released, and only resets when asked:

  --reset   pulse EN (RTS) with IO0 high, then print the boot log for WAIT
            seconds before sending any commands (a hardware reset, not REBOOT)
  --csv     keep CSV lines (NAME,value,unit), dropped by default

Each command gets a fixed WAIT-second budget (RUN mode never goes quiet).
Never sends SAVE for you: snapshot SYSTEM DUMP JSON before a test that
changes the config, and restore it afterwards.
"""
import re, sys, time
import serial

args = sys.argv[1:]
keep_csv = "--csv" in args
reset = "--reset" in args
args = [a for a in args if a not in ("--csv", "--reset")]
if len(args) < 2 or (len(args) < 3 and not reset):
    sys.exit(__doc__)
port, wait, cmds = args[0], float(args[1]), args[2:]
csv = re.compile(r"^[A-Za-z][A-Za-z0-9_]*,[-0-9.naNA]+,[^,]*$")

s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 0.1
s.dtr = False   # IO0 high: never the ROM bootloader
s.rts = False   # EN released: no reset on open
s.open()


def drain(budget):
    t, out = time.time(), b""
    while time.time() - t < budget:
        out += s.read(8192)
    lines = out.decode(errors="replace").splitlines()
    if not keep_csv:
        lines = [l for l in lines if not csv.match(l.strip())]
    return "\n".join(lines)


if reset:
    s.rts = True    # EN low
    time.sleep(0.1)
    s.rts = False   # EN high: boots the app (IO0 still high)
    print(">>> [reset]\n" + drain(wait))
else:
    time.sleep(0.2)
    s.reset_input_buffer()

for c in cmds:
    s.write((c + "\r\n").encode())
    print(f">>> {c}\n" + drain(wait))
