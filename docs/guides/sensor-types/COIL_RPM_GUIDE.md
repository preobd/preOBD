# Tach Output RPM Guide

**Engine RPM from a 12V tach output, for engines whose alternator has no W terminal**

---

## ⚠️ CRITICAL SAFETY WARNING

**Do not connect the ignition coil's negative terminal.** It spikes to a few hundred volts at every spark which can destroy the board. Reading it needs a high-voltage input circuit, and preOBD hasn't been tested on a real coil yet.

**A 12V tach output needs a divider too.** No board pin accepts 12V.

---

## What it reads

A **tach output** is a wire from the ECU, CDI box or ignition module that drives the car's own rev counter. It gives one 12V pulse for each spark.

- **CDI ignition (MSD and similar):** use the box's tach output.
- **No tach output, but an alternator with a W terminal:** use [W_PHASE_RPM](W_PHASE_RPM_GUIDE.md).

---

## Quick Start

A 4-cylinder engine:
```
SET 5 ENGINE_RPM COIL_RPM
SET 5 CAL COIL 4
SAVE
```

## The number to set

It is the number of pulses in **two engine turns**.

| Engine and signal | Value |
|-------------------|-------|
| Four-stroke, tach output or one coil for all cylinders | Number of cylinders |
| Signal from one coil of a wasted-spark pair | 2 |
| Signal from a coil that fires one cylinder | 1 |

If the reading is exactly double or half the real speed, halve or double the number to match.

The other settings are optional:
```
SET 5 CAL COIL 4 2000 100 6500    # timeout (ms), minimum and maximum RPM
```

Set the maximum a little above your redline. preOBD ignores pulses that come closer together than half the shortest gap the maximum allows, so a realistic maximum rejects more noise. A speed above the maximum reads as an error.

---

## Wiring

Use an interrupt-capable pin, and connect the board's ground to the engine's.

| Board | From the tach wire to the pin | From the pin to ground |
|-------|-------------------------------|------------------------|
| 3.3V (Teensy, Feather, ESP32) | 22kΩ | 6.8kΩ, with a 3.3V zener across it |
| 5V (Mega) | 22kΩ | 10kΩ, with a 5.1V zener across it |

These values are calculated for a 12-14.5V signal and have not been tested in a car. Measure the voltage at the divider before you connect the board.

**Open-collector outputs** only pull the wire to ground. If you see no pulses, add a 4.7kΩ resistor from the tach wire to switched 12V.

---

## How it behaves

- The reading is averaged over two engine turns.
- The first reading comes at the second pulse: about 0.2 s of cranking on a 4-cylinder, up to 0.8 s on a single.
- After each pulse, more pulses are ignored for about a third of the time between sparks.
- A board reads one pulse RPM sensor at a time: `COIL_RPM` or `W_PHASE_RPM`, not both.

**Tested so far:** simulated pulses on the bench, for 1 to 12 cylinders from 300 to 7000 RPM. Not yet tested on a car.
