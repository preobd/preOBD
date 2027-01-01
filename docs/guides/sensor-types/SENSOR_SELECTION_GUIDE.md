# Sensor Selection Guide

**How to choose and configure sensors for preOBD**

**Have a sensor in your hand?** The [sensor lookup page](https://preobd.github.io/preOBD/sensors.html)
finds the name to pick from its part number, the car it came from, or its resistance.

---

## Quick Start

Each input is configured with an **application** (what you measure) and a
**sensor** (the hardware):

```
SET <pin> <application> <sensor>
```

```
SET 6 CHT MAX6675                         # Thermocouple CHT
SET A2 COOLANT_TEMP VDO_120C              # VDO coolant sender
SET A3 OIL_PRESSURE VDO_5BAR              # VDO oil pressure sender
SAVE
```

The sensor's calibration, conversion and display formatting are set up automatically.

### Browsing the library on the device

```
LIST SENSORS                    # categories and counts
LIST SENSORS THERMISTOR         # sensors in one category
LIST SENSORS TEMPERATURE        # every sensor that measures temperature
LIST APPLICATIONS               # every application
```

You can also set the sensor on its own, optionally naming its category:

```
SET A2 SENSOR VDO_120C
SET A2 SENSOR THERMISTOR VDO_120C
```

---

## Sensor Categories

| Category | Aliases | Contents |
|----------|---------|----------|
| `THERMOCOUPLE` | `TC` | K-type thermocouple amplifiers |
| `THERMISTOR` | `NTC` | Resistive temperature senders, NTC thermistors, linear temperature sensors |
| `PRESSURE` | - | Resistive senders and 0.5-4.5V linear / MAP sensors |
| `VOLTAGE` | - | Battery voltage |
| `FREQUENCY` | `RPM`, `SPEED` | Alternator RPM and hall-effect speed |
| `ENVIRONMENTAL` | - | BME280 (I2C) |
| `DIGITAL` | - | Float switches |
| `LEVEL` | - | Fuel level senders and throttle position |

`LIST SENSORS` also accepts a measurement type in place of a category:
`TEMPERATURE`, `PRESSURE`, `VOLTAGE`, `RPM`, `SPEED`, `HUMIDITY`, `ELEVATION`, `DIGITAL`.

---

## Sensor Catalog (by Category)

### Temperature Sensors - Thermocouples

| Sensor ID | Description | Range | Interface |
|-----------|-------------|-------|-----------|
| `MAX6675` | K-Type thermocouple (MAX6675 amplifier) | 0-1024°C | SPI |
| `MAX31855` | K-Type thermocouple (MAX31855 amplifier) | -200 to 1350°C | SPI |

**Best for:** CHT (Cylinder Head Temperature), EGT (Exhaust Gas Temperature)

**Wiring:**
```
MAX6675/MAX31855 VCC → 5V (or 3.3V)
MAX6675/MAX31855 GND → GND
MAX6675/MAX31855 SCK → SPI clock, shared (Teensy 13, Mega 52)
MAX6675/MAX31855 SO  → SPI MISO, shared (Teensy 12, Mega 50)
MAX6675/MAX31855 CS  → Your configured pin (unique per sensor)
```

See [THERMOCOUPLE_GUIDE.md](THERMOCOUPLE_GUIDE.md) for detailed setup.

### Temperature Sensors - VDO Thermistors

| Sensor ID | VDO part | Range |
|-----------|----------|-------|
| `VDO_120C` | Curves 1, 9 and 13. Usually coolant | 0 to 150°C (sender rated to 120°C) |
| `VDO_150C` | Curves 2 and 4. Usually oil | 0 to 180°C (sender rated to 150°C) |
| `VDO_200C` | Curve 12. Cylinder temperature | 10 to 250°C (sender rated to 200°C); shows a fault below about 10°C |
| `VDO_TEMP_CURVE_6` | 323-804-015-005 | 0 to 150°C (sender rated to 120°C) |
| `VDO_TEMP_CURVE_11` | 323-805-039-001. Needs a 2.49kΩ bias resistor | 5 to 130°C |
| `VDO_TEMP_CURVE_15` | 323-805-042-001 | 0 to 140°C |
| `VDO_TEMP_CURVE_18` | 323-805-034-002. Needs a 2.49kΩ bias resistor | 0 to 150°C (sender rated to 130°C) |
| `VDO_120C_DUAL` | 325-801 and 325-805 dual-station senders, made for two gauges | 0 to 150°C (sender rated to 120°C) |

VDO prints a curve number for each part. Thread and connector don't matter: senders on the same curve use the same sensor name.

**Best for:** Coolant temperature, oil temperature, transfer case temperature

**Wiring:**
```
VDO Sensor Signal wire → Analog pin
VDO Sensor Ground → Chassis ground (sensor body grounds through engine block)
Add bias resistor: VCC → 100Ω resistor → Analog pin
```

See [THERMISTOR_GUIDE.md](THERMISTOR_GUIDE.md) for detailed setup.

### Temperature Sensors - Jeep/AMC

| Sensor ID | Description | Range | Era | Bias Position |
|-----------|-------------|-------|-----|---------------|
| `JEEP_4_0_TEMP_GAUGE` | XJ Cherokee 4.0L coolant gauge sender (Mopar 56027012) | 0–130°C | 1984–1996 | **2.49kΩ** |
| `JEEP_RENIX_CTS` | XJ Cherokee 4.0L Renix ECU coolant temp sensor | -40–130°C | 1987–1990 | **2.49kΩ** |
| `JEEP_CJ_TEMP_GAUGE` | Jeep CJ coolant gauge sender (Crown J3177594) | 49–127°C (approx) | 1972–1986 | 100Ω |

**Important — XJ vs CJ distinction:**
- The XJ 4.0L gauge sender (56027012, about 50–7800Ω) is **not** the same family as the CJ-era sender (9–73Ω). They require different bias positions.
- `JEEP_CJ_TEMP_GAUGE` temperature calibration is community-derived (AMC FSM documents gauge positions, not R-vs-T). Accuracy ±5°C.
- `JEEP_4_0_TEMP_GAUGE` follows the 1993 service manual, which gives three points (38, 104 and 127°C). Readings below 38°C are an estimate.

**Bias:**
```
JEEP_4_0_TEMP_GAUGE / JEEP_RENIX_CTS: use 2.2kΩ–2.49kΩ bias resistor
JEEP_CJ_TEMP_GAUGE: use 100Ω bias resistor (or preOBD PCB 100Ω position)
```

### Temperature Sensors - Generic NTC Thermistors

| Sensor ID | Description | Notes |
|-----------|-------------|-------|
| `GENERIC_NTC` | Generic NTC | Set your values with `SET <pin> CAL BETA` or `SET <pin> CAL STEINHART`, whichever your datasheet gives. Until you do, it reads as a common 10 kΩ sensor (beta 3950) with a 10 kΩ bias resistor |

**Best for:** Custom NTC thermistors, non-VDO sensors

**Example with custom Steinhart-Hart coefficients:**
```
SET A2 COOLANT_TEMP GENERIC_NTC
SET A2 CAL STEINHART 2490 1.129e-3 2.341e-4 8.775e-8
```

See [ADVANCED_CALIBRATION_GUIDE.md](../configuration/ADVANCED_CALIBRATION_GUIDE.md) for custom calibration.

### Pressure Sensors

| Sensor ID | Description | Range |
|-----------|-------------|-------|
| `VDO_2BAR` | VDO 0-2 bar pressure sender | 0-29 PSI |
| `VDO_3BAR` | VDO 0-3 bar pressure sender | 0-44 PSI |
| `VDO_5BAR` | VDO 0-5 bar pressure sender | 0-73 PSI |
| `VDO_10BAR` | VDO 0-10 bar pressure sender | 0-145 PSI |
| `VDO_16BAR` | VDO 0-16 bar pressure sender | 0-232 PSI |
| `VDO_25BAR` | VDO 0-25 and 0-28 bar pressure senders | 0-435 PSI |
| `VDO_80PSI` | VDO US oil pressure sender (240-34Ω) | 0-80 PSI |
| `VDO_5BAR_DUAL`, `VDO_10BAR_DUAL`, `VDO_25BAR_DUAL` | VDO dual-station senders (362-081), made for two gauges. The 25 bar one covers 28 bar too | 0-73, 0-145, 0-435 PSI |
| `SW_PRESSURE_15PSI`, `SW_PRESSURE_100PSI`, `SW_PRESSURE_150PSI` | Stewart-Warner senders (240-33.5Ω). For 80 PSI use `SW_OIL_PRESSURE` | 0-15, 0-100, 0-150 PSI |
| `GENERIC_BOOST` | Generic 0.5-4.5V boost sensor | 0-5 bar |
| `GENERIC_PRESSURE_150PSI` | Any 0.5-4.5V, 0-150 PSI sensor, such as the AEM 30-2130-150 | 0-150 PSI |
| `MPX4250AP` | Freescale MAP sensor | 20-250 kPa |
| `MPX5700AP` | Freescale MAP sensor | 15-700 kPa |
| `JEEP_4_0_OIL_GAUGE` | XJ Cherokee 4.0L oil pressure sender (rises with pressure) | 0–80 PSI |
| `JEEP_CJ_OIL_THIN` | Jeep CJ oil pressure sender, 1" thin gauge (Crown #3212004) | 0–80 PSI |
| `JEEP_CJ_OIL_DEEP` | Jeep CJ oil pressure sender, 2" deep gauge (1976–~1982) | 0–80 PSI |

**Best for:** Oil pressure, boost pressure, fuel pressure

**Jeep oil sender selection:**
- **XJ Cherokee 4.0L:** use `JEEP_4_0_OIL_GAUGE` (1Ω at rest, 87Ω at 80 PSI, 100Ω bias). The figures are from the 1993 service manual. Vehicles up to 1991 have a different sender (53005218) that we have no figures for: check it against a mechanical gauge before you rely on it
- **Jeep CJ with 1" thin gauge (~1982–1986):** use `JEEP_CJ_OIL_THIN` (9–70Ω, 100Ω bias)
- **Jeep CJ with 2" deep gauge (1976–~1982):** use `JEEP_CJ_OIL_DEEP` (33–240Ω, 100Ω bias)

**VDO Pressure Wiring:**
```
VDO Sensor Signal wire → Analog pin
VDO Sensor Ground → Chassis ground (sensor body)
Add bias resistor: VCC → 100Ω resistor → Analog pin
```

See [PRESSURE_SENSOR_GUIDE.md](PRESSURE_SENSOR_GUIDE.md) for detailed setup.

### Fluid Level Sensors

| Sensor ID | Description | Range | Bias Position |
|-----------|-------------|-------|---------------|
| `VDO_FUEL_LEVEL_180` | VDO 3–180Ω (European, ascending) | 0–100% | 100Ω |
| `VDO_FUEL_LEVEL_240` | VDO 240–34Ω (European, descending) | 0–100% | 100Ω |
| `VDO_FUEL_LEVEL_75` | VDO 75–3Ω (tubular, descending) | 0–100% | 100Ω |
| `VDO_FUEL_LEVEL_90` | VDO 0–90Ω (US standard, ascending) | 0–100% | 100Ω |
| `SW_FUEL_LEVEL_240` | Stewart-Warner 240–33Ω (US, descending) | 0–100% | 100Ω |
| `SW_FORD_FUEL_LEVEL` | Ford/Chrysler 73–10Ω (US, descending) | 0–100% | 100Ω |
| `JEEP_CJ_FUEL_LEVEL` | Jeep CJ fuel tank sender (1972–1986) | 0–100% | **100Ω** |

**Application:** `FUEL_LEVEL`

**Jeep CJ fuel sender notes:**
- Resistance range 10–73Ω (Full→Empty) — use 100Ω bias position on preOBD PCB
- Calibration based on 3 AMC FSM data points (Empty/Half/Full); quarter-tank values are linearly interpolated. Accuracy sufficient for gauge use.

**Wiring:**
```
Sender signal wire → Analog pin
Sender body / ground wire → Chassis ground
Bias resistor → see Bias Position column above
```

### Voltage Sensors

| Sensor ID | Description | Notes |
|-----------|-------------|-------|
| `VOLTAGE_DIVIDER` | Standard 12V battery monitoring | Assumes the standard divider below |

**Wiring:**
```
Battery + → 100kΩ → Junction → Analog pin
Junction → Lower resistor → GND
  - 22kΩ for 3.3V boards (Teensy)
  - 6.8kΩ for 5V boards (Arduino)
```

**Note:** The firmware assumes these resistor values; see the [Voltage Sensor Guide](VOLTAGE_SENSOR_GUIDE.md) for other values.

### RPM Sensors

| Sensor ID | Description | Notes |
|-----------|-------------|-------|
| `W_PHASE_RPM` | W-phase alternator RPM | Requires voltage protection circuit |
| `COIL_RPM` | Engine RPM from a 12V tach output | Requires voltage protection circuit; see [COIL_RPM_GUIDE.md](COIL_RPM_GUIDE.md) |
| `HALL_SPEED` | Hall-effect vehicle speed sensor | See [HALL_SPEED_GUIDE.md](HALL_SPEED_GUIDE.md) |

**⚠️ CRITICAL:** See [W_PHASE_RPM_GUIDE.md](W_PHASE_RPM_GUIDE.md) for required voltage protection. 3.3V boards require zener protection!

### Environmental Sensors (BME280)

| Sensor ID | Description |
|-----------|-------------|
| `BME280_TEMP` | Ambient temperature |
| `BME280_PRESSURE` | Barometric pressure |
| `BME280_HUMIDITY` | Relative humidity |
| `BME280_ELEVATION` | Altitude estimation |

**Wiring:**
```
BME280 VCC → 3.3V
BME280 GND → GND
BME280 SDA → SDA pin
BME280 SCL → SCL pin
```

See [BME280_GUIDE.md](BME280_GUIDE.md) for detailed setup.

### Digital Sensors

| Sensor ID | Description |
|-----------|-------------|
| `FLOAT_SWITCH_NO` | Float switch, normally open: closes on low level (default) |
| `FLOAT_SWITCH_NC` | Float switch, normally closed: opens on low level (fail-safe) |

See the [Digital Sensor Guide](DIGITAL_SENSOR_GUIDE.md) for choosing between them.

---

## Accuracy

Most sensors follow the maker's own figures. These are approximate, because fewer or less certain figures are published:

| Sensor | How close |
|--------|-----------|
| `SMITHS_GTR104_TEMP` | Matches three points measured by owners; 2-3°C between them |
| `SMITHS_TT4201_TEMP` | From six points, 30-110°C |
| `ACDELCO_TEMP_PRE79`, `ACDELCO_TEMP_POST79` | About ±8°C, from owners' measurements |
| `JEEP_CJ_TEMP_GAUGE` | About ±5°C |
| `SMITHS_OIL_PRESSURE_BP`, `SW_OIL_PRESSURE`, `SW_PRESSURE_15PSI`, `SW_PRESSURE_100PSI`, `SW_PRESSURE_150PSI` | About ±10% of full scale: only the two ends are published, with a straight line between |
| `SW_FUEL_LEVEL_240`, `SW_FORD_FUEL_LEVEL` | About ±10% of a tank, for the same reason |

---

## Application Types

Each input needs both an **application** (what you're measuring) and a **sensor** (the hardware). The warmup is how long after start-up its alarm waits before it can trigger (see the [Alarm System Guide](../configuration/ALARM_SYSTEM_GUIDE.md)).

| Application | Description | Warmup | Default Sensor |
|-------------|-------------|--------|----------------|
| `CHT` | Cylinder Head Temperature | 30s | `MAX31855` |
| `EGT` | Exhaust Gas Temperature | 20s | `MAX31855` |
| `COOLANT_TEMP` | Engine Coolant Temperature | 60s | `VDO_120C` |
| `OIL_TEMP` | Engine Oil Temperature | 60s | `VDO_150C` |
| `TCASE_TEMP` | Transfer Case Fluid Temperature | 60s | `VDO_120C` |
| `AMBIENT_TEMP` | Ambient Air Temperature | 0s | `BME280_TEMP` |
| `OIL_PRESSURE` | Engine Oil Pressure | 5s | `VDO_5BAR` |
| `BOOST_PRESSURE` | Boost Pressure | 1s | `VDO_2BAR` |
| `FUEL_PRESSURE` | Fuel Pressure | 2s | — |
| `BAROMETRIC_PRESSURE` | Barometric Pressure | 0s | `BME280_PRESSURE` |
| `PRIMARY_BATTERY` | Primary Battery Voltage | 0s | `VOLTAGE_DIVIDER` |
| `AUXILIARY_BATTERY` | Auxiliary Battery Voltage | 0s | `VOLTAGE_DIVIDER` |
| `COOLANT_LEVEL` | Engine Coolant Level | 5s | `FLOAT_SWITCH_NO` |
| `HUMIDITY` | Relative Humidity | 0s | `BME280_HUMIDITY` |
| `ELEVATION` | Elevation | 0s | `BME280_ELEVATION` |
| `ENGINE_RPM` | Engine RPM | 2s | `W_PHASE_RPM` |
| `HYDRAULIC_PRESSURE` | Hydraulic Pressure | 2s | `VDO_10BAR` |
| `BRAKE_PRESSURE` | Brake Pressure | 1s | `VDO_10BAR` |
| `FUEL_LEVEL` | Fuel Tank Level | 2s | `VDO_FUEL_LEVEL_180` |
| `VEHICLE_SPEED` | Vehicle Speed | 0s | `HALL_SPEED` |
| `TRANS_TEMP` | Transmission Fluid Temperature | 60s | `VDO_150C` |
| `INTAKE_AIR_TEMP` | Intake Air Temperature | 10s | `VDO_120C` |
| `MAP_PRESSURE` | Manifold Absolute Pressure | 1s | `MPX4250AP` |
| `THROTTLE_POSITION` | Throttle Position | 0s | `GENERIC_TPS` |
| `DIFF_TEMP` | Differential Fluid Temperature | 60s | `VDO_150C` |
| `GEAR_OIL_TEMP` | Gearbox Fluid Temperature | 60s | `VDO_150C` |
| `OIL_LEVEL` | Engine Oil Level | 10s | `FLOAT_SWITCH_NO` |
| `INTERCOOLER_TEMP` | Intercooler Temperature | 10s | `GENERIC_TEMP_LINEAR` |

`LIST APPLICATIONS` prints the same list on the device.

---

## Complete Configuration Example

```
# Thermocouple for CHT
SET 6 CHT MAX6675

# VDO sensors for coolant, oil temp, oil pressure
SET A2 COOLANT_TEMP VDO_120C
SET A0 OIL_TEMP VDO_150C
SET A3 OIL_PRESSURE VDO_5BAR

# Battery voltage
SET A8 PRIMARY_BATTERY VOLTAGE_DIVIDER

# Engine RPM from alternator
SET 5 ENGINE_RPM W_PHASE_RPM

# Set alarms
RULE ADD 6 OUTSIDE 50 260
RULE ADD A2 OUTSIDE 60 105
RULE ADD A0 OUTSIDE 60 130
RULE ADD A3 OUTSIDE 0.5 6

# Save to EEPROM
SAVE
```

---

## Common Questions

**Q: Can I use multiple of the same sensor type?**
A: Yes! Each input is independent. You can have several `VDO_120C` sensors on different pins.

**Q: What's the difference between TABLE and STEINHART?**
A: Same physical sensor, different math. Lookup is more accurate (±0.5°C), Steinhart is faster (±1°C).

**Q: Do I need to specify the bias resistor value?**
A: For most presets, no — each preset has its correct default baked in. **VDO and other
low-impedance gauge senders default to 100Ω**; **high-impedance NTC sensors (Jeep XJ temp,
Renix CTS) default to 2.49kΩ**. These defaults match the required PCB bias position and take
effect automatically when you assign the sensor — no `SET <pin> CAL BIAS` command needed unless
you've wired a non-standard value. See [BIAS_RESISTOR_GUIDE.md](../hardware/BIAS_RESISTOR_GUIDE.md).

**Q: What if I used a different bias resistor?**
A: Use `SET <pin> CAL BIAS <ohms>` command. Example: `SET A0 CAL BIAS 2200`

**Q: How do I see what sensors are available?**
A: Use `LIST SENSORS` command.

**Q: How do I see what applications are available?**
A: Use `LIST APPLICATIONS` command.

## Complete Sensor List

Every sensor in the firmware library, by category (`LIST SENSORS <category>` shows the names on the device):

**THERMOCOUPLE**

| Sensor | Name | Description |
|---|---|---|
| `MAX6675` | K-Type Thermocouple (MAX6675) | 0 to 1024°C |
| `MAX31855` | K-Type Thermocouple (MAX31855) | -200 to 1350°C |

**THERMISTOR**

| Sensor | Name | Description |
|---|---|---|
| `VDO_200C` | VDO 200C | Cylinder temperature sender. 10 to 250°C |
| `VDO_TEMP_CURVE_6` | VDO 120C, curve 6 | Temperature sender. 0 to 150°C |
| `VDO_TEMP_CURVE_11` | VDO 130C, curve 11 | Temperature sender. 5 to 130°C. Needs 2.49kΩ resistor |
| `VDO_TEMP_CURVE_15` | VDO 140C, curve 15 | Temperature sender. 0 to 140°C |
| `VDO_TEMP_CURVE_18` | VDO 130C, curve 18 | Temperature sender. 0 to 150°C. Needs 2.49kΩ resistor |
| `VDO_120C_DUAL` | VDO 120C, dual-station | Temperature sender made for two gauges. 0 to 150°C |
| `VDO_120C` | VDO 120C | Temperature sender, usually coolant. 0 to 150°C |
| `VDO_150C` | VDO 150C | Temperature sender, usually oil. 0 to 180°C |
| `GENERIC_NTC` | Generic NTC | Enter your own Beta or Steinhart-Hart values |
| `SMITHS_TT6811_TEMP` | Smiths TT6811 Coolant Temp | Mini, MG, Triumph, Austin-Healey. 2.5 to 120°C |
| `SMITHS_TT4201_TEMP` | Smiths TT4201 Coolant Temp | Jaguar E-Type. 30 to 110°C |
| `SMITHS_GTR104_TEMP` | Smiths GTR104 Coolant Temp | Generic British gauge sender. 20 to 100°C, approximate |
| `ACDELCO_TEMP_PRE79` | AC Delco GM Coolant Temp Sender, pre-1979 | 1967-1978 trucks. 40 to 120°C, approximate |
| `ACDELCO_TEMP_POST79` | AC Delco GM Coolant Temp Sender, 1979+ | 1979-1990 trucks. 20 to 120°C, approximate. Needs 2.49kΩ resistor |
| `BOSCH_NTC_2K5` | Bosch NTC 2.5kΩ Temp Sensor | Coolant or intake air. Volvo, VW, Audi, BMW. -40 to 130°C. Needs 2.49kΩ resistor |
| `JEEP_4_0_TEMP_GAUGE` | Jeep 4.0L Coolant Temp Sender (Gauge) | Cherokee XJ, 1984-1996. 0 to 130°C. Needs 2.49kΩ resistor |
| `JEEP_RENIX_CTS` | Jeep Renix ECU Coolant Temp Sensor | Cherokee XJ 4.0L, 1987-1990. -40 to 130°C. Needs 2.49kΩ resistor |
| `JEEP_CJ_TEMP_GAUGE` | Jeep CJ Coolant Temp Sender | For the dash gauge. 1972-1986. 49 to 127°C, approximate |
| `GENERIC_TEMP_LINEAR` | 0.5-4.5V linear (-40 to 150°C) | Temperature sensor with a standard voltage output |

**PRESSURE**

| Sensor | Name | Description |
|---|---|---|
| `GENERIC_BOOST` | 0.5-4.5V linear (0-5 bar) | Standard 3-wire sensor. Can't read vacuum |
| `GENERIC_PRESSURE_150PSI` | 0.5-4.5V linear (0-150 PSI) | Standard 3-wire sensor, 10 bar. Includes AEM 30-2130-150 |
| `MPX4250AP` | Freescale/NXP MPX4250AP | 20 to 250 kPa absolute |
| `MPX5700AP` | Freescale/NXP MPX5700AP | 15 to 700 kPa absolute |
| `VDO_2BAR` | VDO 2 Bar | Pressure sender, 10-184Ω |
| `VDO_5BAR` | VDO 5 Bar | Pressure sender, 10-184Ω |
| `VDO_10BAR` | VDO 10 Bar | Pressure sender, 10-184Ω |
| `VDO_25BAR` | VDO 25/28 Bar | Pressure sender, often gear oil, 10-201Ω |
| `VDO_3BAR` | VDO 3 Bar | Pressure sender, 10-184Ω |
| `VDO_16BAR` | VDO 16 Bar | Pressure sender, 10-184Ω |
| `VDO_5BAR_DUAL` | VDO 5 Bar, dual-station | Pressure sender made for two gauges, 5-92Ω |
| `VDO_10BAR_DUAL` | VDO 10 Bar, dual-station | Pressure sender made for two gauges, 5-92Ω |
| `VDO_25BAR_DUAL` | VDO 25/28 Bar, dual-station | Pressure sender made for two gauges, 5-100Ω |
| `VDO_80PSI` | VDO 80 PSI | US oil pressure sender, 240-34Ω |
| `SMITHS_OIL_PRESSURE_BP` | Smiths Oil Pressure Sender | For BP and ACP gauges. MG, Triumph. 0 to 80 PSI, approximate |
| `SW_OIL_PRESSURE` | Stewart-Warner Oil Pressure Sender | 0 to 80 PSI, 240-33.5Ω, approximate |
| `SW_PRESSURE_15PSI` | Stewart-Warner 15 PSI Pressure Sender | 240-33.5Ω, approximate |
| `SW_PRESSURE_100PSI` | Stewart-Warner 100 PSI Pressure Sender | 240-33.5Ω, approximate |
| `SW_PRESSURE_150PSI` | Stewart-Warner 150 PSI Pressure Sender | 240-33.5Ω, approximate |
| `JEEP_4_0_OIL_GAUGE` | Jeep 4.0L Oil Pressure Sender | For the dash gauge. Cherokee XJ, 1993 manual; not confirmed for 1984-1991. 0 to 80 PSI |
| `JEEP_CJ_OIL_THIN` | Jeep CJ Oil Pressure Sender, 1" Gauge | Thin gauge, about 1982-1986. 0 to 80 PSI |
| `JEEP_CJ_OIL_DEEP` | Jeep CJ Oil Pressure Sender, 2" Gauge | Deep gauge, 1976 to about 1982. 0 to 80 PSI |

**VOLTAGE**

| Sensor | Name | Description |
|---|---|---|
| `VOLTAGE_DIVIDER` | Battery Voltage | Measured through a 12V divider |

**FREQUENCY**

| Sensor | Name | Description |
|---|---|---|
| `W_PHASE_RPM` | W-phase alternator RPM | From the alternator's W terminal |
| `COIL_RPM` | Tach output / ignition coil RPM | From ignition pulses |
| `HALL_SPEED` | Hall Effect Speed Sensor | 3-wire vehicle speed sensor |

**ENVIRONMENTAL**

| Sensor | Name | Description |
|---|---|---|
| `BME280_TEMP` | BME280 Temperature | Air temperature, I2C |
| `BME280_PRESSURE` | BME280 Barometric Pressure | Absolute air pressure, I2C |
| `BME280_HUMIDITY` | BME280 Relative Humidity | Air humidity, I2C |
| `BME280_ELEVATION` | BME280 Altitude | Worked out from air pressure, I2C |

**DIGITAL**

| Sensor | Name | Description |
|---|---|---|
| `FLOAT_SWITCH_NO` | Float Switch, NO | Normally open: closes on low level |
| `FLOAT_SWITCH_NC` | Float Switch, NC | Normally closed: opens on low level |

**LEVEL**

| Sensor | Name | Description |
|---|---|---|
| `GENERIC_TPS` | 0.5-4.5V linear (throttle) | Throttle position, 0 to 100% |
| `VDO_FUEL_LEVEL_180` | VDO Fuel Level 3-180Ω | European. Resistance rises as the tank fills |
| `VDO_FUEL_LEVEL_240` | VDO Fuel Level 240-34Ω | European. Resistance falls as the tank fills |
| `VDO_FUEL_LEVEL_75` | VDO Fuel Level 75-3Ω | Tubular sender. Resistance falls as the tank fills |
| `VDO_FUEL_LEVEL_90` | VDO Fuel Level 0-90Ω | US standard. Resistance rises as the tank fills |
| `SW_FUEL_LEVEL_240` | Stewart-Warner Fuel Level 240-33Ω | US. Resistance falls as the tank fills. Approximate |
| `SW_FORD_FUEL_LEVEL` | Ford/Chrysler Fuel Level 73-10Ω | US, 1960s-1980s. Resistance falls as the tank fills. Approximate |
| `JEEP_CJ_FUEL_LEVEL` | Jeep CJ Fuel Level 73-10Ω | 1972-1986. Resistance falls as the tank fills |

CAN-imported inputs use `CAN_IMPORT` automatically (see the [CAN Sensor Import Guide](CAN_SENSOR_IMPORT_GUIDE.md)).

---

## See Also

- [THERMOCOUPLE_GUIDE.md](THERMOCOUPLE_GUIDE.md) - MAX6675/MAX31855 setup
- [THERMISTOR_GUIDE.md](THERMISTOR_GUIDE.md) - Resistive temperature sensors (NTC, VDO senders)
- [PRESSURE_SENSOR_GUIDE.md](PRESSURE_SENSOR_GUIDE.md) - Pressure sensor setup
- [W_PHASE_RPM_GUIDE.md](W_PHASE_RPM_GUIDE.md) - RPM from alternator
- [COIL_RPM_GUIDE.md](COIL_RPM_GUIDE.md) - RPM from a tach output
- [BME280_GUIDE.md](BME280_GUIDE.md) - Environmental sensor
- [ADVANCED_CALIBRATION_GUIDE.md](../configuration/ADVANCED_CALIBRATION_GUIDE.md) - Custom calibrations

