#!/usr/bin/env python3
"""Capture verbatim SCAN PIDS replies (#511) as test fixtures.

    python3 scan_pids_capture.py TEENSY_PORT MEGA_PORT OUT.json

Run it where both boards are plugged in (the bench Pi, `ssh preobd-dev`, with
PlatformIO's python for pyserial). The Mega runs tools/bench/obd_ecu_sim on the
Teensy's CAN input bus. Opening the Mega's port resets it, so the sim starts
with its defaults: one ECU on 0x7E8, no NRC, not silent.

Cases: one ECU, two ECUs ('e'), the second ECU's block 0x20 refused with an NRC
('n'), silent ('s'), and the refusals (RUN, bad arguments). Each reply is
stored raw, command echo and prompt stripped, in OUT.json.

Never sends SAVE. Takes `SYSTEM DUMP JSON` first (stored under "_snapshot") and
leaves the Teensy in RUN. Needs CAN input ENABLE on the sim's bus.
"""
import json, re, sys, time
import serial

if len(sys.argv) != 4:
    sys.exit(__doc__)
tport, mport, out_path = sys.argv[1:]

csv = re.compile(r"^[A-Za-z][A-Za-z0-9_]*,[-0-9.naNA]+,[^,]*$")
t = serial.Serial(tport, 115200, timeout=0.1)
m = serial.Serial(mport, 115200, timeout=0.1)


def drain(s, secs):
    end, buf = time.time() + secs, b""
    while time.time() < end:
        buf += s.read(8192)
    return buf.decode(errors="replace")


def send(cmd, wait=1.2):
    """One Teensy command; the reply without echo, prompt and CSV lines."""
    t.reset_input_buffer()
    t.write((cmd + "\r\n").encode())
    raw = drain(t, wait)
    lines = raw.replace("\r", "").split("\n")
    if lines and lines[0].strip() == cmd:
        lines = lines[1:]
    lines = [l for l in lines if not csv.match(l.strip())]
    text = "\n".join(lines)
    text = re.sub(r"\s*preOBD> ?[A-Za-z0-9_]*,?[^\n]*$", "", text)  # trailing prompt (+ CSV tail)
    return text.rstrip("\n") + ("\n" if text.rstrip("\n") != text.strip("\n").rstrip() else "")


def knob(ch):
    m.write((ch + "\n").encode())
    return drain(m, 0.5).strip()


out = {}
print("Mega boot...", flush=True)
drain(m, 6)
out["_sim_boot_settings"] = knob("r")
if "ERR unknown" in out["_sim_boot_settings"]:
    sys.exit("The Mega is not running obd_ecu_sim: " + out["_sim_boot_settings"])

print("snapshot", flush=True)
out["_snapshot"] = send("SYSTEM DUMP JSON", 4)
out["_bus_can"] = send("BUS CAN", 1.5)
if not re.search(r"CAN\d: NORMAL.*CAN input", out["_bus_can"]):
    sys.exit("CAN input is not on a running bus; fix the Teensy first:\n" + out["_bus_can"])


def case(name, setup=()):
    for k in setup:
        out[f"{name}.knob.{k}"] = knob(k)
    out[f"{name}.statusBefore"] = send("SCAN STATUS JSON")
    out[f"{name}.pidsJson"] = send("SCAN PIDS JSON", 0.4)
    out[f"{name}.statusDuring"] = send("SCAN STATUS JSON", 0.3)
    time.sleep(2)
    out[f"{name}.statusAfter"] = send("SCAN STATUS JSON")
    out[f"{name}.supported"] = send("SCAN SUPPORTED JSON")
    out[f"{name}.results"] = send("SCAN RESULTS JSON")


try:
    out["config"] = send("CONFIG", 2)
    case("oneEcu")
    out["loud"] = send("SCAN PIDS", 3)
    case("twoEcus", ["e"])
    case("nrc", ["n"])
    out["_unknown"] = knob("n")           # NRC back off
    knob("e")                             # second ECU back off
    case("silent", ["s"])
    knob("s")                             # sim answers again
    out["cancel"] = send("SCAN CANCEL")
    out["statusAfterCancel"] = send("SCAN STATUS JSON")
    out["usage"] = send("SCAN PIDS x y")
    out["badArg"] = send("SCAN PIDS BOGUS")
    out["supportedBadArg"] = send("SCAN SUPPORTED")
    out["run"] = send("RUN", 2)
    out["runRefused"] = send("SCAN PIDS JSON")
    out["runStatus"] = send("SCAN STATUS JSON")
    out["runSupported"] = send("SCAN SUPPORTED JSON")
finally:
    if "run" not in out:
        send("RUN", 2)
    json.dump(out, open(out_path, "w"), indent=1)
    print("wrote", out_path)
