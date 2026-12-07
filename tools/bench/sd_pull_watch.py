#!/usr/bin/env python3
"""Watch SD logging while someone pulls the card (#331, #692).

    python3 tools/bench/sd_pull_watch.py /dev/cu.usbmodemXXXX [seconds]

Streams every [SD] log line and polls SYSTEM SD every 2 s, timestamped, for
`seconds` (default 90). Pass: the state goes logging -> removed, rows stop
growing, and the port never drops (a dropped port or a "Last reset" other
than the one before means the board reset). Ends with VERSION's reset line.
Each line carries the wall-clock time: ask for the pull at a stated time, then
compare the card's last row with the rows counted at that moment.
Read-only: never sends CONFIG, SAVE or anything that changes settings.
"""
import sys, time
import serial

port = sys.argv[1] if len(sys.argv) > 1 else sys.exit(__doc__)
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 90.0
t0 = time.time()

def stamp(line):
    # Wall clock too, so a pull timed by the person's own clock lines up
    wall = time.strftime("%H:%M:%S")
    print(f"{wall} {time.time() - t0:6.1f}s  {line}", flush=True)

s = serial.Serial(port, 115200, timeout=0.1)
buf, nextPoll = b"", 0.0
try:
    while time.time() - t0 < secs:
        if time.time() >= nextPoll:
            s.write(b"SYSTEM SD\r\n")
            nextPoll = time.time() + 2.0
        buf += s.read(4096)
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            line = line.decode(errors="replace").strip()
            if line.startswith("SD:") or "][SD]" in line or "reset" in line.lower():
                stamp(line)
    s.write(b"VERSION\r\n")
    time.sleep(1.0)
    for line in s.read(8192).decode(errors="replace").splitlines():
        if "Last reset" in line:
            stamp(line.strip())
except serial.SerialException as e:
    stamp(f"PORT DROPPED: {e}")
    sys.exit(1)
