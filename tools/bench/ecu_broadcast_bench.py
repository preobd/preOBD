#!/usr/bin/env python3
"""#822 bench: an ECU broadcast output (MEGASQUIRT, MAXXECU, AEMNET) on the wire, checked against the maker's document.

    python3 tools/bench/ecu_broadcast_bench.py <format> <preOBD port> <mega port>

Runs on the bench Pi as it is (standard library only: it has no pyserial).
Needs preOBD's CAN1 on the bus of the Mega ECU sim (tools/bench/obd_ecu_sim,
500 kbit/s), which ACKs the frames, prints them with `m` and counts them with `k`.

With temporary inputs and TEST INJECT values it checks:
  1. the refusals: a 250 kbit/s bus, a second output of the format, a BAUDRATE
     change under it, a PREOBD beside it allowed;
  2. each input ALONE on the output: exactly the frames that carry it, every
     byte of them (the rest 0). One input at a time because the sim's MCP2515
     has two receive buffers and drops the tail of a long burst;
  3. a NaN reading (frame still sent, field 0) and OUTPUT <id>'s detail;
  4. every input together: all the frames' IDs on the bus, the pass rate at 50
     and at 20 ms, nothing skipped or unACKed.
SPEC below is copied from the maker's document, NOT from the firmware's table.
Never sends SAVE: it re-imports the SYSTEM DUMP JSON it took at the start,
checks the dump came back identical and leaves the board in RUN.
"""
import copy, json, os, re, select, sys, termios, time, tty

# application: (value to inject in base units, [(CAN ID, first byte, raw value)])
def f10(c): return round((c * 1.8 + 32) * 10)          # degC -> 0.1 degF
def psi10(bar): return round(bar * 14.5037738 * 10)    # bar -> 0.1 psi
MS = {   # "Megasquirt CAN realtime data broadcasting format", 2016-02-17: big-endian, value = raw / 10
    "ENGINE_RPM":          (3210,  [(1512, 2, 3210), (1520, 6, 3210)]),
    "MAP_PRESSURE":        (0.987, [(1512, 0, 987), (1522, 2, 987)]),
    "COOLANT_TEMP":        (90,    [(1512, 4, f10(90)), (1522, 6, f10(90))]),
    "THROTTLE_POSITION":   (45.6,  [(1512, 6, 456), (1523, 0, 456)]),
    "INTAKE_AIR_TEMP":     (-30,   [(1513, 4, f10(-30)), (1522, 4, f10(-30))]),
    "EGT":                 (800,   [(1514, 4, f10(800)), (1542, 0, f10(800))]),
    "PRIMARY_BATTERY":     (13.8,  [(1515, 0, 138), (1523, 2, 138)]),
    "VEHICLE_SPEED":       (100.8, [(1516, 0, 280), (1562, 0, 280)]),        # m/s
    "BAROMETRIC_PRESSURE": (0.95,  [(1522, 0, 950)]),
    # Generic sensors 1-4: preOBD's documented slots
    "OIL_PRESSURE":        (3.0,   [(1515, 2, psi10(3.0)), (1533, 0, psi10(3.0))]),
    "FUEL_PRESSURE":       (4.0,   [(1515, 4, psi10(4.0)), (1533, 2, psi10(4.0))]),
    "OIL_TEMP":            (110,   [(1533, 4, f10(110))]),
    "TRANS_TEMP":          (80,    [(1533, 6, f10(80))]),
}
MX = {   # MaxxECU_Default_CAN_protocol_v1.3.dbc: little-endian
    "ENGINE_RPM":          (3210,  [(0x520, 0, 3210)]),
    "THROTTLE_POSITION":   (45.6,  [(0x520, 2, 456)]),
    "MAP_PRESSURE":        (0.987, [(0x520, 4, 987)]),
    "VEHICLE_SPEED":       (100.8, [(0x522, 6, 1008)]),
    "PRIMARY_BATTERY":     (13.82, [(0x530, 0, 1382)]),
    "BAROMETRIC_PRESSURE": (0.95,  [(0x530, 2, 950)]),
    "INTAKE_AIR_TEMP":     (-30,   [(0x530, 4, -300)]),
    "COOLANT_TEMP":        (90,    [(0x530, 6, 900)]),
    "EGT":                 (800,   [(0x531, 6, 800)]),
    "OIL_PRESSURE":        (3.0,   [(0x536, 4, 3000)]),       # gauge
    "OIL_TEMP":            (110,   [(0x536, 6, 1100)]),
    "FUEL_PRESSURE":       (4.0,   [(0x537, 0, 4000)]),       # gauge
    "TRANS_TEMP":          (80,    [(0x540, 4, 800)]),
    "DIFF_TEMP":           (70,    [(0x540, 6, 700)]),
}
AEM = {   # AEMNet_170116_Public.pdf: 29-bit IDs, big-endian; a 4th item: a one-byte field
    "ENGINE_RPM":          (3210,  [(0x01F0A000, 0, round(3210 / 0.39063))]),
    "THROTTLE_POSITION":   (45.6,  [(0x01F0A000, 4, round(45.6 / 0.0015259))]),
    "INTAKE_AIR_TEMP":     (-30,   [(0x01F0A000, 6, -30, 1)]),
    "COOLANT_TEMP":        (90,    [(0x01F0A000, 7, 90, 1)]),
    "VEHICLE_SPEED":       (100.8, [(0x01F0A003, 2, round(100.8 / 0.0062865))]),
    "PRIMARY_BATTERY":     (13.82, [(0x01F0A003, 6, round(13.82 / 0.0002455))]),
    "MAP_PRESSURE":        (0.987, [(0x01F0A004, 0, 987)]),               # 0.1 kPa absolute
    "FUEL_PRESSURE":       (4.0,   [(0x01F0A004, 3, 100, 1)]),            # 0.04 bar gauge
    "OIL_PRESSURE":        (3.0,   [(0x01F0A004, 4, 75, 1)]),
    "BAROMETRIC_PRESSURE": (0.95,  [(0x01F0A007, 3, (95 - 50) * 4, 1)]),  # 0.25 kPa from 50 kPa
    "OIL_TEMP":            (110,   [(0x01F0A007, 6, 110 + 50, 1)]),       # degC from -50
    "TRANS_TEMP":          (80,    [(0x01F0A008, 0, 80 + 50, 1)]),
    "BRAKE_PRESSURE":      (60.0,  [(0x01F0A009, 0, round(60 / 0.006895))]),
}
# tol: how far a two-byte raw value may be off. AEM prints its factors rounded
# (0.39063 for 25600/65536), so the last bit of a large value depends on the rounding
FORMATS = {"MEGASQUIRT": dict(spec=MS, order="big"), "MAXXECU": dict(spec=MX, order="little"),
           "AEMNET": dict(spec=AEM, order="big", tol=1)}

# application: (pin, sensor) for the temporary inputs, on pins nothing else uses on a Teensy 4.1
RIG = {
    "ENGINE_RPM": ("32", "W_PHASE_RPM"), "VEHICLE_SPEED": ("33", "HALL_SPEED"),
    "MAP_PRESSURE": ("A10", "GENERIC_BOOST"), "THROTTLE_POSITION": ("A11", "GENERIC_TPS"),
    "INTAKE_AIR_TEMP": ("A12", "VDO_120C_TABLE"), "PRIMARY_BATTERY": ("A13", "VOLTAGE_DIVIDER"),
    "BAROMETRIC_PRESSURE": ("A14", "GENERIC_BOOST"), "FUEL_PRESSURE": ("A15", "GENERIC_BOOST"),
    "TRANS_TEMP": ("A16", "VDO_120C_TABLE"), "COOLANT_TEMP": ("A2", None), "OIL_PRESSURE": ("A3", None),
    "OIL_TEMP": ("A4", None), "EGT": ("34", "MAX6675"), "DIFF_TEMP": ("A17", "VDO_120C_TABLE"),
    "BRAKE_PRESSURE": ("A17", "GENERIC_BOOST"),   # no format carries both it and DIFF_TEMP
}


class Port:
    """A raw serial port on the standard library."""
    def __init__(self, path):
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
        tty.setraw(self.fd)
        a = termios.tcgetattr(self.fd)
        a[4] = a[5] = termios.B115200
        a[2] |= termios.CLOCAL | termios.CREAD
        termios.tcsetattr(self.fd, termios.TCSANOW, a)

    def read_for(self, seconds, until=None):
        end, out = time.time() + seconds, b""
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                out += os.read(self.fd, 8192)
                if until and until in out:
                    break
        return out.decode(errors="replace")

    def write(self, data):
        while data:
            data = data[os.write(self.fd, data[:512]):]

    def ask(self, line, seconds=1.5, until=None):
        termios.tcflush(self.fd, termios.TCIFLUSH)
        self.write(line.encode() + b"\r\n")
        return self.read_for(seconds, until)


results = []


def check(name, ok, detail=""):
    results.append((name, bool(ok)))
    print(("PASS " if ok else "FAIL ") + name, flush=True)
    if not ok and detail != "":
        print("     " + str(detail).replace("\n", "\n     "))


FRAME = re.compile(r"^([0-9A-F]{8}|[0-9A-F]{3})((?: [0-9A-F]{2}){8})\s*$")
PASSES = re.compile(r"Passes sent: (\d+), skipped \(still leaving\): (\d+), unACKed \(dropped\): (\d+)")


def main():
    if len(sys.argv) != 4 or sys.argv[1].upper() not in FORMATS:
        sys.exit(__doc__)
    name = sys.argv[1].upper()
    fmt = FORMATS[name]
    dev, sim = Port(sys.argv[2]), Port(sys.argv[3])
    sim.read_for(4)                                  # opening the port resets the Mega
    cmd = lambda c, wait=1.0, until=b"preOBD> ": dev.ask(c, wait, until)

    def dump():
        text = dev.ask("SYSTEM DUMP JSON", 8, b"\npreOBD> ")
        return json.loads(text[text.find("{"):text.rfind("}") + 1])

    def comparable(d):
        d = copy.deepcopy(d)
        for k in ("firmware", "exportedAt", "timestamp", "mode"):
            d.pop(k, None)
        d.get("system", {}).pop("pins", None)        # live state: CAN1 holds its pins until a reboot
        return d

    def import_doc(doc):
        payload = json.dumps(doc, separators=(",", ":")).encode()
        dev.write(f"JSON IMPORT {len(payload)}\n".encode())   # no \r: a \n after it would count as the payload's first byte
        head = dev.read_for(3, b"bytes")
        if "Ready for" not in head:
            return head
        dev.write(payload)
        return dev.read_for(8, b"preOBD> ")

    def capture(seconds):
        sim.ask("m", 0.1)
        text = sim.read_for(seconds)
        sim.ask("m", 0.2)
        got = {}
        for line in text.splitlines():
            g = FRAME.match(line.strip())
            if g:
                got[int(g.group(1), 16)] = bytes.fromhex(g.group(2))
        return got

    def expected(apps):
        out = {}
        for app in apps:
            for fid, first, raw, *n in fmt["spec"][app][1]:
                n = n[0] if n else 2
                out.setdefault(fid, bytearray(8))[first:first + n] = (raw % (1 << 8 * n)).to_bytes(n, fmt["order"])
        return {k: bytes(v) for k, v in out.items()}

    def matches(got, app):
        """Every byte as the document has it; a two-byte field within fmt's tol."""
        want, tol = expected([app]), fmt.get("tol", 0)
        if got == want:
            return True
        if not tol or got.keys() != want.keys():
            return False
        for fid, first, raw, *n in fmt["spec"][app][1]:
            if n:
                continue
            if abs(int.from_bytes(got[fid][first:first + 2], fmt["order"]) - raw) > tol:
                return False
            g = bytearray(got[fid])
            g[first:first + 2] = want[fid][first:first + 2]
            got = {**got, fid: bytes(g)}
        return got == want

    show = lambda d: " ".join(f"{k:X}[{v.hex(' ')}]" for k, v in sorted(d.items()))

    for _ in range(5):                               # a board still booting drops the first line
        if "CONFIG MODE" in cmd("CONFIG", 2).upper():
            break
    else:
        sys.exit("preOBD didn't enter CONFIG mode")
    base = dump()
    snap = os.path.expanduser(time.strftime(f"~/.preobd/{name.lower()}-%Y%m%d-%H%M%S.json"))
    os.makedirs(os.path.dirname(snap), exist_ok=True)
    with open(snap, "w") as f:
        json.dump(base, f, indent=1)
    print(f"settings saved to {snap}")
    try:
        # ---- 1. the refusals ----
        cmd("BUS CAN CAN1 ENABLE", 2)
        cmd("BUS CAN CAN1 BAUDRATE 250000", 2)
        r = cmd(f"OUTPUT ADD {name} CAN1", 2)
        check("1a. refused at 250 kbit/s, naming the rate", "needs a 500 kbit/s bus" in r, r)
        cmd("BUS CAN CAN1 BAUDRATE 500000", 2)
        r = cmd(f"OUTPUT ADD {name} CAN1", 2)
        g = re.search(r"[Oo]utput (\d+)", r)
        check("1b. added at 500 kbit/s", g and "ERROR" not in r, r)
        if not g:
            return
        oid = g.group(1)
        r = cmd(f"OUTPUT ADD {name} CAN1", 2)
        check("1c. a second one refused (same IDs)", "shares CAN IDs" in r, r)
        r = cmd("BUS CAN CAN1 BAUDRATE 1000000", 2)
        check("1d. BAUDRATE 1000000 refused under it", f"output {oid} ({name}) needs 500 kbit/s" in r, r)

        # ---- the inputs ----
        cmd("BUS SPI 0", 2)                           # EGT's MAX6675
        have = {i["application"]: i for i in base.get("inputs", []) if "application" in i}
        for app in fmt["spec"]:
            pin, sensor = RIG[app]
            if sensor and app not in have:
                r = cmd(f"SET {pin} {app} {sensor}", 2)
                check(f"2. SET {pin} {app} {sensor}", "configured as" in r, r)
            value = fmt["spec"][app][0]
            r = cmd(f"TEST INJECT {pin} {value}")
            check(f"2. TEST INJECT {pin} {value} ({app})", "Injecting" in r, r)
        cmd(f"OUTPUT {oid} INTERVAL 100")
        pins = [RIG[a][0] for a in fmt["spec"]]
        for pin in pins:
            cmd(f"SET {pin} ROUTE {oid} DISABLE")
        check("2. nothing routed: nothing sent", capture(1) == {})

        # ---- 2. each input alone, byte for byte ----
        for app in fmt["spec"]:
            pin = RIG[app][0]
            cmd(f"SET {pin} ROUTE {oid} ENABLE")
            time.sleep(0.25)
            got, want = capture(0.8), expected([app])
            check(f"2. {app} alone: {show(want)}", matches(got, app), "got " + show(got))
            if app == "OIL_PRESSURE":
                # ---- 3. no data ----
                cmd(f"TEST INJECT {pin} NAN")
                time.sleep(0.25)
                got = capture(0.8)
                check("3a. NaN: the frames stay, all 0", got == {k: bytes(8) for k in want}, show(got))
                cmd(f"TEST INJECT {pin} {fmt['spec'][app][0]}")
            cmd(f"SET {pin} ROUTE {oid} DISABLE")

        # ---- 4. all together ----
        for pin in pins:
            cmd(f"SET {pin} ROUTE {oid} ENABLE")
        d = cmd(f"OUTPUT {oid}", 2)
        print("     " + d.replace("\n", "\n     "))
        check("3b. OUTPUT <id> names the rate and the guide", f"500 kbit/s), every interval; see docs/can/{name}.md" in d, d)
        want = set(expected(fmt["spec"]))
        for ms in (50, 20):
            cmd(f"OUTPUT {oid} INTERVAL {ms}")
            time.sleep(0.5)
            sim.ask("k", 0.3)
            t0, a = time.time(), PASSES.search(cmd(f"OUTPUT {oid}", 2))
            time.sleep(6)
            t1, b = time.time(), PASSES.search(cmd(f"OUTPUT {oid}", 2))
            seen = {int(k, 16): int(v) for k, v in re.findall(r"([0-9A-F]+)=(\d+)", sim.ask("k", 0.5))}
            rate = (int(b[1]) - int(a[1])) / (t1 - t0)
            print(f"     {ms} ms: {rate:.1f} passes/s; frames the sim caught: " + " ".join(f"{k:X}={v}" for k, v in sorted(seen.items())))
            check(f"4. every {ms} ms: {1000 / ms:.0f} passes/s", abs(rate * ms / 1000 - 1) < 0.04, rate)
            check(f"4. every {ms} ms: none skipped or unACKed", a[2] == b[2] and a[3] == b[3], (a[0], b[0]))
            check(f"4. every {ms} ms: only this format's IDs on the bus", seen and set(seen) <= want, sorted(map(hex, seen)))
        r = cmd("OUTPUT ADD PREOBD CAN1 INTERVAL 200", 2)
        check("4. a PREOBD output beside it is allowed", re.search(r"[Oo]utput \d+", r) and "ERROR" not in r, r)
    finally:
        cmd("TEST CLEAR")
        cmd("CONFIG", 2)
        r = import_doc(base)
        check("settings put back", "pplied" in r, r)
        check("the settings match the ones at the start", comparable(dump()) == comparable(base))
        cmd("RUN", 2)
        fails = [n for n, ok in results if not ok]
        print(f"\n{len(results) - len(fails)}/{len(results)} passed" + ("" if fails else ": PASSED"))
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
