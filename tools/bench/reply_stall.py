#!/usr/bin/env python3
"""#635 bench: does a long console reply over BLE stall the outputs?

    python3 tools/bench/reply_stall.py PORT [--dumps 3] [--interval 50] [--can MEGA_PORT] [--watch SECS]

--watch SECS: no BLE from the Mac; the phone (the app's connect sequence)
drives the link, and a line every 10 s gives that window's largest gap.

PORT is the unit's USB console. bleak is the BLE central (needs the nRF in
framed mode and a free BLE slot).

--can MEGA_PORT: also a PREOBD output on CAN1 at the same interval, watched on
the bus by the ECU sim's frame monitor (knob m). CAN input is turned off on
CAN1 for it (PREOBD is refused on CAN input's bus). Opens the Mega's port
itself (that resets the sim): no ecu_sim_hold.py running. Keep the interval at
50 ms or more: the monitor prints every frame, and 9 frames per pass at 20 ms
overruns the Mega's 115200 serial.

  1. Adds a RAM-only `CSV USB` output at --interval ms (CONFIG, then RUN) and
     timestamps each pass on the host as it arrives on USB. A pass is the
     burst of lines one sendToOutputs() call prints; a gap between passes is
     how long loop() didn't reach the outputs.
  2. Baseline: 5 s with nothing on BLE. Then --dumps x `SYSTEM DUMP JSON` on
     Command TX, each waited out to its prompt.
  3. Prints the largest gap at rest and during the dumps, each dump's time
     and size, and the reply's JSON parses (the queue keeps it whole).
  4. BUS SERIAL 1 (the #635 queue's peak and how often it filled), then
     CONFIG + SYSTEM REBOOT: every change was RAM-only, so the reboot is the
     restore. Compare SYSTEM DUMP JSON with a snapshot taken before.

The CSV output's passes stand in for every loop()-paced output; with --can
the PREOBD frames on the bus are measured directly (0x500, the first frame of
each pass).

Never SAVEs.
"""
import asyncio, json, re, sys, threading, time
import serial
from bleak import BleakClient, BleakScanner

args = sys.argv[1:]
if not args or args[0].startswith("-"):
    sys.exit(__doc__)
port = args[0]
def opt(name, default):
    return type(default)(args[args.index(name) + 1]) if name in args else default
DUMPS = opt("--dumps", 3)
INTERVAL = opt("--interval", 50)
MEGA = opt("--can", "")
CSV_MS = max(INTERVAL, 100)   # a CSV output's floor
WATCH = opt("--watch", 0.0)   # seconds: no BLE from here, just measure (a phone drives)

BASE = "4f424400-7072-654f-4244-00000000{:04x}"
SVC, CMD_TX, CMD_RX = (BASE.format(x) for x in (0x0001, 0x0010, 0x0011))
CSV = re.compile(rb"^[A-Za-z][A-Za-z0-9_ ]*,[-0-9.naNAERO]+,[^,]*$")

s = serial.Serial(port, 115200, timeout=0.05)
time.sleep(0.3)


def cmd(c, wait=1.5):
    s.reset_input_buffer()
    s.write((c + "\r\n").encode())
    t, out = time.time(), b""
    while time.time() - t < wait:
        out += s.read(8192)
    return out.decode(errors="replace")


# --- set up the outputs (RAM only) ---
cmd("CONFIG")
def add(what, interval):
    r = cmd(f"OUTPUT ADD {what} INTERVAL {interval}")
    if not re.search(r"Output (\d+) added", r):
        cmd("RUN")
        sys.exit(f"OUTPUT ADD {what} failed:\n" + r)
    print(f"added {what} every {interval} ms")
add("CSV USB", CSV_MS)
if MEGA:
    print(cmd("BUS CAN CAN1 INPUT DISABLE").strip().splitlines()[-2:-1])
    add("PREOBD CAN1", INTERVAL)
cmd("RUN", 1.0)

# --- Mega: the sim's monitor, host time of each 0x500 frame ---
can_stamps = []
if MEGA:
    mega = serial.Serial(MEGA, 115200, timeout=0.05)
    time.sleep(3.0)          # opening the port reset it
    mega.reset_input_buffer()
    mega.write(b"m\n")
def mega_reader():
    buf = b""
    while not stop.is_set():
        d = mega.read(4096)
        if not d:
            continue
        now = time.perf_counter()
        buf += d
        *lines, buf = buf.split(b"\n")
        for ln in lines:
            if ln.strip().upper().startswith(b"500 "):
                can_stamps.append(now)

# --- USB reader: host time of each CSV line ---
stamps, stop = [], threading.Event()
def reader():
    buf = b""
    while not stop.is_set():
        d = s.read(4096)
        if not d:
            continue
        now = time.perf_counter()
        buf += d
        *lines, buf = buf.split(b"\n")
        for ln in lines:
            if CSV.match(ln.strip()):
                stamps.append(now)
s.reset_input_buffer()
th = threading.Thread(target=reader, daemon=True)
th.start()
if MEGA:
    th2 = threading.Thread(target=mega_reader, daemon=True)
    th2.start()


def passes(t0, t1):
    """Pass start times in [t0, t1]: lines closer than a third of the interval are one pass."""
    out, last = [], None
    for t in stamps:
        if t < t0 or t > t1:
            continue
        if last is None or t - last > CSV_MS / 3000.0:
            out.append(t)
        last = t
    return out


def can_passes(t0, t1):
    return [t for t in can_stamps if t0 <= t <= t1]


def max_gap(ps):
    return max((b - a for a, b in zip(ps, ps[1:])), default=float("nan")) * 1000


async def ble():
    d = await BleakScanner.find_device_by_filter(
        lambda d, ad: SVC in [u.lower() for u in ad.service_uuids] or (d.name or "").startswith("preOBD"),
        timeout=15)
    if d is None:
        sys.exit("no preOBD BLE device advertising")
    async with BleakClient(d) as c:
        print(f"BLE {d.name}, MTU {c.mtu_size}")
        buf = bytearray()
        await c.start_notify(CMD_RX, lambda _, x: buf.extend(x))
        await asyncio.sleep(1.0)
        t0 = time.perf_counter()
        await asyncio.sleep(5.0)
        t1 = time.perf_counter()
        rest = passes(t0, t1)
        crest = can_passes(t0, t1)
        print(f"at rest: CSV {len(rest)} passes in 5 s, largest gap {max_gap(rest):.0f} ms"
              + (f"; CAN 0x500 {len(crest)} frames, largest gap {max_gap(crest):.0f} ms" if MEGA else ""))
        if MEGA and len(crest) < 5:
            print("WARNING: the Mega saw almost no 0x500 frames: is the PREOBD output sending, and the sim on the bus?")
        worst, cworst = [], []
        for i in range(DUMPS):
            buf.clear()
            a = time.perf_counter()
            await c.write_gatt_char(CMD_TX, b"SYSTEM DUMP JSON\r\n", response=True)
            while time.perf_counter() - a < 20:
                await asyncio.sleep(0.02)
                if buf.rstrip().endswith(b"preOBD>") and len(buf) > 1000:
                    break
            b = time.perf_counter()
            await asyncio.sleep(1.2)
            # From 1 s before the command to 1 s after the prompt: a gap that
            # straddles either end is still one gap (at rest none exceeds ~110 ms)
            ps = passes(a - 1.0, b + 1.0)
            g = max_gap(ps)
            worst.append(g)
            cp = can_passes(a - 1.0, b + 1.0)
            cg = max_gap(cp)
            cworst.append(cg)
            text = buf.decode(errors="replace")
            j0, j1 = text.find("{"), text.rfind("}")
            try:
                json.loads(text[j0:j1 + 1]); ok = "parses"
            except Exception as e:
                ok = f"DOES NOT PARSE ({e})"
            print(f"dump {i + 1}: {len(buf)} B in {(b - a) * 1000:.0f} ms, JSON {ok}; "
                  f"CSV {len(ps)} passes, largest gap {g:.0f} ms"
                  + (f"; CAN {len(cp)} frames, largest gap {cg:.0f} ms" if MEGA else ""))
            await asyncio.sleep(0.5)
        print(f"RESULT CSV every {CSV_MS} ms, PREOBD every {INTERVAL} ms: CSV at rest {max_gap(rest):.0f} ms, "
              f"during dumps worst {max(worst):.0f} ms"
              + (f"; CAN at rest {max_gap(crest):.0f} ms, during dumps worst {max(cworst):.0f} ms" if MEGA else ""))

def watch():
    """Passive: someone else drives BLE (the app's connect). A line every 10 s
    with that window's largest gap, so it can be matched to what the phone did."""
    print(f"watching {WATCH:.0f} s: go")
    start = time.perf_counter()
    worst, wc, wcg = [], 0.0, 0.0
    while time.perf_counter() - start < WATCH:
        a = time.perf_counter()
        time.sleep(10.0)
        b = time.perf_counter()
        ps = passes(a - 0.5, b)
        cp = can_passes(a - 0.5, b)
        g, cg = max_gap(ps), max_gap(cp)
        wc, wcg = max(wc, g), max(wcg, cg)
        print(f"t+{b - start:5.0f} s: CSV largest gap {g:5.0f} ms"
              + (f"; CAN 0x500 {len(cp)} frames, largest gap {cg:5.0f} ms" if MEGA else ""), flush=True)
    print(f"RESULT over {WATCH:.0f} s: CSV worst {wc:.0f} ms" + (f"; CAN worst {wcg:.0f} ms" if MEGA else ""))

try:
    if WATCH > 0:
        watch()
    else:
        asyncio.run(ble())
finally:
    stop.set()
    th.join(1)
    if MEGA:
        th2.join(1)
        mega.close()
    cmd("CONFIG")
    print("\n".join(l for l in cmd("BUS SERIAL 1").splitlines() if "Framed" in l))
    print("restoring: SYSTEM REBOOT (nothing was saved)")
    s.write(b"SYSTEM REBOOT\r\n")
    time.sleep(0.5)
