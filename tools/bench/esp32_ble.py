#!/usr/bin/env python3
"""ESP32-S3 native BLE console (BleSerial, Nordic UART Service) from the Mac.

    python3 tools/bench/esp32_ble.py scan
    python3 tools/bench/esp32_ble.py cli "VERSION" "LIST INPUTS"
    python3 tools/bench/esp32_ble.py dump N        # N x SYSTEM DUMP JSON, each must parse

The S3's ESP32_BT transport is a transparent NUS pipe (ARCHITECTURE §6.4), not
the nRF's preOBD GATT profile, so ble_probe.py doesn't apply. Matches the
device advertising NUS whose name is exactly "preOBD" (an nRF coprocessor
advertises "preOBD-XXXX"). Never SAVEs; sends only what you give it.
"""
import asyncio, json, sys, time
from bleak import BleakClient, BleakScanner

NUS = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
NUS_RX = "6e400002-b5a3-f393-e0a9-e50e24dcca9e"   # central writes
NUS_TX = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"   # peripheral notifies


async def find(timeout=15):
    return await BleakScanner.find_device_by_filter(
        lambda d, ad: (ad.local_name or d.name or "") == "preOBD"
        or NUS in [u.lower() for u in ad.service_uuids], timeout=timeout)


async def main(a):
    mode, rest = a[0], a[1:]
    if mode == "scan":
        found = await BleakScanner.discover(timeout=8, return_adv=True)
        for d, ad in found.values():
            name = ad.local_name or d.name or ""
            if name.startswith("preOBD") or NUS in [u.lower() for u in ad.service_uuids]:
                print(f"{d.address}  {name!r}  rssi {ad.rssi}  services {ad.service_uuids}")
        return
    dev = await find()
    if dev is None:
        sys.exit("no ESP32 preOBD advertising")
    buf = bytearray()
    async with BleakClient(dev) as c:
        print(f"connected {dev.address} mtu {c.mtu_size}")
        await c.start_notify(NUS_TX, lambda _, d: buf.extend(d))

        async def send(line, until=b"preOBD>", budget=10.0):
            buf.clear()
            data = (line + "\r\n").encode()
            for i in range(0, len(data), 20):
                await c.write_gatt_char(NUS_RX, data[i:i + 20], response=True)
            t = time.time()
            while time.time() - t < budget:
                await asyncio.sleep(0.05)
                if until in buf and buf.rstrip().endswith(b">"):
                    break
            return bytes(buf).decode(errors="replace"), time.time() - t

        if mode == "cli":
            for line in rest:
                out, dt = await send(line)
                print(f">>> {line}  ({dt:.2f} s)\n{out}")
        elif mode == "dump":
            n, ok = int(rest[0]) if rest else 3, 0
            for k in range(n):
                out, dt = await send("SYSTEM DUMP JSON", budget=30)
                i, j = out.find("{"), out.rfind("}")
                try:
                    json.loads(out[i:j + 1])
                    ok += 1
                    print(f"dump {k + 1}: {j - i + 1} B in {dt:.2f} s, parses")
                except ValueError as e:
                    print(f"dump {k + 1}: {len(out)} B in {dt:.2f} s, CORRUPT ({e})")
            print(f"{ok}/{n} intact")


asyncio.run(main(sys.argv[1:] or ["scan"]))
