#!/usr/bin/env python3
"""Bench check for the config-dirty bit (#703): serial 'Unsaved changes' line,
SYSTEM DUMP JSON firmware.unsaved and the BLE status extension flag (byte 33,
bit 0x04) must agree at each step.

    python3 tools/bench/config_dirty.py [serial-port] [--no-ble] [--with-save]

No SAVE by default. --with-save adds step e, the only SAVEs, in a
change / SAVE / restore / SAVE shape, so EEPROM ends holding the original
config; ask the bench's owner before passing it. Never JSON IMPORTs. Writes a snapshot
of SYSTEM DUMP JSON to .bench_snapshot_703.json (repo root) first.
"""
import asyncio, json, re, sys, time
import serial

PORT = next((a for a in sys.argv[1:] if a.startswith("/dev/")), "/dev/cu.usbmodem187699301")
USE_BLE = "--no-ble" not in sys.argv
SKIP_SAVE = "--with-save" not in sys.argv
SNAP = __file__.rsplit("/tools/", 1)[0] + "/.bench_snapshot_703.json"
BASE = "4f424400-7072-654f-4244-00000000{:04x}"
SVC, STATUS = BASE.format(1), BASE.format(0x20)

ser = None
ble_latest = {"v": None, "n": 0}


def cmd(line, idle=0.8, maxwait=15):
    ser.reset_input_buffer()
    ser.write((line + "\r\n").encode())
    buf, last, t0 = b"", time.time(), time.time()
    while time.time() - t0 < maxwait:
        d = ser.read(4096)
        if d:
            buf += d; last = time.time()
        elif time.time() - last > idle and buf:
            break
    return buf.decode(errors="replace")


def dump():
    out = cmd("SYSTEM DUMP JSON", idle=2.0)
    a, b = out.find("{"), out.rfind("}")
    return json.loads(out[a:b + 1])


def unsaved_line():
    m = re.search(r"Unsaved changes: (yes|no)", cmd("SYSTEM STATUS", idle=1.2))
    return m.group(1) if m else None


def ble_flag():
    v = ble_latest["v"]
    return None if v is None or len(v) < 34 else bool(v[33] & 0x04)


def report(step):
    time.sleep(1.5)
    d = dump()
    fw = d.get("firmware", {})
    print(f"[{step}] status={unsaved_line()} json.unsaved={fw.get('unsaved')} "
          f"gen={fw.get('configGeneration')} sea={sea_of(d)} "
          f"ble_bit={ble_flag()} (notifies={ble_latest['n']}, len={len(ble_latest['v'] or b'')})")
    return d


def _walk(o):
    if isinstance(o, dict):
        for k, v in o.items():
            yield k, v
            yield from _walk(v)
    elif isinstance(o, list):
        for v in o:
            yield from _walk(v)


def sea_of(d):
    return [v for k,v in _walk(d) if k=="seaLevelPressure"][0]


def steps():
    global ser
    ser = serial.Serial(PORT, 115200, timeout=0.2)
    time.sleep(3)
    cmd("")
    d0 = report("a boot")
    import os
    if not os.path.exists(SNAP):
        open(SNAP, "w").write(json.dumps(d0, indent=1))
    orig = sea_of(d0)
    alt = 1000.0 if abs(orig - 1000.0) > 1 else 990.0
    print("original sea level:", orig, "alt:", alt)
    print(cmd("CONFIG").strip()[-80:])
    print(cmd(f"SYSTEM SEA_LEVEL {alt}").strip())
    report("b changed")
    print(cmd(f"SYSTEM SEA_LEVEL {orig}").strip())
    report("c restored")
    print(cmd(f"SYSTEM SEA_LEVEL {alt}").strip())
    report("d1 changed again")
    print(cmd("LOAD", idle=2.0).strip())
    d = report("d2 after LOAD")
    print("   value back to original:", sea_of(d) == orig)
    if SKIP_SAVE:
        print("(step e skipped: pass --with-save to run the SAVE steps)")
    else:
      print(cmd(f"SYSTEM SEA_LEVEL {alt}").strip())
      report("e1 changed")
      print(cmd("SAVE", idle=2.5).strip())
      report("e2 after SAVE")
      print(cmd(f"SYSTEM SEA_LEVEL {orig}").strip())
      report("e3 restored vs saved")
      print(cmd("SAVE", idle=2.5).strip())
      report("e4 after 2nd SAVE")
    print(cmd("SET").strip()[:100])
    report("f1 usage error")
    print(cmd("SYSTEM SEA_LEVEL abc").strip()[:100])
    report("f2 bad value")
    print(cmd("NOSUCHCOMMAND").strip()[:100])
    report("f3 unknown cmd")
    try:
        ser.write(b"SYSTEM REBOOT\r\n")
        time.sleep(1)
        ser.close()
    except Exception:
        pass
    time.sleep(2)
    for _ in range(40):
        try:
            ser = serial.Serial(PORT, 115200, timeout=0.2)
            break
        except Exception:
            time.sleep(0.5)
    time.sleep(4)
    cmd("")
    d = report("g after reboot")
    json.dump(d, open(SNAP.replace(".json", "_final.json"), "w"), indent=1)
    ser.close()
    return d


async def main():
    if not USE_BLE:
        steps(); return
    from bleak import BleakClient, BleakScanner
    dev = await BleakScanner.find_device_by_filter(
        lambda d, ad: (d.name or "").startswith("preOBD") or SVC in [u.lower() for u in ad.service_uuids], timeout=20)
    if dev is None:
        print("BLE: no preOBD advertising (phone connected?) - serial only")
        steps(); return
    def on(_, data):
        ble_latest["v"] = bytes(data); ble_latest["n"] += 1
    async with BleakClient(dev) as c:
        print("BLE connected", dev.name)
        await c.start_notify(STATUS, on)
        ble_latest["v"] = bytes(await c.read_gatt_char(STATUS))
        task = asyncio.create_task(asyncio.to_thread(steps))
        while not task.done():
            await asyncio.sleep(0.5)
        d = task.result()

asyncio.run(main())
