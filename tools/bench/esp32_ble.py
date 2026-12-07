#!/usr/bin/env python3
"""ESP32-S3 built-in BLE (BleSerial, HM-10 layout) from the Mac.

    python3 tools/bench/esp32_ble.py scan
    python3 tools/bench/esp32_ble.py cli "VERSION" "LIST INPUTS"
    python3 tools/bench/esp32_ble.py dump N        # N x SYSTEM DUMP JSON, each must parse
    python3 tools/bench/esp32_ble.py elm ATZ ATE0 0100 0105   # ELM327: replies end at '>'

The S3's ESP32_BT transport looks like an HM-10 (#714): service FFE0, one
characteristic FFE1 for writes and notifies, not the nRF's preOBD GATT
profile, so ble_probe.py doesn't apply. It carries the console (cli, dump:
CONSOLE TRANSPORT ESP32_BT SECONDARY) or ELM327 (elm: OUTPUT ADD ELM327
ESP32_BT), one at a time. Matches the device named exactly "preOBD" (an nRF
coprocessor advertises "preOBD-XXXX"). Never SAVEs; sends only what you give it.
"""
import asyncio, json, sys, time
from bleak import BleakClient, BleakScanner

HM10 = "0000ffe0-0000-1000-8000-00805f9b34fb"
FFE1 = "0000ffe1-0000-1000-8000-00805f9b34fb"   # writes in, notifies out
NUS, NUS_RX, NUS_TX = HM10, FFE1, FFE1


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
        elif mode == "elm":
            for line in rest:
                buf.clear()
                await c.write_gatt_char(FFE1, (line + "\r").encode(), response=True)
                t = time.time()
                while time.time() - t < 5 and not buf.rstrip().endswith(b">"):
                    await asyncio.sleep(0.02)
                print(f">>> {line}  ({time.time() - t:.2f} s)  {bytes(buf)!r}")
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
