<p align="center">
  <img src="webapp/icon-512.png" alt="preOBD" width="220">
</p>
<p align="center">
  <strong>Open-source engine monitoring for classic cars and other vehicles without OBD-II diagnostics.</strong>
</p>

<p align="center">
  <a href="docs/getting-started/GETTING_STARTED.md">Getting Started</a> ·
  <a href="docs/README.md">Documentation</a> ·
  <a href="https://preobd.github.io/preOBD/">Web Bluetooth page</a> ·
  <a href="https://preobd.github.io/preOBD/sensors.html">Sensor lookup</a> ·
  <a href="docs/reference/SERIAL_COMMANDS.md">Command reference</a> ·
  <a href="CHANGELOG.md">Changelog</a>
</p>

<p align="center">
  <img alt="Status: beta" src="https://img.shields.io/badge/status-beta-orange">
  <img alt="Boards" src="https://img.shields.io/badge/boards-Teensy%20%C2%B7%20STM32%20%C2%B7%20ESP32--S3%20%C2%B7%20Mega-2e5c34">
  <img alt="Licence: MIT + NonCommercial" src="https://img.shields.io/badge/licence-MIT%20%2B%20NonCommercial-blue">
</p>

> **⚠️ BETA SOFTWARE** — See [DISCLAIMER](DISCLAIMER.md) for important safety information.

---

## What is preOBD?

preOBD reads the temperature, pressure, voltage, RPM and speed senders a classic
car already has — or new ones you fit — and makes the readings available on a
dash LCD or OLED, in OBD-II phone apps, in RealDash, on CAN gauges and dashes,
and in SD-card logs. It can sound
alarms and switch relays for fans and pumps. It runs on a Teensy,
Feather STM32F405, ESP32-S3 or Arduino Mega and is configured by typing commands over USB.

**What it does:**
- Reads temperature (thermocouples, VDO/Smiths/Stewart-Warner/AC Delco/Bosch/Jeep senders, NTC thermistors, 0.5–4.5V sensors)
- Reads pressure (resistive senders, 0.5–4.5V sensors, MAP sensors), fuel level and throttle position
- Reads battery voltage, engine RPM (from the alternator W terminal or a 12 V tach output) and vehicle speed (hall-effect sensors)
- Reads ambient temperature, pressure and humidity (BME280)
- Imports OBD-II PIDs from a modern ECU on the CAN bus — mix classic gauges with an engine swap's data
- Shows readings on a 20×4 LCD, or on the Adafruit FeatherWing OLED 128×64 on the Feather STM32F405
- Answers OBD-II requests over CAN, so ELM327 adapters and apps such as Torque and OBD Fusion work
- Emulates an ELM327 over Bluetooth LE, so OBD-II apps can connect with no adapter
- Streams to RealDash
- Broadcasts every sensor on CAN for gauges and dashes: preOBD's own frames (`PREOBD`, with a [DBC file](docs/can/preOBD.dbc)) or the broadcast of a Haltech (`HALTECH`), MegaSquirt (`MEGASQUIRT`), MaxxECU (`MAXXECU`) or AEM (`AEMNET`) ECU, for gauges made to read one
- Logs to an SD card or the serial port
- Sounds alarms and switches 12V relays (cooling fans, pumps, warning lights)
- Can also be configured and monitored from a browser over Bluetooth, with the [Web Bluetooth page](https://preobd.github.io/preOBD/)
- On the Feather STM32F405, can take firmware updates through its own bootloader (a second build, `feather_f405_ota`): checked before they install, rolled back with their configuration if they don't start ([how](docs/reference/SERIAL_COMMANDS.md#firmware-update-feather-stm32f405))

**What it doesn't do:**
- Engine control (monitoring only; relay outputs are auxiliary)
- Provide safety certification or guarantees

---

## Getting Started

1. **[Choose your hardware](docs/getting-started/CHOOSING_HARDWARE.md)** — a Teensy 4.1 is recommended
2. **[Getting Started](docs/getting-started/GETTING_STARTED.md)** — install the tools, flash the board and get your first reading on the bench, in about an hour
3. Find your senders in the **[Sensor Selection Guide](docs/guides/sensor-types/SENSOR_SELECTION_GUIDE.md)** and wire them up

Configuration is a few commands over USB:

```
CONFIG
SET A0 COOLANT_TEMP VDO_120C      # pin, what it measures, which sender
SET A1 OIL_PRESSURE VDO_5BAR
SET A1 ALARM MIN 0.7                    # alarm below 0.7 bar
SAVE
RUN
```

Type `HELP` on the device for the full command list.

---

## Supported Hardware

| Board | Notes |
|-------|-------|
| **Teensy 4.1** | Recommended — every feature, built-in SD slot, 3 native CAN buses |
| Teensy 4.0 / 3.6 | Every feature; native CAN |
| Feather STM32F405 | Every feature; native CAN (bxCAN), built-in SD slot, takes the [OLED FeatherWing](docs/guides/outputs/LCD_DISPLAY_GUIDE.md#oled-featherwing-feather-stm32f405) |
| ESP32-S3 | Every feature; native CAN (TWAI) |
| Arduino Mega 2560 | 5V; up to 8 inputs; no SD logging, RealDash or Bluetooth OBD (8 KB RAM) |

See [Choosing Hardware](docs/getting-started/CHOOSING_HARDWARE.md) for the full comparison.

---

## Documentation

**Start here**
- [Choosing Hardware](docs/getting-started/CHOOSING_HARDWARE.md)
- [Getting Started](docs/getting-started/GETTING_STARTED.md) — zero to first reading
- [Quick Reference](docs/getting-started/QUICK_REFERENCE.md) — everyday commands
- [Troubleshooting](docs/TROUBLESHOOTING.md)

**Guides** — sensors, wiring, alarms, relays, outputs: see the [documentation index](docs/README.md)

**Reference**
- [Serial Commands](docs/reference/SERIAL_COMMANDS.md) — every command
- [OBD-II PIDs](docs/reference/OBD2_PID_REFERENCE.md)

**Contributing** — [Development documentation](docs/development/README.md)

---

## Contributing

Contributions are welcome:

1. **Sensor calibrations** — share data for senders that aren't in the library yet
2. **Platform testing** — try it on your hardware and report back
3. **Documentation** — tell us what was unclear
4. **Bug reports** — help make it more reliable

Please test on hardware before submitting, include datasheets for new sensors, and
follow the existing code style. The [development documentation](docs/development/README.md)
explains how the code is organised.

## Community and Support

- **GitHub Issues** — bug reports and feature requests
- **GitHub Discussions** — questions and setup help

When asking for help, include your board, the output of `VERSION`, `SYSTEM DUMP`
and `SYSTEM DIAG`, and what you've already tried. See [Troubleshooting](docs/TROUBLESHOOTING.md).

## Projects Built on preOBD

- [OMOBD](https://github.com/maxhayim/OMOBD) — preOBD for classic Mercedes-Benz
  OM diesel engines (OM617 first): ESP32-S3 Wi-Fi browser dashboard,
  calculated boost/vacuum and engine hours, and OM engine profiles.
  Non-commercial, under preOBD's licence.

## The Story, and How AI Is Used

preOBD started around late 2020 as an Arduino Uno project with a piezo buzzer and a
hobby LCD. Before I had a working prototype, my Land Rover left me stranded on an
island. One simple audible buzzer could have made the difference between a bad
situation and a worse one. By 2022 I had made the first rudimentary Arduino Mega
shield. The project was called openEMS then, and the idea hasn't changed: read a
classic car's analog sensors and send the data wherever you want it. Today preOBD
runs in that same Land Rover.

I designed preOBD and wrote the early versions myself, before this repository
existed. **Everything published here, from the first commit on, was made with the
help of AI coding tools, mainly Claude.** AI has written most of the code under my
direction, and does much of the code review too. That's how a one-person project
grew to this many boards, sensors and outputs. I decide what gets built, how it
should behave and what ships.

You don't have to take the code on trust, whoever typed it. The source and its
automated tests are here to read and run, I bench test on real boards, and I run
it in my own car. It's still beta: read the [DISCLAIMER](DISCLAIMER.md), and check
readings against a known-good gauge before you rely on them.

Mistakes are my responsibility. If you find one, please open an issue.

## License

preOBD is licensed under a custom **MIT + NonCommercial License**.

### What You Can Do (Personal / Noncommercial Use)
- Use the software for personal projects
- Modify, fork, or extend the software
- Publish your modifications (noncommercially)
- Learn from and build upon the source code
- Use it for educational or research purposes

### What You Cannot Do (Without Permission)
- Sell the software
- Bundle it into a product you sell
- Use it in a for-profit business
- Monetize it in any form
- Distribute commercial derivatives

For commercial use, contact: info@preobd.com

See [LICENSE](LICENSE) file for complete terms.

---

**preOBD is beta software. See [DISCLAIMER](DISCLAIMER.md) for important safety information and limitations.**
