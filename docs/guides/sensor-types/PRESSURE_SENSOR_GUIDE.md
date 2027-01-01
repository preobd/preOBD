# Pressure Sensor Guide

**Complete guide to pressure sensor setup in preOBD**

---

## Overview

preOBD supports two types of pressure sensors:

1. **VDO Resistive Sensors** - VDO brand sensors with non-linear characteristics
2. **Linear Voltage Sensors** - Generic 0.5-4.5V output sensors

---

## Quick Start

### VDO 5-Bar Oil Pressure

```
SET A3 OIL_PRESSURE VDO_5BAR
SAVE
```

### VDO 2-Bar Boost Pressure

```
SET A4 BOOST_PRESSURE VDO_2BAR
SAVE
```

### Generic Linear Sensor

```
SET A5 BOOST_PRESSURE GENERIC_BOOST
SAVE
```

---

## Available Pressure Sensors

### VDO Sensors

| Sensor ID | Range | Common Uses |
|-----------|-------|-------------|
| `VDO_2BAR` | 0-2 bar (0-29 PSI) | Boost pressure |
| `VDO_3BAR` | 0-3 bar (0-44 PSI) | Oil pressure |
| `VDO_5BAR` | 0-5 bar (0-73 PSI) | Oil pressure, fuel pressure |
| `VDO_10BAR` | 0-10 bar (0-145 PSI) | Oil pressure |
| `VDO_16BAR` | 0-16 bar (0-232 PSI) | Hydraulic pressure |
| `VDO_25BAR` | 0-28 bar (0-406 PSI) | Gear oil pressure |
| `VDO_80PSI` | 0-80 PSI | US-market oil pressure (240-34Ω) |

With no pressure, the 2 to 28 bar senders all measure about 10Ω, so go by the range printed on the sender. Senders made for two gauges have half the resistance and their own entries: `VDO_5BAR_DUAL`, `VDO_10BAR_DUAL` and `VDO_25BAR_DUAL`.

**Characteristics:**
- Single-wire resistive sensors
- Non-linear resistance output
- Very accurate (±1% typical)
- Common in European vehicles

### Generic Linear Sensors

| Sensor ID | Range | Voltage | Reads |
|-----------|-------|---------|-------|
| `GENERIC_BOOST` | 0-5 bar | 0.5-4.5V | gauge |
| `GENERIC_PRESSURE_150PSI` (also AEM 30-2130-150) | 0-150 PSI | 0.5-4.5V | gauge |
| `MPX4250AP` | 20-250 kPa | 0.2-4.7V | absolute |
| `MPX5700AP` | 15-700 kPa | 0.2-4.7V | absolute |

**Characteristics:**
- Three-wire voltage output sensors
- Linear voltage-to-pressure relationship
- Industry standard pinout
- Available from many manufacturers

### Absolute and gauge pressure

A **gauge** sensor reads 0 with the engine off: it measures against the air around it. Every VDO, Smiths, Stewart-Warner and Jeep sender is gauge, and so are the generic and AEM transducers. An **absolute** sensor reads against a vacuum, so at rest it shows the air pressure (about 1 bar at sea level). The MPX sensors and the BME280 are absolute.

Each application has its own: `MAP_PRESSURE` and `BAROMETRIC_PRESSURE` are absolute, every other pressure application (boost, oil, fuel, ...) is gauge. When the sensor and the application differ, preOBD converts the reading once by adding or subtracting the barometric pressure. It takes that from a `BAROMETRIC_PRESSURE` input if you have one, otherwise it uses the standard 1.013 bar. So `SET A5 BOOST_PRESSURE MPX4250AP` reads 0.00 bar at rest and goes negative under vacuum, and the display, rules, logs and outputs all see that value.

If a `BAROMETRIC_PRESSURE` input stops reading, preOBD keeps using its last good reading. A custom `CAL LINEAR` takes the reference of the sensor it is set on.

---

## Wiring

### VDO Pressure Sensors (Single-Wire Resistive)

VDO pressure sensors are single-wire resistive sensors that ground through the sensor body when mounted to the engine block.

```
VDO Sensor:
  Signal wire → Analog pin (e.g., A3)
  Ground → Chassis ground (sensor body grounds through engine block)

Required: bias resistor from the analog pin to VCC (5V or 3.3V)
  VCC → 100Ω resistor → Analog pin
```

**Note:** VDO pressure sensors are low-resistance gauge senders (10–184Ω). Use a 100Ω bias resistor for best ADC resolution. See [BIAS_RESISTOR_GUIDE.md](../hardware/BIAS_RESISTOR_GUIDE.md) for full details. You can override per-sensor with the `SET <pin> CAL BIAS <ohms>` command.

### Generic 3-Wire Voltage Sensors

```
Generic Sensor:
  Pin 1 (Signal) → Analog pin
  Pin 2 (+5V)    → 5V supply
  Pin 3 (Ground) → GND

No external resistors needed!
```

**⚠️ Warning for 3.3V boards:** Many 0.5-4.5V sensors output up to 4.5V which can damage 3.3V boards (Teensy, Due, ESP32). Use a voltage divider or level shifter, or choose a 3.3V-compatible sensor.

**Using a divider on 3.3V boards:** If you wire a 5V sensor through a resistor divider (e.g. 2.2kΩ/3.3kΩ to scale 5V down to 3.3V), tell preOBD the ratio so the built-in calibration still works:

```
SET A5 BOOST_PRESSURE GENERIC_BOOST
SET A5 DIVIDER 0.6                   # V_at_pin / V_at_sensor = 3.3/(2.2+3.3)
SAVE
```

This is a per-input setting (`SET <pin> DIVIDER <ratio>`), so the same MPX4250 preset works on a Mega (no divider, ratio 1.0) and a Teensy (with divider) without recompiling. Default is 1.0.

**On an ESP32-S3, divide further.** Its analog inputs read high above about 2.6V and reach their maximum near 3V ([details](../hardware/BIAS_RESISTOR_GUIDE.md#esp32-s3-keep-the-pin-below-26v)). A 2.7kΩ/3.3kΩ divider (`SET <pin> DIVIDER 0.55`) puts a sensor's 4.5V at 2.5V.

---

## Configuration Examples

### Example 1: Oil Pressure with Alarm

```
SET A3 OIL_PRESSURE VDO_5BAR
RULE ADD A3 OUTSIDE 0.5 6
SAVE
```

The alarm triggers below 0.5 bar (low oil pressure warning) or above 6 bar.

### Example 2: Turbo Boost Pressure

```
SET A4 BOOST_PRESSURE VDO_2BAR
RULE ADD A4 OUTSIDE -1 1.5
SAVE
```

The alarm triggers if boost exceeds 1.5 bar (-1 means no low alarm).

### Example 3: Multiple Pressure Sensors

```
# Oil pressure
SET A3 OIL_PRESSURE VDO_5BAR

# Boost pressure
SET A4 BOOST_PRESSURE VDO_2BAR

# Fuel pressure
SET A5 FUEL_PRESSURE VDO_5BAR

SAVE
```

---

## Custom Calibration

### Adjust Bias Resistor

VDO pressure sensors use a 100Ω bias resistor by default. If you have a different resistor installed, override it per-channel to match:

```
SET A3 OIL_PRESSURE VDO_5BAR
SET A3 CAL BIAS 100
SAVE
```

### Custom Linear Pressure Sensor

For a linear 0.5-4.5V sensor with a different range:

```
SET A5 BOOST_PRESSURE GENERIC_BOOST
SET A5 CAL PRESSURE_LINEAR 0.5 4.5 0.0 3.0
SAVE
```

Parameters: `voltage_min voltage_max pressure_min pressure_max`

### Custom Polynomial Sensor

For VDO-style polynomial calibration with custom coefficients:

```
SET A3 OIL_PRESSURE VDO_5BAR
SET A3 CAL PRESSURE_POLY 1000 -0.3682 36.465 10.648
SAVE
```

Parameters: `bias_resistor poly_a poly_b poly_c`

See [ADVANCED_CALIBRATION_GUIDE.md](../configuration/ADVANCED_CALIBRATION_GUIDE.md) for more custom calibration options.

---

## Disconnect Detection

Linear pressure sensors report **NaN** when the ADC voltage falls more than ~0.05V outside the calibrated `voltage_min`/`voltage_max` window. A NaN reading is preOBD's signal that the sensor is disconnected, unpowered, or shorted — distinct from a real low/high reading at the rails.

For this to work reliably, a disconnected pin must rail rather than float to mid-scale. Built-in presets that ship with integrated signal conditioning (MPX4250, MPX5700, AEM 150 PSI, generic boost, generic 150 PSI) enable an internal pull-up automatically, unless the input has a divider (`SET <pin> DIVIDER`): through a divider the pull-up would skew every reading and hold a disconnected sensor at a believable mid-scale value, while the divider's lower resistor already pulls an open pin to 0 V, which reads NaN. So set `DIVIDER` whenever one is wired. Sensors with high output impedance (TPS, generic temp) leave it disabled to avoid skewing the reading.

**Custom calibrations (`SET <pin> CAL PRESSURE_LINEAR ...`) do not enable the internal pull-up.** Wire an external pull-down (e.g. 100kΩ from the analog pin to GND) if you want disconnect detection on a custom-calibrated linear sensor.

---

## Troubleshooting

### Sensor reads 0 or maximum constantly

**Check:**
1. Wiring connections - most common issue
2. Bias resistor installed between the analog pin and VCC (for VDO sensors)
3. Sensor has power (for 3-wire sensors)
4. Measure voltage at analog pin with multimeter

**Debug with serial:**
```
INFO A3
```
This shows the raw ADC value and calculated pressure. A reading of `NaN` indicates the ADC voltage is outside the calibrated window — typically a disconnected, unpowered, or shorted sensor (see [Disconnect Detection](#disconnect-detection)).

### Readings are unstable/noisy

**Solutions:**
1. Add 100nF capacitor at analog pin (signal to ground)
2. Add 100Ω series resistor before capacitor
3. Check ground connections
4. Route wires away from ignition components
5. Use shielded cable for long runs

### Readings are offset

**For VDO sensors:**
This is normal - VDO sensors have a non-zero resistance at 0 pressure. The polynomial calibration handles this correctly.

**For linear sensors:**
Check the voltage_min parameter matches your sensor's actual zero-pressure output (typically 0.5V).

### Wrong units displayed

```
SET A3 UNITS PSI
SAVE
```

Or use `BAR` or `KPA` as needed.

---

## Technical Details

### VDO Polynomial Equation

VDO resistive pressure sensors follow a polynomial resistance curve:

```
Resistance = A×P² + B×P + C

Where:
- P = Pressure in bar
- A, B, C = Polynomial coefficients (sensor-specific)
```

**VDO 5-bar coefficients:**
- A = -0.3682
- B = 36.465
- C = 10.648

**VDO 2-bar coefficients:**
- A = -3.1515
- B = 93.686
- C = 9.6307

### Linear Sensor Equation

Linear sensors follow a simple voltage-to-pressure relationship:

```
Pressure = (Voltage - V_min) × (P_max - P_min) / (V_max - V_min) + P_min

Where:
- V_min = Voltage at minimum pressure (typically 0.5V)
- V_max = Voltage at maximum pressure (typically 4.5V)
- P_min = Minimum pressure (typically 0)
- P_max = Maximum pressure (sensor range)
```

---

## See Also

- [SENSOR_SELECTION_GUIDE.md](SENSOR_SELECTION_GUIDE.md) - Complete sensor catalog
- [THERMISTOR_GUIDE.md](THERMISTOR_GUIDE.md) - Resistive temperature sensors (NTC, VDO senders)
- [ADVANCED_CALIBRATION_GUIDE.md](../configuration/ADVANCED_CALIBRATION_GUIDE.md) - Custom calibrations