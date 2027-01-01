# Bias Resistor Selection Guide

This guide covers bias resistor selection for resistive sensor inputs on DIY preOBD builds using discrete components on Arduino, Teensy, or any 3.3V/5V microcontroller platform.

---

## How the Circuit Works

Resistive sensors (temperature and pressure senders) are not powered sources — they are variable resistors. The voltage divider circuit converts the sensor's changing resistance into a voltage the ADC can read:

```
VCC (5V or 3.3V)
    │
    R_bias (fixed resistor you choose and install)
    │
    ├─────► ADC Input
    │
    R_sensor (variable — changes with temperature or pressure)
    │
   GND (the sender's body / ground terminal)
```

The voltage at the ADC input is:

```
V_ADC = VCC × (R_sensor / (R_sensor + R_bias))
```

The firmware inverts this to compute resistance from the ADC reading, then looks up the resistance in a calibration table.

**Key principle:** For best ADC resolution across the sensor's operating range, the bias resistor value should be in the same order of magnitude as the sensor's resistance at the temperatures/pressures you care about. Too high and you waste ADC range; too low and the signal is compressed near the rail.

---

## The Two Sensor Families

Extensive research across the major sender families used in classic and vintage vehicles reveals that resistive sensors fall cleanly into two resistance families. Your bias resistor choice depends entirely on which family your sensor belongs to.

### Family 1 — Low-Resistance Gauge Senders (2–330Ω)

These are mechanical gauge senders designed to drive a D'Arsonval or air-core gauge movement directly. They use a low-resistance wiper on a resistive element, and their resistance range tops out below ~330Ω in normal operating conditions.

**Validated sensors in this family:**

| Manufacturer | Type | Cold/Zero | Hot/Full | Notes |
|---|---|---|---|---|
| VDO SingleViu | Coolant temp (120°C range) | ~1,743Ω below range; **22Ω at 120°C** | — | High resistance only far outside operating range |
| VDO SingleViu | Coolant temp (150°C range) | — | ~10Ω | |
| VDO SingleViu | Oil pressure (0–5 bar) | 10Ω at 0 bar | 184Ω at 5 bar | |
| VDO SingleViu | Oil pressure (0–10 bar) | 10Ω at 0 bar | 184Ω at 10 bar | |
| VDO SingleViu | Fuel level | ~10Ω | ~180Ω | |
| Smiths | Coolant / oil temp | ~10–300Ω operating range | | Classic British vehicles |
| Stewart Warner | Temp / pressure senders | ~10–300Ω operating range | | Pre-EFI American vehicles |
| Pre-EFI Ford | Gauge temp sender | ~10–78Ω | | Pre-1980s classic Ford |
| Classic GM | Gauge temp sender (1967–1978) | ~46–350Ω | | Pre-EFI trucks and cars |
| Jeep CJ (AMC era, 1972–1986) | Coolant temp | 73Ω cold | 9Ω hot | |
| Jeep 4.0L | Oil pressure | 1Ω at 0 psi | 87Ω at 80 psi | Near-rail at zero pressure with 100Ω bias |
| Marine gauge senders | Various | ~10–300Ω | | |

**Recommended bias resistor: 100Ω**

> **Why not lower?** The geometric mean of VDO's operating resistance range is ~47–57Ω. However, 100Ω is preferred because it is a standard value, keeps the ADC voltage well within range at the cold end, and avoids rail-saturation risk on very-low-resistance senders like the Jeep 4.0L oil pressure sender (1Ω at zero pressure). 47Ω would give slightly better mid-range resolution but risks clipping.

> **Why not 470Ω or 1kΩ?** At 470Ω bias, the VDO coolant sender at 90°C (about 38Ω) produces only 30–40 ADC counts of swing across a 20°C span — noticeably degraded resolution. At 1kΩ the situation is worse. These values were studied and rejected.

**ADC utilization with 100Ω bias (5V reference, 12-bit ADC):**

| Condition | Sensor R | ADC counts |
|---|---|---|
| VDO coolant, 50°C | ~197Ω | ~2,720 |
| VDO coolant, 90°C | ~38Ω | ~1,130 |
| VDO coolant, 120°C | ~22Ω | ~740 |
| VDO pressure, 0 bar | 10Ω | ~370 |
| VDO pressure, 5 bar | 184Ω | ~2,650 |
| Jeep 4.0L oil, 0 psi | 1Ω | ~40 (near rail) |
| Jeep 4.0L oil, 80 psi | 87Ω | ~1,910 |

The Jeep 4.0L oil pressure sender at zero pressure (1Ω) comes close to the ADC rail. This is inherent to the sensor's design and not a problem with the bias resistor choice: it is still outside the firmware's 3-count `ADC_RAIL_MARGIN`, so it reads as 0 psi and not as a fault.

---

### Family 2 — High-Impedance NTC Thermistors (100Ω–10kΩ+)

These are negative-temperature-coefficient thermistors used in EFI systems as ECT (engine coolant temperature) and IAT sensors. They have much higher resistance at low temperatures and are not interchangeable with gauge senders. Their resistance at normal operating temperatures is in the hundreds to thousands of ohms.

**Validated sensors in this family:**

| Manufacturer / Application | Type | Cold end | Hot end | Notes |
|---|---|---|---|---|
| GM TBI/TPI (1979–1995) | ECT sensor | ~9,420Ω at 0°C | ~177Ω at high temp | Used in EFI retrofit builds |
| AC Delco (GM 1979+) | ECT / CLT | Same GM curve | | |
| Bosch NTC 2.5kΩ | Coolant temp | ~2,500–9,000Ω cold | ~100–300Ω hot | Common Euro EFI |
| Jeep XJ / Mopar 56027012 | Coolant temp gauge sender | ~7,700Ω at 0°C | 55Ω at 127°C | Misleadingly looks like a gauge sender but is high-impedance NTC |
| Jeep Renix CTS (1987–1990) | ECT (ECU sensor) | 25,000Ω at −18°C | 185Ω at 100°C | Renault-designed Jeep 4.0 EFI |
| Haltech / aftermarket EFI | CLT/IAT | Varies, typically GM-curve | | |

**Recommended bias resistor: 2.49kΩ** (use 2.4kΩ or 2.5kΩ standard values — 2.49kΩ is the E96 standard value and matches MegaSquirt calibration tables)

> **Why 2.49kΩ?** The operating resistance range for these sensors spans roughly 200Ω to 9,000Ω. The geometric mean of that range is ~1,300Ω. A 2.49kΩ bias resistor is close to optimal for the hot end (where resolution matters most) while still giving usable readings at cold-soak temperatures. It is also the standard value used by MegaSquirt.

> **Note on the Mopar 56027012:** This XJ-era Jeep sender (1984–2001) reads as a high-impedance NTC despite its externally similar appearance to a classic low-resistance sender. The part number spans the Renix and Chrysler-EFI era Jeep XJ. It belongs on the 2.49kΩ position — do not confuse it with older CJ-era AMC gauge senders.

**ADC utilization with 2.49kΩ bias (5V reference, 12-bit ADC):**

| Condition | Sensor R | ADC counts |
|---|---|---|
| GM ECT, 0°C | ~9,420Ω | ~3,240 |
| GM ECT, 20°C | ~3,500Ω | ~2,390 |
| GM ECT, 80°C | ~470Ω | ~650 |
| GM ECT, 120°C | ~177Ω | ~270 |
| Mopar 56027012, 0°C | ~7,700Ω | ~3,100 |
| Mopar 56027012, 80°C | ~222Ω | ~340 |
| Mopar 56027012, 120°C | ~64Ω | ~100 |

---

## Quick Reference

| Sensor type | Resistance range | Use this bias |
|---|---|---|
| VDO SingleViu temperature | 10–330Ω (operating) | **100Ω** |
| VDO SingleViu pressure | 10–184Ω | **100Ω** |
| Smiths / Stewart Warner | 10–300Ω | **100Ω** |
| Pre-EFI Ford gauge senders | 10–78Ω | **100Ω** |
| Pre-EFI GM gauge senders (pre-1979) | 46–350Ω | **100Ω** |
| Jeep CJ / AMC (1972–1986) | 9–73Ω | **100Ω** |
| Jeep 4.0L oil pressure | 1–87Ω | **100Ω** |
| Marine senders | 10–300Ω | **100Ω** |
| GM EFI ECT (1979+) | 177–9,420Ω | **2.49kΩ** |
| Bosch NTC 2.5kΩ | 100–9,000Ω | **2.49kΩ** |
| VDO temperature, curves 11 and 18 | 99Ω–115kΩ | **2.49kΩ** |
| Mopar 56027012 / Jeep XJ temp | 50–7,800Ω | **2.49kΩ** |
| Jeep Renix CTS | 185–25,000Ω | **2.49kΩ** |
| Haltech CLT/IAT (GM-curve) | 177–9,420Ω | **2.49kΩ** |

---

## Platform Differences: 5V vs. 3.3V

The bias resistor values above (100Ω and 2.49kΩ) are correct for both 5V and 3.3V platforms **when VCC is used as the ADC reference voltage.** The voltage divider ratio is what matters for resistance calculation, not the absolute voltage.

If you are using an internal bandgap reference (1.1V on AVR, 1.2V on Teensy 3.x), the math still works but your ADC range is compressed — using VCC as reference is generally preferred for these sensors.

**3.3V platform notes:**

On 3.3V systems (Teensy 4.x, STM32, RP2040, ESP32 at 3.3V), the full ADC counts are reached at 3.3V. The sender and bias resistor only divide that 3.3V, so the pin never goes above it. The ESP32-S3 can't read all the way up to it: see [ESP32-S3: Keep the Pin Below 2.6V](#esp32-s3-keep-the-pin-below-26v). The 12-bit ADC resolution on most 3.3V platforms (4096 counts) more than compensates for the lower Vref.

The only case where you would use a different bias resistor on 3.3V vs. 5V is if you were previously using a very high bias value (2.2kΩ or higher) tuned to an internal bandgap reference — that approach is not recommended.

**Summary:**

| Platform | Ref voltage | Low-resistance bias | High-impedance bias |
|---|---|---|---|
| Arduino Mega (5V) | 5V | 100Ω | 2.49kΩ |
| Arduino Uno (5V) | 5V | 100Ω | 2.49kΩ |
| Teensy 4.x (3.3V) | 3.3V | 100Ω | 2.49kΩ |
| ESP32 (3.3V) | 3.3V | 100Ω | 2.49kΩ |
| STM32 (3.3V) | 3.3V | 100Ω | 2.49kΩ |

### ESP32-S3: Keep the Pin Below 2.6V

The ESP32-S3's analog inputs are not accurate over the full 3.3V, and the firmware does not correct for it. Measured on one ESP32-S3-DevKitC-1 against a multimeter:

| Pin voltage | What the board reads |
|---|---|
| 0.3–2.6V | Within about 0.035V |
| 2.9V | About 0.13V too high |
| 3.1V and up | Maximum, the same as a disconnected sender |

A sender puts the pin above 2.6V when its resistance is more than about 3.7 times the bias resistor (370Ω with 100Ω, 9.2kΩ with 2.49kΩ). For a temperature sender that means cold: it reads colder than it is, and colder still it looks disconnected.

| Sender, with its recommended bias | Accurate |
|---|---|
| VDO 120°C | Above about 35°C |
| VDO 150°C | Above about 47°C (at 29°C it reads about 19°C) |
| VDO 200°C cylinder head | Above about 70°C |
| Smiths TT6811 (Mini, MG, Triumph) | Above about 40°C |
| GM EFI | Above about 0°C |
| Bosch NTC 2.5kΩ | Above about −10°C |
| Jeep Renix CTS | Above about 0°C |
| Jeep 4.0L gauge sender | Whole range (0–130°C) |
| VDO pressure and fuel level (up to 240Ω) | Whole range |

Normal running temperatures are not affected. If you need accurate cold readings from a VDO temperature sender, use another board, or a larger bias resistor and tell the firmware its value: `SET <pin> CAL BIAS <ohms>`. A larger resistor gives less resolution when hot.

A 5V sensor behind a divider has the same limit: see the [Pressure Sensor Guide](../sensor-types/PRESSURE_SENSOR_GUIDE.md).

---

## Sensors Outside the Two-Family Model

A small number of sensors do not fit either family and require special handling:

**Ford EFI ECT (1983–1995 Fox body and some EEC-IV vehicles):** Resistance range is approximately 2,800–58,750Ω. This is much higher impedance than the GM NTC family. Optimal bias would be ~10kΩ–47kΩ. These sensors are not supported by the standard two-bias-position design and have been explicitly excluded from the validated sensor set. If you are using preOBD to monitor a Fox body Ford with its factory EFI ECT sensor, you will need a custom bias resistor and a custom calibration table.

**Linear voltage output sensors (MAP, MAF, wideband O2):** These produce a 0–5V analog output and do not use a bias resistor at all. They connect directly to the ADC input. See the linear sensor documentation.

---

## Sharing a Sender with a Gauge or ECU

If the sender also drives a factory gauge or an ECU input, **do not add a bias resistor**. That circuit already supplies the sender's current. A second pull-up shifts both readings: the gauge or ECU reads wrong, and so does preOBD. Haltech gives the same advice for its own inputs when a sensor is shared with an OEM ECU.

Read the node voltage instead, through a divider if needed, and calibrate against known temperatures or pressures. Two cautions:
- Many older gauges run from a voltage stabilizer (for example 10V on a Volvo 240 or on British cars with Smiths gauges, 5V on AMC-era Jeeps). The node can sit well above 3.3V, so size the divider for the stabilizer's voltage, not the sensor's.
- Some stabilizers, and older Smiths/Jaguar oil-pressure senders, are bimetal switching types. The node then pulses on and off rather than holding a steady voltage. Averaging can recover a reading, but a resistive replacement sender is the reliable fix.

## Hardware Wiring

```
VCC (5V or 3.3V)
    │
   [R_bias]  ← install this resistor here
    │
    ├─────► Analog input pin (ADC)
    │
    Sensor wire from vehicle
    │
   Sender body → chassis GND
```

**Resistor specifications:**
- Tolerance: 1% metal film strongly recommended (5% acceptable for low-resolution platforms)
- Power rating: 1/4W is sufficient
- Temperature stability: Metal film preferred over carbon composition

The bias resistor should be installed as close to the ADC pin as practical. Add a 100nF ceramic decoupling capacitor from the ADC pin to GND to filter ignition noise — classic vehicle electrical systems are very noisy.

**Important:** Each built-in sensor assumes the bias value recommended above (100Ω or 2.49kΩ). If you install a different resistor, tell the firmware with `SET <pin> CAL BIAS <ohms>` — a mismatch causes a systematic error in every reading.

---

## Why Not 1kΩ?

Earlier versions of this guide recommended 1kΩ as a default "compromise" value. This was based on early analysis of VDO sensors before the full sensor landscape was validated.

1kΩ is a poor fit for gauge senders and isn't needed for NTCs:
- For low-resistance gauge senders (10–330Ω), it provides poor resolution: about 2–3 ADC counts per °C on a VDO temperature sender, against about 16 with 100Ω.
- For high-impedance NTC sensors (GM, Jeep, Bosch), 1kΩ does resolve the hot end better. Some ECUs use it (Haltech's analog inputs have a 1kΩ pull-up), and on a Bosch NTC M12 at 120°C it gives about twice the resolution of 2.49kΩ. But 2.49kΩ already gives about 4 counts per °C there, and it is far better at the cold end (intake air, cold starts).

Neither family needs it, so the built-in sensors don't assume it. If you wire one, tell the firmware with `SET <pin> CAL BIAS 1000`.

## Why Not 2.2kΩ?

2.2kΩ was the original "industry standard" value — it predates digital data acquisition and was optimized for powering analog gauge movements, where current draw and cold-end behavior were the primary concerns. It is not optimized for ADC resolution.

For high-impedance NTC sensors, 2.2kΩ provides similar (slightly worse) resolution to 2.49kΩ and is less compatible with MegaSquirt calibration tables. For low-resistance gauge senders, 2.2kΩ is a poor fit and significantly wastes ADC range.

