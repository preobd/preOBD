#!/usr/bin/env python3
"""bleak as a BLE central for quick protocol checks (no USB port needed).

    python3 tools/bench/ble_probe.py status
    python3 tools/bench/ble_probe.py cli "VERSION" "LIST INPUTS"
    python3 tools/bench/ble_probe.py elm ATZ ATE0 0100 010C      # FFE1, replies up to '>'
    python3 tools/bench/ble_probe.py realdash 5                  # FFE1 notifies for N s

Never SAVEs; sends only what you give it. Needs a free nRF BLE slot.
"""
import asyncio, sys, time
from bleak import BleakClient, BleakScanner

BASE = "4f424400-7072-654f-4244-00000000{:04x}"
SVC, CMD_TX, CMD_RX, STATUS = (BASE.format(x) for x in (0x0001, 0x0010, 0x0011, 0x0020))
FFE1 = "0000ffe1-0000-1000-8000-00805f9b34fb"


async def find():
    d = await BleakScanner.find_device_by_filter(
        lambda d, ad: SVC in [u.lower() for u in ad.service_uuids] or (d.name or "").startswith("preOBD"),
        timeout=15)
    if d is None:
        sys.exit("no preOBD BLE device advertising")
    return d


async def main(a):
    mode, rest = a[0], a[1:]
    dev = await find()
    async with BleakClient(dev) as c:
        print(f"connected {dev.name} {dev.address} MTU {c.mtu_size}")
        if mode == "status":
            got = []
            await c.start_notify(STATUS, lambda _, d: got.append(bytes(d)))
            await asyncio.sleep(7)
            v = bytes(await c.read_gatt_char(STATUS))
            print("read  :", len(v), v.hex())
            print("notify:", [(len(g), g.hex()) for g in got[:3]], f"({len(got)} in 7 s)")
        elif mode == "cli":
            buf = bytearray()
            await c.start_notify(CMD_RX, lambda _, d: buf.extend(d))
            await asyncio.sleep(0.5)
            for q in rest:
                buf.clear()
                await c.write_gatt_char(CMD_TX, (q + "\r\n").encode(), response=True)
                t = time.time()
                while time.time() - t < 12:
                    await asyncio.sleep(0.1)
                    if buf.rstrip().endswith(b"preOBD>") and time.time() - t > 0.4:
                        break
                print(f">>> {q}\n{buf.decode(errors='replace')}")
        elif mode == "elm":
            buf, ev = bytearray(), asyncio.Event()
            def on(_, d):
                buf.extend(d)
                if b">" in buf:
                    ev.set()
            await c.start_notify(FFE1, on)
            await asyncio.sleep(0.5)
            for q in rest:
                buf.clear(); ev.clear()
                await c.write_gatt_char(FFE1, (q + "\r").encode(), response=False)
                try:
                    await asyncio.wait_for(ev.wait(), 5)
                except asyncio.TimeoutError:
                    pass
                print(f">>> {q}\n    {bytes(buf)!r}")
        elif mode == "realdash":
            frames = []
            await c.start_notify(FFE1, lambda _, d: frames.append((time.time(), bytes(d))))
            secs = float(rest[0]) if rest else 5
            await asyncio.sleep(secs)
            print(f"{len(frames)} notifies in {secs} s")
            for t, f in frames[:12]:
                print(len(f), f.hex())
            import collections
            print("lengths:", collections.Counter(len(f) for _, f in frames))


asyncio.run(main(sys.argv[1:] or sys.exit(__doc__)))
