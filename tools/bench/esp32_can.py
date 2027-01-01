#!/usr/bin/env python3
"""CAN (TWAI) on the ESP32-S3 against the Mega ECU sim (#721 item 4).

    on the Pi:   python3 esp32_can.py S3_PORT MEGA_PORT      (about 80 s)

Polls the sim (single and multi-frame PIDs, two ECUs), silences it, stops it
ACKing, goes listen-only, then swaps roles: the sim is the tester against
preOBD's OBD responder, with PREOBD frames on the same bus. Ends with the
resource figures of esp32_resources.py under that CAN load, a reboot, and a
check that the configuration dump is what it was at the start.

Wiring: a 3.3 V CAN transceiver, its RX output on GPIO21 and TX input on
GPIO20, on the bus with a Mega running obd_ecu_sim.
A0 must be free. Opens both ports (which resets
both boards): no ecu_sim_hold.py running. Everything is RAM only, never SAVEs.
"""
import json, re, sys, threading, time
import serial

if len(sys.argv) != 3:
    sys.exit(__doc__)
m = serial.Serial(sys.argv[2], 115200, timeout=0.05)
s = serial.Serial()
s.port, s.baudrate, s.timeout = sys.argv[1], 115200, 0.05
s.dtr = s.rts = False
s.open()
results = []


def read(p, quiet, limit):
    out, t0, last = b"", time.time(), time.time()
    while time.time() - t0 < limit and time.time() - last < quiet:
        d = p.read(8192)
        if d:
            out, last = out + d, time.time()
    return out.decode("utf-8", "replace")


def cmd(c, quiet=0.3, limit=8):
    s.reset_input_buffer()
    s.write((c + "\r\n").encode())
    return read(s, quiet, limit)


# The sim logs every multi-frame answer: drain it all the time, or replies lag
simlog = ""


def drain():
    global simlog
    while True:
        simlog += m.read(m.in_waiting or 1).decode("utf-8", "replace")


threading.Thread(target=drain, daemon=True).start()


def sim(c, wait=0.4, until=None):
    """Send `c`; what the sim printed within `wait`, or until `until` matches."""
    n, t0 = len(simlog), time.time()
    m.write((c + "\n").encode())
    while time.time() - t0 < wait and not (until and re.search(until, simlog[n:])):
        time.sleep(0.02)
    return simlog[n:]


def toggle(c, state):
    r = sim(c, 3, r"ecu=.*\n")
    if f"ecu={state}" not in r:
        sys.exit(f"the sim did not go {state}: {r}")


def wait_backoff(want, limit=8):
    t0 = time.time()
    while time.time() - t0 < limit:
        if poll()["poll"]["backoff"] == want:
            return True
        time.sleep(0.2)
    return False


def check(name, ok, detail=""):
    results.append(ok)
    print(("PASS " if ok else "FAIL ") + name, flush=True)
    if detail and not ok:
        print("     " + str(detail).strip().replace("\n", "\n     "), flush=True)


def js(c, quiet=0.3):
    t = cmd(c, quiet)
    i = min(x for x in (t.find("{"), t.find("[")) if x >= 0)
    return json.JSONDecoder().raw_decode(t[i:])[0]


def dump():
    d = js("SYSTEM DUMP JSON", 1.0)
    d.pop("timestamp", None)
    d["firmware"].pop("timestamp", None)     # seconds since boot
    return d


def boot():
    t = read(s, 3.0, 12)
    if "Initialization complete" not in t:
        sys.exit("the board did not boot:\n" + t[-600:])


def stats():
    """The sim's counters: requests, /s, answers, flow controls that never came."""
    r = sim("r", 3, r"req=.*late=\d+")
    g = re.findall(r"req=(\d+) \(([0-9.]+)/s\)  ans=(\d+).*?late=(\d+)", r)
    if not g:
        sys.exit("no stats from the sim: " + r)
    return int(g[-1][0]), float(g[-1][1]), int(g[-1][2]), int(g[-1][3])


def poll():
    return js("BUS CAN JSON")["input"]


boot()
time.sleep(1)
banner = sim("h", 2, r"ecu=")
if "ecu=" not in banner:
    sys.exit("the Mega is not running obd_ecu_sim: " + banner)
before = dump()
cmd("CONFIG")

# ---- 1. polling ----
cmd("BUS CAN CAN1 ENABLE")
cmd("BUS CAN CAN1 INPUT ENABLE")
sim("e")
cmd("SCAN PIDS", 1.5)
found = {e["canId"]: len(e["pids"]) for e in js("SCAN SUPPORTED JSON")}
check(f"SCAN PIDS finds both ECUs {found}", found == {0x7E8: 17, 0x7E9: 2})
for p in ("0x0C", "0x05", "0x0B", "0x70", "0x78 SENSOR 2", "0x05 0x7E9"):
    cmd("SET CAN " + p)
cmd("RUN")
sim("z", 2, "zeroed")
a = poll()["poll"]
time.sleep(10)
b, late = poll(), stats()[3]
rq, an = b["poll"]["requests"] - a["requests"], b["poll"]["answers"] - a["answers"]
check(f"polling: {rq} requests, {an} answers, txFail {b['poll']['txFail']}",
      rq > 200 and rq - an <= 1 and b["poll"]["txFail"] == 0)
check(f"multi-frame: flow control always arrives ({late} missing)", late == 0)
t = cmd("LIST INPUTS")
for pin, want in (("CAN:2", "14.65"), ("CAN:3", "7.06"), ("CAN:4", "660.00"), ("CAN:5", "70.00")):
    r = re.search(pin + r":.*", t)
    check(f"{pin} reads {want}", r is not None and f"= {want} " in r.group(0), t)

# ---- 2. an ECU that goes silent, then one that stops ACKing ----
toggle("s", "SILENT")
check("silent ECU: the poller backs off", wait_backoff(True), poll())
toggle("s", "answering")
check("it answers again: polling resumes", wait_backoff(False), poll())
toggle("l", "LISTEN-ONLY")
time.sleep(1.5)
sim("z", 2, "zeroed")
time.sleep(5)
rate = stats()[1]
check(f"nothing ACKs: retransmissions bounded ({rate}/s)", rate < 500)
toggle("l", "answering")
check("ACKs again: polling resumes", wait_backoff(False), poll())

# ---- 3. listen-only: silent, and no ACK (the sim's three TX buffers fill) ----
cmd("CONFIG")
ok = sum("SEND FAILED" not in sim("q 0C") for _ in range(6))
check(f"normal mode ACKs the sim's frames ({ok}/6 sent)", ok == 6)
print(cmd("BUS CAN CAN1 LISTEN").strip())
time.sleep(0.5)
sim("z", 2, "zeroed")
time.sleep(3)
check("LISTEN: no requests on the bus", stats()[0] == 0)
check("LISTEN: SCAN PIDS refused", "ERROR" in cmd("SCAN PIDS"))
failed = sum("SEND FAILED" in sim("q 0C") for _ in range(6))
check(f"LISTEN: frames are not ACKed ({failed}/6 sends refused, 3 expected)", failed >= 3)

# ---- 4. the OBD responder, with PREOBD frames beside it ----
cmd("BUS CAN CAN1 INPUT DISABLE")
cmd("BUS CAN CAN1 ENABLE")
for n in range(6):
    cmd(f"CLEAR CAN:{n}")
print(cmd("SET A0 COOLANT_TEMP VDO_120C").strip())
print(cmd("TEST INJECT A0 90").strip())
for o in ("OBD CAN1", "PREOBD CAN1 INTERVAL 50"):
    print(cmd("OUTPUT ADD " + o).strip())
cmd("RUN")
time.sleep(1)
toggle("s", "SILENT")
for q, want in (("q 00", "41 00"), ("q 05", "41 05 82"), ("p 05", "41 05 82")):
    got, last = 0, ""
    for _ in range(10):
        last = sim(q, 0.3)
        got += f" {want}" in last
    check(f"responder {q}: {got}/10 answered with {want}", got == 10, last)
print("other requests:", *(x.strip() for x in (sim("p 0C", 0.3), sim("q 09 02", 0.4))), sep="\n     ")
sim("k")
time.sleep(5)
k = sim("k", 2, r"\[count\].*\n")
print(re.search(r"\[count\].*", k).group(0).strip())
n = re.search(r" 500=(\d+)", k)
# The sim's two receive buffers lose part of each 9-frame burst, so only the
# first ID counts here; the sender's own counters say whether all were ACKed
check("PREOBD at 50 ms: 0x500 about 20 times a second", n and 95 <= int(n.group(1)) <= 115, k)
print(cmd("OUTPUT 2").strip())
for c, pat in (("SYSTEM STATUS", r"Longest loop pass:.*"), ("VERSION", r"RAM:.*"), ("VERSION", r"Last reset:.*")):
    print(re.search(pat, cmd(c)).group(0).strip())

cmd("CONFIG")
s.write(b"SYSTEM REBOOT\r\n")
boot()
after = dump()
diff = {k: (before.get(k), after.get(k)) for k in {*before, *after} if before.get(k) != after.get(k)}
check("configuration unchanged", not diff, diff)
print(f"\n{sum(results)}/{len(results)} passed")
sys.exit(0 if all(results) else 1)
