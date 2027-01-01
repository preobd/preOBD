#!/usr/bin/env python3
"""#822 bench: print the firmware's replies about its ECU broadcast formats, word for word.

    python3 tools/bench/gauge_formats_contract.py <preOBD port> > capture.txt

For client fixtures: every refusal, OUTPUT <id>'s detail and BUS CAN JSON for
MEGASQUIRT, MAXXECU and AEMNET on CAN3 (nothing need be wired there). Standard library
only, about 40 s. Never SAVEs: it ends with SYSTEM REBOOT, which reloads the
saved settings, and checks OUTPUT LIST and BUS CAN JSON's settings came back.
"""
import json, os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ecu_broadcast_bench import Port

if len(sys.argv) != 2:
    sys.exit(__doc__)
dev = Port(sys.argv[1])


def run(cmd, show=True, wait=2):
    r = dev.ask(cmd, wait, b"preOBD> ")
    if show:
        print(f">>> {cmd}\n{r}", flush=True)
    return r


def settings():
    r = run("BUS CAN JSON", False)
    d = json.loads(r[r.find("{"):r.rfind("}") + 1])
    r = run("OUTPUT LIST JSON", False)
    outs = json.loads(r[r.find("["):r.rfind("]") + 1])
    return ([(b["mode"], b["baudrate"]) for b in d["buses"]], d["input"]["bus"],
            [{k: v for k, v in o.items() if k != "running"} for o in outs])


for _ in range(5):
    if "CONFIG MODE" in run("CONFIG", False).upper():
        break
before = settings()
run("BUS CAN JSON")
run("OUTPUT ADD")
run("OUTPUT ADD FOO CAN3")
run("BUS CAN CAN1 ENABLE")
run("BUS CAN CAN1 INPUT ENABLE")
run("BUS CAN CAN3 ENABLE")
for f in ("MEGASQUIRT", "MAXXECU", "AEMNET"):
    print(f"##### {f}")
    run("BUS CAN CAN3 BAUDRATE 1000000")
    run(f"OUTPUT ADD {f} USB")
    run(f"OUTPUT ADD {f} CAN1")
    run(f"OUTPUT ADD {f} CAN3")
    run("BUS CAN CAN3 BAUDRATE 500000")
    r = run(f"OUTPUT ADD {f} CAN3")
    oid = r.split("Output ")[1].split()[0]
    run(f"OUTPUT ADD {f} CAN3")
    run("BUS CAN CAN3 BAUDRATE 1000000")
    run(f"OUTPUT {oid}")
    run("OUTPUT LIST JSON")
    run("BUS CAN JSON")
    run(f"OUTPUT DEL {oid}")
dev.write(b"SYSTEM REBOOT\r\n")
del dev
time.sleep(5)
ok = None
for _ in range(20):                                  # the port goes away, then a booting board drops lines
    time.sleep(1.5)
    try:
        dev = Port(sys.argv[1])
        ok = settings() == before
        break
    except (OSError, ValueError):
        dev = None
print("##### settings back after the reboot:", {True: "yes", False: "NO", None: "no answer"}[ok])
sys.exit(0 if ok else 1)
