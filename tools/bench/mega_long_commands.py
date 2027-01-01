#!/usr/bin/env python3
"""#834 bench: the Mega reads a command's every word (CLI_MAX_ARGS).

    python3 tools/bench/mega_long_commands.py MEGA_PORT

The commands of 10 words and more, on a Mega 2560 running preOBD with nothing on
its pins: CAL RPM and CAL SPEED with the multiplier, and RULE ADDs whose last
words used to be dropped, the severity without an error. Expects a board with no
inputs or rules, builds them in RAM and never SAVEs; opening the port resets the
Mega. Standard library only (the Pi has no pyserial). About 20 s.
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


def read(seconds):
    out, end = b"", time.time() + seconds
    while time.time() < end:
        if select.select([fd], [], [], 0.05)[0]:
            out += os.read(fd, 4096)
    return out.decode(errors="replace")


def cmd(c, wait=0.8):
    read(0.05); os.write(fd, (c + "\r\n").encode())
    return read(wait).split("\n", 1)[-1].replace("\r", "").replace("preOBD> ", "").strip()


def check(c, reply, want):
    global fails
    ok = re.search(want, reply) is not None
    fails += not ok
    print(f"{'ok   ' if ok else 'FAIL '} {len(c.split())} words: {c}\n        {reply}".replace("\n", "\n        "), flush=True)


def rule(c, want):
    r = cmd(c)
    rows = [l for l in cmd("RULE LIST").splitlines() if re.match(r"\s*#?\d+\b", l)]
    check(c, r + "\n" + "\n".join(rows), want)
    for l in rows:
        cmd("RULE DEL " + re.search(r"\d+", l).group(), 0.4)


read(6)
cmd("CONFIG", 0.5)
for c in ("SET 3 ENGINE_RPM W_PHASE_RPM", "SET A0 COOLANT_TEMP VDO_120C_TABLE"):
    r = cmd(c)
    if "configured as" not in r:
        sys.exit(f"{c}: {r}")
for l in re.findall(r"(?m)^\s*#?(\d+)\b", cmd("RULE LIST")):
    cmd("RULE DEL " + l, 0.4)      # an alarm an application brings with it
c = "SET 3 CAL RPM 14 2.5 1.02 2000 100 10000"; check(c, cmd(c), r"Mult: 1\.02")
cmd("CLEAR 3"); cmd("SET 3 VEHICLE_SPEED HALL_SPEED")
c = "SET 3 CAL SPEED 100 2008 3.73 1.05 2000 300"; check(c, cmd(c), r"Mult\w*: 1\.05")
rule("RULE ADD A0 ABOVE 110 HYST 5 DEBOUNCE 200 NONE", r"--")
rule("RULE ADD A0 ABOVE 110 HYST 5 DEBOUNCE 200 INFO", r"INFO")
rule("RULE ADD A0 OUTSIDE 50 110 HYST 5 DEBOUNCE 200 WARN 60 100 ALARM", r"(?s)60.*100")
print("FAILED" if fails else "PASSED", fails)
sys.exit(bool(fails))
