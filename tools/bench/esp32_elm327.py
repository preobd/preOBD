#!/usr/bin/env python3
"""#714 bench: ELM327 and the console over the ESP32-S3's built-in BLE (HM-10 layout).

    python3 tools/bench/esp32_elm327.py /dev/cu.usbserial-XXXX

Holds the USB console open for the whole run (opening the DevKitC's CP2102N
port resets the board; esp32_serial.py) and drives BLE with bleak meanwhile:

  1. console over FFE1: CONSOLE TRANSPORT ESP32_BT SECONDARY, VERSION, 5 dumps
  2. OUTPUT ADD ELM327 ESP32_BT is refused while the console uses ESP32_BT
  3. console off it, ELM327 on it: ATZ, ATE0, 0100, 0105 (A0 coolant), 01B0 (A1)
  4. CONSOLE TRANSPORT ESP32_BT SECONDARY is refused while ELM327 holds it

RAM only: never SAVEs; the next reset drops every change.
"""
import asyncio, json, re, sys, time
import serial
from bleak import BleakClient, BleakScanner

FFE1 = "0000ffe1-0000-1000-8000-00805f9b34fb"
if len(sys.argv) < 2:
    sys.exit(__doc__)
CSV = re.compile(r"^[A-Za-z][A-Za-z0-9_]*,[-0-9.naNA]+,[^,]*$")
usb = serial.Serial()
usb.port, usb.baudrate, usb.timeout = sys.argv[1], 115200, 0.1
usb.dtr = usb.rts = False
usb.open()
results = []


def usb_read(budget, until=None):
    t, out = time.time(), b""
    while time.time() - t < budget:
        out += usb.read(8192)
        if until and until in out:
            break
    return "\n".join(l for l in out.decode(errors="replace").splitlines() if not CSV.match(l.strip()))


def usb_cmd(c, wait=1.5):
    usb.reset_input_buffer()
    usb.write((c + "\r\n").encode())
    return usb_read(wait)


def check(name, ok, detail=""):
    results.append((name, ok))
    print(f"{'PASS' if ok else 'FAIL'}  {name}" + (f"  ({detail.strip()[-200:]})" if detail and not ok else ""))


async def ble_session(fn):
    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: (ad.local_name or d.name or "") == "preOBD", timeout=15)
    if dev is None:
        sys.exit("no ESP32 preOBD advertising")
    buf = bytearray()
    async with BleakClient(dev) as c:
        await c.start_notify(FFE1, lambda _, d: buf.extend(d))

        async def send(line, end, until, budget=10.0):
            buf.clear()
            await c.write_gatt_char(FFE1, (line + end).encode(), response=True)
            t = time.time()
            while time.time() - t < budget:
                await asyncio.sleep(0.02)
                if buf.rstrip().endswith(until):
                    break
            return bytes(buf).decode(errors="replace")
        return await fn(send)


usb_read(10, b"Watchdog ")
usb_read(1)
usb_cmd("CONFIG")
usb_cmd("SET A0 COOLANT_TEMP VDO_120C_TABLE")

# 1. console over FFE1
usb_cmd("CONSOLE TRANSPORT ESP32_BT SECONDARY")


async def console(send):
    v = await send("VERSION", "\r\n", b"preOBD>")
    check("console: VERSION over FFE1", "Firmware:" in v, v)
    ok = 0
    for _ in range(5):
        out = await send("SYSTEM DUMP JSON", "\r\n", b"preOBD>", 30)
        try:
            json.loads(out[out.find("{"):out.rfind("}") + 1])
            ok += 1
        except ValueError:
            pass
    check(f"console: SYSTEM DUMP JSON intact {ok}/5", ok == 5)
asyncio.run(ble_session(console))

# 2. ELM327 refused while the console holds ESP32_BT
r = usb_cmd("OUTPUT ADD ELM327 ESP32_BT")
check("ELM327 refused while the console uses ESP32_BT", "ERROR" in r and "console" in r, r)
print("      " + " / ".join(l.strip() for l in r.splitlines() if "ERROR" in l or "CONSOLE" in l))

# 3. console off, ELM327 on
usb_cmd("CONSOLE TRANSPORT NONE SECONDARY")
r = usb_cmd("OUTPUT ADD ELM327 ESP32_BT")
check("OUTPUT ADD ELM327 ESP32_BT accepted", "ERROR" not in r, r)
r = usb_cmd("OUTPUT LIST")
check("OUTPUT LIST shows it running", re.search(r"ELM327 on ESP32_BT - enabled(?!, not running)", r) is not None, r)
print("      " + " / ".join(l.strip() for l in r.splitlines() if "ELM327" in l))
usb_cmd("RUN", 2)


async def elm(send):
    out = {}
    for q in ("ATZ", "ATE0", "0100", "0105", "01B0", "010C"):
        out[q] = await send(q, "\r", b">", 5)
        print(f"      {q:5} -> {out[q]!r}")
    check("ATZ answers ELM327 v1.5", "ELM327" in out["ATZ"], out["ATZ"])
    check("ATE0 OK", "OK" in out["ATE0"], out["ATE0"])
    check("0100 answers 41 00", "41 00" in out["0100"], out["0100"])
    check("0105 (A0 coolant) answers 41 05", "41 05" in out["0105"], out["0105"])
    check("01B0 (A1 oil pressure) answers 41 B0", "41 B0" in out["01B0"], out["01B0"])
asyncio.run(ble_session(elm))

# 4. console refused while ELM327 holds ESP32_BT
usb_cmd("CONFIG")
r = usb_cmd("CONSOLE TRANSPORT ESP32_BT SECONDARY")
check("console refused while ELM327 uses ESP32_BT", "ERROR" in r, r)
print("      " + " / ".join(l.strip() for l in r.splitlines() if "ERROR" in l or "ELM327" in l or "OUTPUT" in l))

failed = [n for n, ok in results if not ok]
print(f"\n{len(results) - len(failed)}/{len(results)} passed" + (f"; FAILED: {', '.join(failed)}" if failed else ""))
sys.exit(1 if failed else 0)
