# Serial Commands Reference

**Complete reference for preOBD serial configuration commands**

---

## Overview

preOBD is configured via serial commands at 115200 baud using an interactive command-line interface.

Any serial monitor works for typing commands. The board reads one line at a
time: Backspace works, but there is no command history, cursor editing or
name completion, so type each command name in full. For editing and history,
use a tool that edits the line on your computer and sends it on Enter: the
Arduino IDE or VS Code serial monitor, PuTTY with *Local line editing* on, or
`socat READLINE,history=$HOME/.preobd_history /dev/cu.usbmodemXXXX,b115200,raw,echo=0`
(the board echoes what it receives, so the line appears twice).

USB, a second console port and the app over Bluetooth can all send commands
at once: each has its own line, so they never mix.

Commands are case-insensitive. Pin names can be `A0`, `a0`, `6`, etc.
`HELP` lists the help pages, and `HELP <category>` (for example `HELP SET`)
shows one.

### Quick Connection Guide

**macOS/Linux (terminal emulator):**
```bash
screen /dev/tty.usbmodem* 115200   # macOS
screen /dev/ttyACM0 115200         # Linux
# Exit: Ctrl+A then K then Y
```

**Windows (terminal emulator):**
- Use PuTTY, Tera Term, or similar terminal emulator
- Set to Serial, 115200 baud, with VT100 emulation

**Serial monitor:**
```bash
pio device monitor                  # PlatformIO
# Or use Arduino IDE Serial Monitor
```

---

## Quick Start

```
CONFIG                           # Enter configuration mode
SET 6 CHT MAX6675               # Configure CHT with thermocouple
SET A2 COOLANT_TEMP VDO_120C_TABLE  # Configure coolant sensor
SET A3 OIL_PRESSURE VDO_5BAR_CURVE    # Configure oil pressure
SAVE                             # Save to EEPROM
RUN                              # Start monitoring
```

---

## Command Syntax Patterns

preOBD commands follow consistent patterns based on what you're configuring:

### Discovery Commands
Pattern: `LIST <type>`

```
LIST INPUTS              # Show all configured inputs
LIST APPLICATIONS        # Show available application presets
LIST SENSORS             # Show sensor categories
LIST SENSORS <category>  # Show sensors in category (e.g., THERMISTOR)
LIST SENSORS TEMPERATURE # Show all temperature sensors
LIST TRANSPORTS          # Show available transports
```

**JSON catalog export** (Teensy 3.x/4.x and ESP32 only):

```
LIST APPLICATIONS JSON         # Export application catalog as JSON
LIST SENSORS JSON              # Export full sensor catalog as JSON
LIST SENSORS <category> JSON   # Export sensors in one category as JSON
OUTPUT LIST JSON               # Export the outputs you added as JSON
LIST UNITS JSON                # Export units registry as JSON
LIST CATEGORIES JSON           # Export sensor categories as JSON
LIST PIDS JSON                 # Export standard OBD-II PID table as JSON (with the application SET CAN gives each)
LIST MEASUREMENT_TYPES JSON    # Export measurement type enum as JSON
LIST CALIBRATION_TYPES JSON    # Export calibration type enum as JSON
SYSTEM DUMP REGISTRY JSON      # Export all catalogs in one JSON object
```

These commands export the firmware's compile-time registries for use by external tooling (e.g., a web UI populating dropdowns). This is distinct from `SYSTEM DUMP JSON`, which exports the user's active configuration.

### Configuration Commands
Pattern: `SET <pin> <field> <value>`

```
SET A0 CHT MAX6675                       # Combined syntax (recommended)
SET A0 APPLICATION CHT                   # Set application type
SET A0 SENSOR THERMISTOR VDO_120C_TABLE # Two-layer: category + preset
SET A0 SENSOR VDO_120C_TABLE            # Direct sensor name
RULE ADD A0 OUTSIDE 50 260              # Add an alarm Rule (both-sided band, °C)
```

### Control Commands
Pattern: `SET <pin> INPUT <ENABLE|DISABLE>` / `CLEAR <pin>`

```
SET A0 INPUT ENABLE            # Enable input reading
SET A0 INPUT DISABLE           # Disable input (keeps config)
CLEAR A0             # Remove input configuration
CLEAR A0 SAVE        # Remove it and persist to EEPROM in one command
```

`CLEAR` changes RAM only until you `SAVE`. A trailing `SAVE` (also accepted
after `CLEAR <pin> CALIBRATION`) does both in one command. It saves the
**whole** RAM config, not just the clear — exactly like typing `SAVE` next.

### Query Commands
Pattern: `INFO <pin> [subcommand]`

```
INFO A0              # Show complete configuration
INFO A0 ALARM        # Show alarm status
INFO A0 CALIBRATION  # Show calibration details
```

### Output Commands
Pattern: `OUTPUT <id> <action> [parameters]` — see [Output Configuration](#output-configuration)

```
OUTPUT LIST                # The outputs, their ids, and the built-in outputs
OUTPUT ADD CSV SD          # Add an output: prints its id (say 3)
OUTPUT 3 INTERVAL 1000     # One SD log row per second
SET A0 ROUTE 3 DISABLE     # Don't send A0 to output 3
```

### System Commands
Pattern: `SYSTEM <action> [parameters]`

```
SYSTEM STATUS                      # Show global config
SYSTEM DUMP                        # Complete dump
SYSTEM PINS                        # Show pin allocations
INFO A0                            # Query specific pin
SYSTEM UNITS TEMP F                # Set default units
SYSTEM REBOOT                      # Restart the device
```

### Persistence Commands

```
SAVE                        # Save to EEPROM
SAVE SD:config.json         # Save to SD card file
LOAD                        # Load from EEPROM
LOAD SD:backup.json         # Load from SD card file
```

---

## Understanding Settings Scope

preOBD has three levels of configuration:

### Per-Input Settings (use SET command)
Apply to individual sensor inputs:
- Application type, sensor hardware
- Display names and units override
- Alarm thresholds
- Custom calibration parameters

**Example:**
```
SET A2 COOLANT_TEMP VDO_120C_TABLE
RULE ADD A2 OUTSIDE 60 120
```

### Global System Settings (use SYSTEM command)
Device-wide settings:
- Default units (temperature, pressure, elevation, speed): the units a new input starts in
- Calibration constants (sea level pressure)

**Example:**
```
SYSTEM UNITS TEMP F              # New temperature inputs start in Fahrenheit
SYSTEM UNITS PRESSURE PSI        # New pressure inputs start in PSI
```

### Output Settings (use the OUTPUT command)
Each output has its own on/off, interval and options — see
[Output Configuration](#output-configuration).

**Example:**
```
OUTPUT 1 ENABLE           # an output's id is in OUTPUT LIST
OUTPUT 2 INTERVAL 50      # a RealDash output at 50 ms (faster)
```

**Note:** `SYSTEM UNITS` is what an input starts in when its application is
set; after that each input has its own units:
```
SYSTEM UNITS TEMP C              # New temperature inputs start in Celsius
SET A2 UNITS F                   # A2 switches to Fahrenheit
```

---

## Table of Contents

1. [Command Syntax Patterns](#command-syntax-patterns)
2. [Understanding Settings Scope](#understanding-settings-scope)
3. [Input Configuration](#input-configuration)
4. [Custom Calibration](#custom-calibration)
5. [Alarm Configuration](#alarm-configuration)
6. [Output Configuration](#output-configuration)
7. [Rules & Actions](#rules--actions-control-engine)
8. [Relay Control (deprecated)](#relay-control)
9. [Bus Configuration](#bus-configuration)
10. [AT Command Passthrough](#at-command-passthrough)
11. [Transport Configuration](#transport-configuration)
12. [Display Configuration](#display-configuration)
13. [System Configuration](#system-configuration)
14. [Mode Commands](#mode-commands)
15. [Persistence Commands](#persistence-commands)
16. [Query Commands](#query-commands)
17. [Diagnostics](#diagnostics)
18. [Quick Reference Examples](#quick-reference-examples)

---

## Input Configuration

### Combined Sensor Command (Recommended)

Configure application and sensor in one command:

```
SET <pin> <application> <sensor>
```

**Examples:**
```
SET 6 CHT MAX6675                    # CHT with K-type thermocouple
SET A0 OIL_TEMP VDO_150C_STEINHART   # Oil temp with VDO sensor
SET A2 COOLANT_TEMP GENERIC_NTC_BETA  # Coolant with generic NTC (then SET A2 CAL BETA ...)
SET A3 OIL_PRESSURE GENERIC_PRESSURE_150PSI  # Oil pressure with linear sensor
SET 2 VEHICLE_SPEED HALL_SPEED       # Vehicle speed with Hall sensor
SET A6 PRIMARY_BATTERY VOLTAGE_DIVIDER  # Battery voltage
```

### Individual Commands

```
SET <pin> APPLICATION <app>      # Set measurement type
SET <pin> SENSOR <sensor>        # Set hardware sensor
SET <pin> NAME <name>            # Set full display label (32 chars max)
SET <pin> ABBR <abbreviation>    # Set short LCD label (8 chars max)
SET <pin> DISPLAY ENABLE|DISABLE # Show or hide this input on the LCD
SET <pin> UNITS <units>          # Override display units (must measure the same quantity as the input; unknown names are refused)
SET <pin> ALARM <min> <max>      # Alarm outside a Min..Max band
SET <pin> ALARM MIN <v>          # One-sided: alarm below <v> (floor)
SET <pin> ALARM MAX <v>          # One-sided: alarm above <v> (ceiling)
SET <pin> ALARM OFF              # Disable alarm
```

### Input Control

```
SET <pin> INPUT ENABLE           # Enable input reading
SET <pin> INPUT DISABLE          # Disable input (keeps config)
CLEAR <pin>                      # Remove input configuration completely (and its Rules)
```

`CLEAR <pin>` also deletes every Rule sourced from that pin, reporting what it
removed and any Action it released, so no orphaned Rule is left holding a
`FAILSAFE ON` Action energized. Use `SAVE` to persist the removal.

### Available Units

| Unit | Aliases | Description |
|------|---------|-------------|
| `CELSIUS` | `C` | Temperature in Celsius |
| `FAHRENHEIT` | `F` | Temperature in Fahrenheit |
| `BAR` | | Pressure in bar |
| `PSI` | | Pressure in PSI |
| `KPA` | | Pressure in kilopascals |
| `INHG` | | Pressure in inches of mercury |
| `VOLTS` | `V` | Voltage |
| `RPM` | | Revolutions per minute |
| `KPH` | | Speed in kilometers per hour |
| `MPH` | | Speed in miles per hour |
| `PERCENT` | `%` | Percentage |
| `STATE` | | A float switch's 0/1 (1 = level OK); the LCD and OLED show OK/LOW |
| `METERS` | `M` | Altitude in meters |
| `FEET` | `FT` | Altitude in feet |
| `KILOMETERS` | `KM` | Distance in kilometers (odometer, distance PIDs) |
| `MILES` | `MI` | Distance in miles |
| `SECONDS` | `S` | Time in seconds (run-time PIDs) |
| `MINUTES` | `MIN` | Time in minutes |
| `HOURS` | `H` | Time in hours |
| `GRAMS_PER_SEC` | `GPS` | Mass air flow in g/s |
| `LB_PER_MIN` | `LBMIN` | Mass air flow in lb/min |
| `LITERS_PER_HOUR` | `LPH` | Fuel rate in L/h |
| `GAL_PER_HOUR` | `GPH` | Fuel rate in US gallons per hour |

An input accepts only units of what it measures: a distance input takes `KM` or `MI`, not `MPH`.

---

## Custom Calibration

Override sensor preset calibration with custom values.

### Calibration Commands

```
CLEAR <pin> CALIBRATION [SAVE]     # Revert to preset calibration
SET <pin> CAL BIAS <resistor>        # Set bias resistor (Ω)
SET <pin> CAL STEINHART <bias> <a> <b> <c>  # Steinhart-Hart thermistor
SET <pin> CAL BETA <bias> <beta> <r0> <t0>  # Beta equation thermistor
SET <pin> CAL PRESSURE_LINEAR <vmin> <vmax> <pmin> <pmax>  # Linear pressure
SET <pin> CAL PRESSURE_POLY <bias> <a> <b> <c>  # Polynomial pressure (VDO)
SET <pin> CAL VOLTAGE_DIVIDER <r1> <r2> [<corr> [<offset>]]  # Battery divider resistors
SET <pin> DIVIDER <ratio>        # Voltage divider ratio for linear sensors (0 < ratio ≤ 1.0; refused on others except 1.0)
SET <pin> CAL RPM <poles> <ratio> <timeout> <min> <max>  # RPM (5 params)
SET <pin> CAL RPM <poles> <ratio> <mult> <timeout> <min> <max>  # RPM (6 params)
SET <pin> CAL COIL <sparks> [<timeout> <min> <max>]  # RPM from a tach output: sparks in two engine turns
SET <pin> CAL SPEED <ppr> <tire_circ> <ratio> <timeout> <max>  # Speed (5 params)
SET <pin> CAL SPEED <ppr> <tire_circ> <ratio> <mult> <timeout> <max>  # Speed (6 params)
```

Use `INFO <pin> CALIBRATION` to view active calibration parameters (see [INFO Command](#info-command)).

### Thermistor Calibration Examples

**Steinhart-Hart (when you have A, B, C coefficients):**
```
SET A0 OIL_TEMP GENERIC_NTC_STEINHART
SET A0 CAL STEINHART 2490 1.129e-3 2.341e-4 8.775e-8
SAVE
```

**Beta equation (when you have β value from datasheet):**
```
SET A0 OIL_TEMP GENERIC_NTC_BETA
SET A0 CAL BETA 2490 3950 10000 25
SAVE
```

### Voltage Divider Ratio (5V sensors on 3.3V ADCs)

Linear sensors (pressure, MAP, generic 0.5–4.5V) wired through a hardware
voltage divider need a ratio applied so the calibration can stay expressed
in raw sensor terms. The ratio is `V_at_pin / V_at_sensor`.

```
SET A1 BOOST_PRESSURE GENERIC_BOOST
SET A1 DIVIDER 0.6                   # 2.2k/3.3k divider, ratio = 3.3/(2.2+3.3) = 0.6
SAVE
```

- `1.0` = no divider (default)
- Range: `(0.0, 1.0]`
- Per-input setting (different inputs can have different dividers)
- Persisted to EEPROM on `SAVE`
- Only applies to linear-calibration sensor types; auto-configured
  `VOLTAGE_DIVIDER` battery inputs and resistive (VDO/thermistor) sensors
  ignore this field.

### Pressure Calibration Examples

**Linear 0.5-4.5V sensor, 0-7 bar:**
```
SET A1 BOOST_PRESSURE GENERIC_BOOST
SET A1 CAL PRESSURE_LINEAR 0.5 4.5 0.0 7.0
SAVE
```

**VDO polynomial:**
```
SET A2 OIL_PRESSURE VDO_5BAR_CURVE
SET A2 CAL PRESSURE_POLY 1000 -0.3682 36.465 10.648
SAVE
```

### RPM Calibration Example

**12-pole alternator, 3:1 pulley ratio, fine-tuned +2%:**
```
SET 5 ENGINE_RPM W_PHASE_RPM
SET 5 CAL RPM 12 3.0 1.02 2000 100 8000
SAVE
```

### Speed Calibration Example

**Hall effect sensor, 100 pulses/rev, 2008mm tire circumference, 3.73 final drive:**
```
SET 2 VEHICLE_SPEED HALL_SPEED
SET 2 CAL SPEED 100 2008 3.73 2000 300
SAVE
```

**Parameters:**
- `ppr` (100) - Pulses per revolution (gear tooth count)
- `tire_circ` (2008) - Tire rolling circumference in millimeters
- `ratio` (3.73) - Final drive ratio
- `mult` (optional) - Calibration multiplier (default: 1.0)
- `timeout` (2000) - Zero speed timeout in milliseconds
- `max` (300) - Maximum valid speed in kph

See **[Hall Speed Guide](../guides/sensor-types/HALL_SPEED_GUIDE.md)** and **[Advanced Calibration Guide](../guides/configuration/ADVANCED_CALIBRATION_GUIDE.md)** for detailed calibration instructions.

---

## Alarm Configuration

> **Per-input alarm facade.** `SET <pin> ALARM ...` is the quick way to set an
> input's alarm — it creates or edits **one** `ALARM`-severity Rule keyed to that
> input. Under the hood alarms are control-engine Rules; for warning/info tiers,
> control-only thresholds, hysteresis, or more than one Rule per input, use
> `RULE ADD` directly (see the **Rules & Actions** section below). Timing (warmup/debounce) is seeded from the
> application's default template on `SET <pin> APPLICATION <app>` and lives on the
> Rule (see `RULE <id>`).
>
> **Units:** alarm and Rule limits are entered in base units — °C, bar, volts,
> RPM, km/h — whatever units the input displays in. `RULE LIST`, `RULE <id>` and
> `INFO <pin> ALARM` show them (and the `val=` reading beside them) in the same
> base units, labelled, so a row can be typed back in as it reads.

Configure an input's alarm as a two-sided band or a one-sided floor/ceiling.

### Understanding Alarm Timing

Alarm timing is a property of the Rule, seeded from the application default when
the application is assigned (`SET <pin> APPLICATION <app>`):

**Warmup Time** - Delay after system startup before the alarm can trigger
- **Purpose:** Prevents nuisance alarms during sensor stabilization
- **Common use case:** Oil pressure during engine start (needs seconds to build)

**Debounce/Persistence Time** - How long a threshold violation must persist before triggering
- **Purpose:** Filters out transient spikes or noise
- **Common use case:** Temperature spikes from exhaust gas turbulence

### Alarm Commands

```
SET <pin> ALARM <min> <max>          # Alarm outside a Min..Max band (min < max)
SET <pin> ALARM MIN <v>              # One-sided floor: alarm when value < v
SET <pin> ALARM MAX <v>              # One-sided ceiling: alarm when value > v
SET <pin> ALARM WARN <lo|NONE|AUTO> [<hi|NONE|AUTO>]   # set/clear the warning threshold — see below
SET <pin> ALARM DISABLE              # Remove the input's alarm Rule
```

`SET <pin> ALARM WARN ...` is the facade for the same warning threshold
described under **Warning threshold (`WARN`)** below — it edits the
input's canonical alarm Rule by pin instead of by rule id. Moving `<min>`/`<max>`/`MIN`/`MAX`
past an explicit warn side reverts that side to `AUTO`.

Use `INFO <pin> ALARM` (or `RULE LIST` / `RULE <id>`) to view an input's live
alarm Rule — condition, limits, severity, and firing state (see the
**Rules & Actions** section).

### Acknowledging a Sounding Alarm

```
ALARM SILENCE                    # Acknowledge every alarm sounding right now (= user button press)
ALARM STATUS                     # Severity, which rules are acknowledged, time remaining, policy
ALARM DURATION <secs|CLEAR>      # CONFIG: re-arm after 5..630 s (step 5), or hold until the rule clears
ALARM SCOPE <BUZZER|ALL>         # CONFIG: ALL also stops the LED blink (steady red) while acknowledged
```

Acknowledgement is **per rule**: `ALARM SILENCE` (or a short press of the mode
button — both take the same path) mutes only the rules that are sounding at
that moment; a *different* rule tripping later still sounds. The default is
`DURATION CLEAR`. With a timed `DURATION` the mute holds for exactly that long, even if the
reading dips out of alarm and back in — a flaky sensor does not re-sound on
every glitch. With `DURATION CLEAR` the mute holds until the reading returns
to normal, however long that takes, and a re-trip is heard again. For a broken
sensor that stays tripped on a long drive, `CLEAR` makes it one press; for one
that flaps in and out, use a longer timed duration or `SET <pin> ALARM DISABLE`. `ALARM SILENCE` and `ALARM STATUS` work
in RUN mode; the two policy verbs are CONFIG-only and need `SAVE`.

### Alarm Output On/Off (Global Alarm Hardware)

```
ALARM ENABLE              # Enable alarm hardware (buzzer, LED)
ALARM DISABLE             # Disable alarm hardware (silent mode)
```

The alarm is a built-in output: it has no id, takes no routes and no
interval (it checks on every loop pass). Both verbs are CONFIG-only and need
`SAVE`.

### Practical Examples

**Oil Pressure Alarm (one-sided floor):**
```
SET A3 OIL_PRESSURE VDO_5BAR_CURVE
SET A3 ALARM MIN 0.7                 # Alarm only if pressure drops below 0.7 bar (~10 PSI)
```
*Why:* You care about a **loss** of oil pressure, not a ceiling — a one-sided floor
is exactly right. Warmup/debounce come from the application default (oil pressure
needs time to build during startup; brief drops during gear changes are normal).

**Coolant Temperature Alarm (band):**
```
SET A2 COOLANT_TEMP VDO_120C_TABLE
SET A2 ALARM 60 120                  # Alarm if <60°C or >120°C
```
*Why:* Both a too-cold (not warmed up) and too-hot (overheating) reading matter, so
a two-sided band catches both ends with one Rule.

**CHT Alarm (one-sided ceiling):**
```
SET 6 CHT MAX6675
SET 6 ALARM MAX 260                  # Alarm only on overtemp above 260°C
```
*Why:* Cylinder head overtemp is the danger; a low CHT isn't an alarm condition.

**Disable Alarm:**
```
SET A3 ALARM DISABLE                 # Remove the input's alarm Rule
```

**Global Alarm Hardware Control:**
```
ALARM DISABLE                 # Silent mode (no buzzer)
# Alarms still check and log, but buzzer won't sound
```

### Alarm State Machine

Each Rule tracks its state: `INIT → WARMUP → READY ↔ ACTIVE` (or `PARKED` when disabled with `RULE <id> DISABLE`)

| State | Description |
|-------|-------------|
| PARKED | Rule disabled; it never fires |
| INIT | Brief initialization after the Rule is armed |
| WARMUP | Application-specific warmup (0-60s) before the Rule can fire |
| READY | Normal monitoring |
| ACTIVE | Condition met (buzzer sounds for `ALARM` severity) |

See **[Alarm System Guide](../guides/configuration/ALARM_SYSTEM_GUIDE.md)** for complete documentation.

---

## Output Configuration

An **output** is a *format* on a *transport*: OBD-II answers on a CAN bus,
CSV lines on USB, RealDash frames on a serial port, CSV rows in a file on the
SD card. Each has an **id**, and each input is **routed** to the outputs it
should go to.

The **built-in outputs** — the alarm (buzzer and LED), the display and the app
link over BLE — are always there, take no routes and aren't added or deleted.

### Listing and changing outputs

```
OUTPUT LIST [JSON]                    # The outputs, their ids, and the built-ins (RUN ok)
OUTPUT <id>                           # One output and the inputs routed to it (RUN ok); the CAN broadcasts (PREOBD, HALTECH, MEGASQUIRT, MAXXECU, AEMNET) add their signal map, bus load and skipped/unACKed counts
OUTPUT ADD <format> <transport> [INTERVAL <ms>] [LONG|WIDE]
OUTPUT <id> ENABLE | DISABLE
OUTPUT <id> INTERVAL <ms>             # RealDash 50-60000 ms (on BLE 100-60000), CSV 100-60000 ms (CSV on SD 1-60000 ms), the CAN broadcasts 20-60000 ms
OUTPUT <id> TRANSPORT <transport>     # Move it to another transport of the same kind
OUTPUT <id> CSV LONG | WIDE           # The CSV output on SD
OUTPUT DEL <id>                       # Remove it, and every route to it
```

`OUTPUT ADD` takes the lowest free id, turns the new output on and routes every
input to it; the id stays the output's until `OUTPUT DEL` frees it. `SAVE`
keeps the table. A board holds up to `MAX_OUTPUTS` outputs (8; 2 on the Mega).

Only the push formats (CSV, REALDASH and the CAN broadcasts) have an interval; OBD and ELM327 answer
requests as they arrive, so `INTERVAL` on them is refused, as is a value
outside the format's range. The CSV and RealDash floors are what a 115200-baud
link (a UART or the Bluetooth bridge) carries with about 20 inputs.

`OUTPUT <id> TRANSPORT` keeps the id and the routes: `CAN1` to `CAN2`,
`SERIAL2` to `SERIAL5`, `USB` to `SERIAL1`. A different kind of transport (a
stream to `SD`) is `OUTPUT DEL` and `OUTPUT ADD`.

### Formats and transports

| Format | Transports | Notes |
|--------|------------|-------|
| `CSV` | `USB`, `SERIAL1`–`SERIAL8`, `ESP32_BT`, or `SD` (a log file) | On a stream, it may share the console's transport; quiet in CONFIG mode |
| `REALDASH` | `USB`, `SERIAL1`–`SERIAL8`, `ESP32_BT`, or `BLE` | Binary frames: needs the stream to itself. On `BLE` (the nRF coprocessor) RealDash connects as a Bluetooth LE device; at 100 ms or slower, since the link also carries the app |
| `OBD` | `CAN1`–`CAN3` | Answers OBD-II scan tools and gauges. The bus must be on and not `LISTEN` (`BUS CAN <bus> ENABLE`) |
| `PREOBD` | `CAN1`–`CAN3` | preOBD's own CAN frames for gauges (CAN IDs 0x500-0x508, every 100 ms by default; frames, DBC and gauge-network rules in [CAN layouts](../can/README.md)). Never on the bus CAN input reads, or a `LISTEN` bus; not on every board (not the Mega) |
| `HALTECH` | `CAN1`–`CAN3` | Haltech's ECU broadcast, for gauges and dashes that listen to a Haltech ECU (every 20 ms by default; frames and rules in [HALTECH](../can/HALTECH.md)). Only on a 1 Mbit/s bus (`BUS CAN <bus> BAUDRATE 1000000`); otherwise as `PREOBD` |
| `MEGASQUIRT` | `CAN1`–`CAN3` | MegaSquirt's CAN broadcast, for gauges and dashes with a MegaSquirt setting (every 50 ms by default; frames, and where oil pressure goes, in [MEGASQUIRT](../can/MEGASQUIRT.md)). Only on a 500 kbit/s bus; otherwise as `PREOBD` |
| `MAXXECU` | `CAN1`–`CAN3` | MaxxECU's default CAN output (v1.3), for gauges and dashes with a MaxxECU setting (every 20 ms by default; frames in [MAXXECU](../can/MAXXECU.md)). Only on a 500 kbit/s bus; otherwise as `PREOBD` |
| `AEMNET` | `CAN1`–`CAN3` | An AEM ECU's AEMnet frames, for gauges and dashes that read one (every 20 ms by default; frames in [AEMNET](../can/AEMNET.md)). Only on a 500 kbit/s bus; otherwise as `PREOBD` |
| `ELM327` | `SERIAL1`–`SERIAL8`, or `BLE` | An ELM327 emulator for phone OBD apps (Torque, OBD Fusion). On a serial port it needs the port to itself; `BLE` needs the nRF coprocessor on a framed port |

**One format per stream.** A stream can't tell formats apart, so two enabled
outputs never share one. CSV may share its stream with the console and the
log; RealDash and ELM327 need the stream to themselves: no console, no log, no
other output. The framed nRF link's port carries the console and ELM327 over
BLE, never a raw stream output. Disabled outputs may coexist; they are checked
when enabled. Each refusal says what to move (`CONSOLE TRANSPORT`, `LOG
TRANSPORT`, `OUTPUT <id> TRANSPORT`).

**BLE carries one data output.** ELM327 and RealDash on `BLE` share the
phone's one BLE data channel, so only one of them is enabled at a time
(`ERROR: REALDASH on BLE can't share BLE with another enabled output (BLE
carries one data output; OUTPUT LIST shows it)`): disable one to enable the
other.

Several CAN formats can share a CAN bus that runs at the rate each needs; two
outputs that use the same CAN IDs can't, so there is one of each per bus. There is one `OBD` output, one `CSV` on `SD`, one `ELM327` on a serial port,
one `ELM327` and one `REALDASH` on `BLE`; CSV and RealDash on streams can be
several, one per stream.

**Defaults** (a fresh unit, `SYSTEM RESET`): `ELM327` on `BLE`, enabled, when
the build has the nRF link; `OBD` on the wired CAN bus (`CAN_WIRED_BUS`),
disabled, when one is declared (enabling it makes the bus ACK). Nothing else:
add CSV, RealDash or the SD log yourself.

An output that a board's build leaves out (for example SD logging on the
Mega) can't be added. See the [Build Configuration Guide](../guides/configuration/BUILD_CONFIGURATION_GUIDE.md)
for builds with other outputs.

### Routes

```
SET <pin> ROUTE <id> ENABLE|DISABLE   # Send this input to output <id>, or not
SET <pin> ROUTE ALL ENABLE|DISABLE    # To every output, or none
INFO <pin> ROUTE                      # This input's routes
```

A new input is routed to every output. OBD and the ELM327 outputs answer only
the inputs routed to them: an input routed away from the OBD output is neither
answered nor listed as supported on CAN, and the same holds for ELM327 over
BLE and a phone app.

### Examples

```
# OBD-II answers on CAN1 at 500 kbit/s (see Bus Configuration)
BUS CAN CAN1 ENABLE
BUS CAN CAN1 BAUDRATE 500000
OUTPUT ADD OBD CAN1

# An ELM327 emulator on Serial2, for an OBD app over a Bluetooth serial module
BUS SERIAL 2 ENABLE 38400
OUTPUT ADD ELM327 SERIAL2

# ESP32-S3: the ELM327 emulator on the built-in Bluetooth (not with the console on it)
OUTPUT ADD ELM327 ESP32_BT

# RealDash on an HC-05 on Serial5, at 50 ms for smooth gauges
BUS SERIAL 5 ENABLE 115200
OUTPUT ADD REALDASH SERIAL5 INTERVAL 50

# CSV lines on USB beside the console, and an SD log with one row per reading
OUTPUT ADD CSV USB INTERVAL 500
OUTPUT ADD CSV SD LONG

# Keep coolant (A2) out of the SD log (its id from OUTPUT LIST, say 3)
SET A2 ROUTE 3 DISABLE

# Move the RealDash output to Serial2, keeping its id and routes
OUTPUT 2 TRANSPORT SERIAL2

# Check
OUTPUT LIST
```

### Output List

```
OUTPUT LIST
```
Shows:
```
=== Outputs ===
0: OBD on CAN1 - enabled
1: ELM327 on BLE - enabled
2: REALDASH on SERIAL5 - enabled, interval 50 ms
3: CSV on SD - enabled, interval 5000 ms, LONG
4: CSV on USB - disabled, interval 500 ms
Built-in (no routes):
  Alarm - enabled
  Display - see DISPLAY STATUS
  App link (BLE)
```

An ELM327 output on BLE shows `(no framed port: BUS SERIAL <n> FRAMED ENABLE)`
while no serial port is framed, as it needs the nRF coprocessor link.

An enabled output shows `, not running` when it couldn't start: its serial
port or CAN bus isn't up yet, or it no longer fits next to the console, the log
or the framed port (for example after a `LOAD` moved the console onto its
stream). An OBD output on the bus CAN input reads shows it
too (one job per bus). It starts by itself once its port or bus comes up (`BUS
SERIAL <n> ENABLE`, `BUS CAN <bus> ENABLE`), once CAN input leaves its bus
(`BUS CAN <bus> INPUT DISABLE`, or `INPUT ENABLE` on another bus), on `LOAD`
and `JSON IMPORT`, and on reboot; `OUTPUT <id> ENABLE` retries now and prints
the reason, as does moving it with `OUTPUT <id> TRANSPORT`.

`OUTPUT LIST JSON` gives each output's `id`, `format`, `transport` and
`enabled` (plus `interval` and `csv` where they apply, as in `SYSTEM DUMP
JSON`), and `running`: whether it is running now. `running` is `false` for an
enabled output that shows `, not running` above.

### SD Logging Status

`OUTPUT LIST` says whether SD logging is *enabled*. `SYSTEM SD` says whether it is *working*:

```
SYSTEM SD                    # One line of text
SYSTEM SD JSON               # The same as JSON (the mobile app's System tab polls it)
```

```bash
SYSTEM SD
SD: logging, LOG0042.CSV, 12400 rows, 0 errors, 15660 of 15699 MB free

SYSTEM SD JSON
{"sd":{"state":"logging","file":"LOG0042.CSV","rows":12400,"errors":0,"retries":0,"freeMB":15660,"totalMB":15699}}
```

- `state` is one of:
  - `none`: this board or build has no SD logging (for example a Teensy 4.0 without an SD module wired).
  - `nocard`: no card was found at boot. Cards are only detected at boot, so insert one and restart.
  - `removed`: the card was pulled while logging. Logging has stopped until a restart. Teensy and ESP32 boards detect a pulled card; elsewhere it shows as `error`.
  - `off`: no CSV-on-SD output is enabled (`OUTPUT ADD CSV SD`, or `OUTPUT <id> ENABLE`).
  - `error`: logging stopped after write errors (usually a full or failing card), or no log file could be created.
  - `idle`: enabled but not writing, because preOBD is in CONFIG mode or no input is routed to SD.
  - `logging`: writing rows.
- `file` is the current or last log file (`null` before the first one). `rows` and `errors` count since logging was last enabled.
- `retries` counts card reads and writes that failed and were repeated since boot. On the Feather STM32F405 the card's data transfers can be interrupted; preOBD repeats them, and a rising count means the card link is struggling. The text form shows it only when it isn't 0. It's always 0 on other boards.
- `freeMB` and `totalMB` are decimal megabytes, as printed on the card. Free space is measured once at boot and then reduced by what preOBD writes, so it's an estimate. Both are `null` with no card, or after a removal.
- Both forms are read-only: they work in RUN mode, never touch the card and don't count as configuration changes. A removal is noticed by the logger before its next write, so it shows up only while logging. `SYSTEM DIAG HW` checks the slot directly.
- `SYSTEM SD JSON` is not available on the Arduino Mega (JSON is compiled out there), and the Mega has no SD logging, so `SYSTEM SD` answers `none`.

---

## Rules & Actions (control engine)

The control engine unifies alarms and relays into one condition→effect pipeline:
a **Rule** watches an input (threshold + hysteresis + debounce + warmup + severity)
and triggers **Actions** (relay/GPIO outputs) and/or the built-in Annunciator
(LED/buzzer/BLE). `SET <pin> APPLICATION <app>` seeds a default alarm Rule.
Every Rule number on the CLI (limits, hysteresis, `WARN`, and `RULE LIST`'s
`val=`) is in base units (°C, bar, ...), whatever the input displays in.

```
RULE ADD <pin> ABOVE|BELOW <limit> [HYST <w>] [DEBOUNCE <ms>] [WARN <lo|NONE|AUTO>] [INFO|WARNING|ALARM|NONE]         # one-sided
RULE ADD <pin> OUTSIDE <lo> <hi> [HYST <w>] [DEBOUNCE <ms>] [WARN <lo|NONE|AUTO> <hi|NONE|AUTO>] [INFO|WARNING|ALARM|NONE]  # both-sided band
RULE LIST                         # all Rules + live state (READY/ACTIVE) + severity
RULE <id>                         # one Rule's detail
RULE <id> WARN <lo|NONE|AUTO> [<hi|NONE|AUTO>]   # edit an ALARM rule's warning threshold in place (no re-arm)
RULE <id> LIMIT ABOVE|BELOW <limit> | OUTSIDE <lo> <hi>   # move a Rule's limits in place (keeps id, severity, Action links; no re-arm). Values in base units (°C, bar), like RULE ADD
RULE <id> SEVERITY INFO|WARNING|ALARM|NONE   # change a Rule's tier in place (keeps id, limits, Action links; no re-arm). Leaving ALARM clears its warn tier; drops any acknowledgement
RULE <id> DEBOUNCE <ms>           # how long a reading must hold on the new side before the Rule changes state, in both directions, warning tier included (0-65535; no re-arm)
RULE <id> ENABLE | DISABLE        # re-arm / park a Rule without deleting it
RULE DEL <id>                     # delete (drops it from every Action's membership)
RULE RESET <id>                   # restore config from the application default + re-arm

ACTION ADD RELAY <pin> [FAILSAFE ON|OFF] [INVERT]   # actuator (failsafe on sensor loss)
ACTION <id> RULE <ruleId|NONE>    # membership := exactly that Rule (NONE = manual-only)
ACTION <id> RULE ADD <ruleId>     # add a member Rule (the Action is OR-driven)
ACTION <id> RULE REMOVE <ruleId>  # drop one member Rule
ACTION <id> NAME <text>           # operator label, e.g. "Cooling Fan"
ACTION <id> NAME                  # clear the label (back to unnamed)
ACTION <id> ON|OFF                # manual override (RUN-mode allowed)
ACTION <id> AUTO                  # release an operator override
ACTION LIST | ACTION <id> | ACTION DEL <id>
```

**An Action can follow several Rules**: it is asserted while **any**
member Rule is active, so one cooling fan can be demanded by coolant temp, trans
temp and an A/C request at once. `ACTION <id> RULE <ruleId>` *replaces* the whole
membership; use `RULE ADD` to keep the existing members. Every membership change
releases the Action to AUTO and starts it OFF.

A **parked** Rule (`RULE <id> DISABLE`) stays in the table and keeps its Action
memberships, but sits in `PARKED`: it never asserts, never annunciates, and
cannot force an Action's failsafe. `RULE <id> ENABLE` re-arms it (through
`WARMUP`); both verbs are CONFIG-only and idempotent — enabling an already-armed
Rule does nothing rather than silencing a live alarm for its warmup.

With several sources, a **live member's demand outranks a faulted sibling**: if one
sensor dies while another is legitimately calling for the output, the output stays
on. The `FAILSAFE` state applies only when no healthy member is demanding it.

### Warning threshold (`WARN`)

An `ALARM`-severity Rule optionally carries a **warning threshold** — a
pre-trip band that lights the LED/LCD yellow before the value actually
alarms. Each side (`lo`; `hi` too for `OUTSIDE`) is independently `AUTO`
(derived, default 90% of the limit — today's behavior if you say nothing),
`NONE` (skip the warning tier — straight to alarm), or an explicit value:

```
RULE ADD A0 ABOVE 230 WARN 210                # warn at 210, alarm at 230
RULE ADD A0 ABOVE 230 WARN NONE               # no pre-warning — straight to ALARM
RULE ADD A6 OUTSIDE 11.5 15.0 WARN 12.0 14.6
RULE 3 WARN 12.0 14.6                         # edit rule #3's warn tier in place
SET A0 ALARM WARN 210                         # same edit via the per-input facade
```

`WARN` is rejected on a non-`ALARM` rule
(`ERROR: WARN only applies to ALARM rules (a WARNING rule is its own tier)`)
and an explicit value must sit strictly on the safe side of the limit
(`ERROR: WARN must be below the ABOVE limit` / `...above the BELOW limit` /
`...inside the OUTSIDE band` / `ERROR: WARN lo must be < hi`). `RULE LIST` /
`RULE <id>` append the effective edge — `warn 210` (explicit), `warn 207*`
(derived; `*` marks `AUTO`), or `warn none`; `RULE <id>` additionally shows
the raw stored mode: `Warn: lo=SET 210  hi=AUTO (207)`. Moving a limit past
an explicit warn side (via `SET <pin> ALARM ...`) reverts that side to
`AUTO` with a `NOTE:`; `RULE RESET` and `SET <pin> APPLICATION` reseed both
return warn modes to `AUTO` along with the limits.

Severity: `NONE` = control-only (drives Actions, no annunciation); `WARNING` =
indicator + log + BLE, no buzzer; `ALARM` = + buzzer. An ALARM Rule also raises a
derived WARNING as its value approaches the limit. Structural edits (`ADD`/`DEL`/
`RULE`/`RESET`) are CONFIG-only; `LIST`/`<id>`/manual `ON|OFF` are RUN-allowed.

## Relay Control

The `RELAY` command is **deprecated**: it only prints a pointer to `RULE` / `ACTION`.
A relay is now an **Action** of type `RELAY` driven by a **Rule** (see
[Rules & Actions](#rules--actions-control-engine) above). Translating the old commands:

| Old `RELAY` command | Rules & Actions equivalent |
|---------------------|----------------------------|
| `RELAY 0 PIN 23` | `ACTION ADD RELAY 23` |
| `RELAY 0 INPUT A2` + `THRESHOLD 90 85` + `MODE AUTO_HIGH` | `RULE ADD A2 ABOVE 90 HYST 5 NONE`, then `ACTION <id> RULE <ruleId>` |
| `MODE AUTO_LOW` (on below 15, off above 20) | `RULE ADD A3 BELOW 15 HYST 5 NONE` |
| `MODE MANUAL_ON` / `MANUAL_OFF` | `ACTION <id> ON` / `ACTION <id> OFF` |
| Back to automatic | `ACTION <id> AUTO` |
| `RELAY LIST` | `ACTION LIST` (and `RULE LIST`) |

**Cooling fan example** (coolant on A2, fan relay on pin 9):
```
RULE ADD A2 ABOVE 90 HYST 5 NONE      # fan demand: on above 90°C, off below 85°C
ACTION ADD RELAY 9                    # the relay output
ACTION 0 RULE 0                       # link them (use the ids printed above)
SAVE
```

`NONE` severity makes it a control-only Rule (no alarm). For wiring and more
examples, see the [Relay Control Guide](../guides/outputs/RELAY_CONTROL.md).

---

## Bus Configuration

Select which I2C, SPI, CAN bus, or serial ports to use for sensors and outputs. This is useful when you want to use alternate bus pins (e.g., Wire1 instead of Wire on Teensy) or enable additional serial ports for communication.

**preOBD never guesses which bus you wired.** An I2C, SPI or CAN bus is brought up
only when you select it here (`BUS I2C 0`, `BUS SPI 0`, `BUS CAN CAN1 ENABLE`)
or when your `boards/<board>/wiring.ini` declares it (`-D I2C_WIRED_BUS=0`,
`SPI_WIRED_BUS`, `CAN_WIRED_BUS`). So an LCD or BME280 needs an I2C bus, a
thermocouple needs an SPI bus, and the OBD-II CAN output needs a CAN bus
before they work. The boot log tells you when one is missing.

### Commands

```
BUS                              # Show BUS command help
BUS I2C                          # Show current I2C bus configuration
BUS I2C <0|1|2>                  # Select I2C bus (0=Wire, 1=Wire1, 2=Wire2)
BUS I2C NONE                     # Release the I2C bus (frees its pins on next reboot)
BUS I2C CLOCK <kHz>              # Set I2C clock speed (100, 400, or 1000 kHz)
BUS SPI                          # Show current SPI bus configuration
BUS SPI <0|1|2>                  # Select SPI bus (0=SPI, 1=SPI1, 2=SPI2)
BUS SPI CLOCK <Hz>               # Set SPI clock speed in Hz
BUS SPI NONE                     # Release the SPI bus
BUS CAN [STATUS]                       # Each CAN bus: mode, rate, state, what is attached (works in RUN mode)
BUS CAN JSON                           # Live CAN status as JSON (works in RUN mode)
BUS CAN <CAN1|CAN2|CAN3> ENABLE        # Bus on, normal (ACKs, may transmit)
BUS CAN <CAN1|CAN2|CAN3> LISTEN        # Bus on, listen-only (never transmits)
BUS CAN <CAN1|CAN2|CAN3> DISABLE       # Bus off (refused while CAN input or OBD uses it)
BUS CAN <CAN1|CAN2|CAN3> BAUDRATE <bps>   # 125000, 250000, 500000 or 1000000 (refused under an enabled HALTECH output, which needs 1000000, or MEGASQUIRT, MAXXECU or AEMNET, which need 500000)
BUS CAN <CAN1|CAN2|CAN3> INPUT ENABLE|DISABLE   # CAN input reads this bus (one bus at a time)
BUS CAN POLL <ms>                      # CAN input asks the ECU at most this often, 50-1000 ms (default 50)
BUS SERIAL                       # Show all serial port status
BUS SERIAL <1-8>                 # Show specific port status
BUS SERIAL <1-8> ENABLE [baud]   # Enable serial port with optional baud rate
BUS SERIAL <1-8> DISABLE         # Disable serial port (refused while it is a console or framed)
BUS SERIAL <1-8> BAUDRATE <rate> # Set serial port baud rate
```

### Platform Availability

| Platform | I2C Buses | SPI Buses | CAN Buses | Serial Ports |
|----------|-----------|-----------|-----------|--------------|
| Teensy 4.1 | Wire, Wire1, Wire2 | SPI, SPI1, SPI2 | CAN1, CAN2, CAN3 | Serial1-Serial8 |
| Teensy 4.0 | Wire, Wire1, Wire2 | SPI, SPI1, SPI2 | CAN1, CAN2, CAN3 | Serial1-Serial7 |
| Teensy 3.6 | Wire, Wire1, Wire2 | SPI, SPI1 | CAN1, CAN2 | Serial1-Serial6 |
| ESP32-S3 | Wire, Wire1 | SPI | CAN1 (TWAI) | Serial1-Serial2 |
| Arduino Mega | Wire | SPI | CAN1 (MCP2515 over SPI) | Serial1-Serial3 |

### CAN Buses

Each CAN bus has one set of settings: a mode and a baud rate. What uses a bus
attaches to it: CAN input (`BUS CAN <bus> INPUT ENABLE`) and the OBD output
(`OUTPUT ADD OBD <bus>`). Changes apply at once, with no reboot:

- A bus that is on starts when the first of them attaches, so a bus nothing
  uses never ACKs on a car's network. A running bus is never restarted
  because something else attached to it.
- `BAUDRATE` or `ENABLE`/`LISTEN` on a running bus restarts it in the new
  rate or mode. Whatever was in flight (a multi-frame answer, a poll) is
  dropped and starts again. If the restart fails, `BUS CAN` says the bus
  did not start and CAN input and OBD stay attached; nothing goes back to
  the old setting.
- `DISABLE` stops the bus. Its pins are free after a reboot.

Modes:
- **ENABLE** (normal) - ACKs and may transmit. CAN input polls the ECU: each imported OBD-II PID (source ID `0x7E8`-`0x7EF`) is requested in turn with a Mode 01 request, so a PID reads without a scan tool on the bus. The OBD output answers scan tools here.
- **LISTEN** (passive) - Listen-only: no ACK bits, no error frames, no transmit of any kind, so no polling. Use it to read a car's existing OBD-II/ECU network without disturbing it. The OBD output transmits, so it is refused on a LISTEN bus, and `LISTEN` is refused while OBD uses the bus.
- **DISABLE** - The bus is off; nothing can attach to it.

`BUS CAN POLL <ms>` (CONFIG mode) sets the least time between the starts of
two CAN input polling rounds, 50 to 1000 ms. A slower rate leaves room on the
car's plug for a scan tool. It applies at once, is stored with `SAVE`, and is
accepted with no CAN input or with the bus on LISTEN (it waits). Anything
else gives `ERROR: POLL takes 50-1000 (ms)`. `BUS CAN` shows it, and
`BUS CAN JSON` reports it as `input.pollMs` with the range in `caps.pollMs`
and, for each bus, `pinsFree` (whether its pins are free to bring it up).

Each CAN bus does one job: CAN input (reading the car) or the OBD output
(answering gauges), never both. `OUTPUT ADD`, `OUTPUT <id> ENABLE` and
`OUTPUT <id> TRANSPORT` that would put OBD on the bus CAN input reads are
refused (`... can't share CAN input's bus (one job per bus): ...`), and so is
`BUS CAN <bus> INPUT ENABLE` on a bus the OBD output uses
(`ERROR: output 0 (OBD) uses CAN1 (one job per bus): OUTPUT 0 DISABLE first`).
A saved configuration that has both keeps CAN input and leaves OBD not
running. See the
[CAN Sensor Import Guide](../guides/sensor-types/CAN_SENSOR_IMPORT_GUIDE.md#car-network-and-gauge-network).

Refusals name the command that clears them, for example
`ERROR: CAN2 is off: BUS CAN CAN2 ENABLE (or LISTEN) first`.

### CAN Baud Rates

Supported CAN baud rates: 125000, 250000, 500000, 1000000 (bps)

Each bus has its own rate, so mixed protocols use two buses (e.g., CAN input from a 250kbps bus on CAN2, OBD-II output at 500kbps on CAN1).

### CAN Scan and Status (JSON)

```bash
SCAN CAN [ms] [JSON]   # CONFIG: listen for ms (1000-60000, default 10000) and list what was seen
SCAN PIDS [JSON]       # CONFIG: ask the ECUs which OBD-II PIDs they support
SCAN CANCEL            # CONFIG: stop and clear the results
SCAN STATUS JSON       # Scan state and progress (any mode)
SCAN RESULTS JSON      # What SCAN CAN found (any mode)
SCAN SUPPORTED JSON    # What SCAN PIDS found, per ECU (any mode)
BUS CAN JSON           # Live CAN bus/input/poll state (any mode)
```

`SCAN CAN` only listens: it reports frames that appear on the bus, including the answers to preOBD's own polling of imported PIDs. It sends no requests of its own, so on an ECU bus with nothing imported and nothing else polling it finds nothing. The text table printed when the scan ends counts real frames per `(CAN ID, PID)`. A trailing `JSON` skips that table; read the results with `SCAN RESULTS JSON` instead.

`SCAN PIDS` does transmit: it sends the OBD-II "supported PIDs" requests (Mode 01 PID 0x00, then 0x20, … while an ECU says there are more) to the functional address `0x7DF`, so every ECU answers, and collects each ECU's list. It takes under a second, needs CAN input on an `ENABLE` bus (it is refused on `LISTEN`), and pauses the polling of imported PIDs while it runs. `SCAN PIDS` and `SCAN CAN` share one scan: starting either clears the other's results. Import a PID that only another ECU supports with `SET CAN <pid> <ecu>`, e.g. `SET CAN 0x05 0x7E9`. A PID with several sensors (0x78 EGT 1–4, …) takes `SENSOR <n>` after the ECU: `SET CAN 0x78 SENSOR 2`.

The four `JSON` forms are read-only. They answer in RUN mode and don't count as configuration changes (they leave the BLE status frame's `configGeneration` alone), so a client can poll them. Each prints a blank line, then one line of JSON:

```bash
SCAN STATUS JSON
{"state":"listening","scanId":1,"durationMs":4000,"remainingMs":1523,"found":2,"passive":true,"ecus":null}

SCAN SUPPORTED JSON
[{"canId":2024,"pids":[5,11,12,13]},{"canId":2025,"pids":[5,33]}]

SCAN RESULTS JSON
[{"canId":2024,"pid":5,"obd":true,"dataLength":1,"frames":201,"ageMs":4899,"data":"79"},{"canId":2024,"pid":12,"obd":true,"dataLength":2,"frames":200,"ageMs":4909,"data":"0F7C"}]

BUS CAN JSON
{"caps":{"buses":3,"baudrates":[125000,250000,500000,1000000],"maxScanResults":32,"scanMs":[1000,60000],"pollMs":[50,1000],"formats":["OBD","PREOBD","HALTECH","MEGASQUIRT","MAXXECU","AEMNET"]},"buses":[{"bus":0,"mode":"NORMAL","baudrate":500000,"state":"up","input":true,"obd":true,"pinsFree":true},{"bus":1,"mode":"OFF","baudrate":500000,"state":"off","input":false,"obd":false,"pinsFree":false},{"bus":2,"mode":"OFF","baudrate":500000,"state":"off","input":false,"obd":false,"pinsFree":true}],"input":{"bus":0,"running":true,"pollMs":50,"framesRx":1269,"lastFrameAgeMs":48,"poll":{"active":true,"backoff":false,"missStreak":0,"requests":1269,"answers":1269,"txFail":0}},"imports":[{"pin":192,"pinLabel":"CAN:0","sourceCanId":2024,"sourcePid":12,"dataOffset":0,"polled":true,"ageMs":48}]}
```

- `state` is `idle`, `listening` (`SCAN CAN`), `querying` (`SCAN PIDS`) or `done`. `scanId` increases with every `SCAN CAN` or `SCAN PIDS`, so a client can tell that someone else restarted the scan. `found` changes when a new result appears.
- `passive` is `false` after `SCAN PIDS`. Then `found` counts the supported PIDs over all ECUs, and `ecus` is how many ECUs answered: `0` means none did (ignition off, no ECU), as opposed to an ECU that supports nothing. `ecus` is `null` for `SCAN CAN`.
- In `SCAN SUPPORTED JSON`, `canId` is each answering ECU's response ID (`2024` = `0x7E8`, the engine) and `pids` its supported PIDs in decimal, without the bitmap PIDs `0x00`/`0x20`/…. It is `[]` after a `SCAN CAN`.
- `pid` is the OBD-II PID for an OBD response (`obd: true`, CAN ID `0x7E8`-`0x7EF`), otherwise the frame's first byte. `data` is the last payload in hex. Look up names and units in `LIST PIDS JSON`.
- Each import's `dataOffset` is where its value starts in the reply, counted from the first byte after the PID. It tells apart the sensors of a multi-sensor PID: match it against the PID's `dataOffset` (sensor 1) and its `sensors` list in `LIST PIDS JSON`, e.g. `{"sensor":2,"name":"EGT Bank 1 Sensor 2","abbr":"EGT12","dataOffset":3,"supportBit":1}`. `supportBit` (on a multi-sensor PID's row and each of its sensors) is the value's bit in the reply's first byte, which says whether the ECU has that sensor.
- `buses` has one entry per CAN bus on the board. `bus` is an index (`0` = CAN1); `mode` is `OFF`, `NORMAL` or `LISTEN`; `state` is `off`, `idle` (on, nothing attached, not started), `up`, `waiting` (something is attached but the bus did not start) or `pinsTaken` (another function holds its pins). `input` and `obd` say whether CAN input and the OBD output are attached.
- `input.bus` is the bus CAN input reads (`255` = none), as in `SYSTEM DUMP JSON`. `running` is `true` while that bus is up. `input.pollMs` is `BUS CAN POLL` (the range is `caps.pollMs`).
- `caps.formats` lists the output formats this firmware can send on a CAN bus (`OUTPUT ADD <format> CAN<n>`). Firmware without the list has `OBD`, `PREOBD` and `HALTECH`.
- Each bus's `pinsFree` is whether its pins are free to bring it up: `false` when another function holds them, for example CAN2 on a Teensy 4 with the nRF link on Serial1.
- `lastFrameAgeMs` and each import's `ageMs` are `null` until a frame has been received. `poll.backoff` is `true` while nothing answers the poller (it has slowed to one request per second). `poll.answers` counts an ECU's "PID not supported" reply as an answer, so `answers` matching `requests` doesn't mean every imported PID has a value: check each import's `ageMs`.
- These are not available on the Arduino Mega (JSON is compiled out there).

### Serial Port Baud Rates

Supported baud rates: 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600

### Examples

**Switch to Wire1 for I2C sensors (Teensy 4.x):**
```
BUS I2C 1                        # Select Wire1 (pins 17/16 on Teensy 4.x)
SAVE                             # Save configuration
SYSTEM REBOOT                    # Reboot to apply
```

This moves the LCD too — every I2C client shares the one selected bus. The usual
reason to do it is to free the default bus's SDA/SCL (pins 18/19 = A4/A5 on
Teensy 4.x) for use as sensor inputs.

Whichever bus is up, its SDA/SCL pins are reserved and `SET <pin>` will refuse
them. With no display configured (`DISPLAY TYPE NONE`) and no explicit
`BUS I2C <n>`, no bus is brought up and the pins stay free for inputs.
`BUS I2C` reports the bus that is actually up, which the display may have
acquired on demand without an explicit selection.

Note that I2C **sensors** do not bring the bus up themselves — they need an
explicit `BUS I2C <n>`, saved, followed by a reboot. Only the display acquires a
bus on demand.

**Two CAN buses at different rates:**
```
BUS CAN CAN1 ENABLE                # CAN1 on, normal
BUS CAN CAN1 BAUDRATE 500000
OUTPUT ADD OBD CAN1                # OBD-II answers on CAN1
BUS CAN CAN2 ENABLE
BUS CAN CAN2 BAUDRATE 250000
BUS CAN CAN2 INPUT ENABLE          # CAN input reads CAN2, and polls imported PIDs
SAVE
```

**Listen-only on the car's bus:**
```
BUS CAN CAN2 LISTEN                # no ACK, no transmit
BUS CAN CAN2 BAUDRATE 500000
BUS CAN CAN2 INPUT ENABLE          # import what is already on the bus
SAVE
```

**Change a running bus's rate (it restarts, no reboot):**
```
BUS CAN CAN2 BAUDRATE 250000
SAVE
```

**Set I2C to fast mode:**
```
BUS I2C CLOCK 400                # 400 kHz (Fast mode)
SAVE
```

**Enable Serial5 for Bluetooth module:**
```
BUS SERIAL 5 ENABLE 115200       # Enable Serial5 at 115200 baud
SAVE
```

**Change Serial1 baud rate:**
```
BUS SERIAL 1 BAUDRATE 9600       # Set Serial1 to 9600 baud (for HC-05 module)
SAVE
```

**Disable unused serial port:**
```
BUS SERIAL 3 DISABLE             # Disable Serial3 to free pins
SAVE
```

A port that is a console or framed can't be disabled until it stops being one,
so the board is never cut off from the link it's being talked to over. A framed
port (the nRF Bluetooth link) stays framed until a reboot after
`BUS SERIAL <n> FRAMED DISABLE`, so `SAVE` and `SYSTEM REBOOT` before disabling
it. On a Teensy 4, Serial1 is the secondary console by default; to give its
pins (0 and 1) to CAN2:
```
CONSOLE TRANSPORT NONE SECONDARY # Serial1 stops being a console
BUS SERIAL 1 DISABLE             # releases pins 0 and 1
BUS CAN CAN2 ENABLE
SAVE
```

**ELM327 emulator on Serial2 (e.g., HM-10 BLE module):**
```
BUS SERIAL 2 ENABLE 115200       # Enable Serial2 at 115200 baud
OUTPUT ADD ELM327 SERIAL2        # ELM327 answers on Serial2, at once
SAVE
```

**Remove it (the port stays enabled; its id is in `OUTPUT LIST`):**
```
OUTPUT DEL 2
SAVE
```

### Bus Status Display

`BUS I2C`, `BUS SPI` and `BUS CAN` each print the status of that bus type, for example:
```
=== I2C Bus Configuration ===
Active: Wire (SDA=18, SCL=19) @ 400kHz
Available buses: 0=Wire, 1=Wire1, 2=Wire2

=== SPI Bus Configuration ===
Active: SPI (MOSI=11, MISO=12, SCK=13) @ 4.0MHz
Available buses: 0=SPI, 1=SPI1, 2=SPI2

=== CAN Bus Configuration ===
CAN1: NORMAL @ 500kbps, up, CAN input, OBD output
CAN2: OFF
CAN3: OFF
Wired (build-time): none declared
Available buses: 0=CAN1, 1=CAN2, 2=CAN3
```

### Serial Port Status Display

```
BUS SERIAL
```
Shows:
```
=== Serial Port Configuration ===
Platform supports Serial1-Serial8

  Serial1: ENABLED @ 115200 baud [ELM327] (RX=0, TX=1)
  Serial2: disabled (RX=7, TX=8)
  Serial3: disabled (RX=15, TX=14)
  Serial4: disabled (RX=16, TX=17)
  Serial5: ENABLED @ 9600 baud (RX=21, TX=20)
  Serial6: disabled (RX=25, TX=24)
  Serial7: disabled (RX=28, TX=29)
  Serial8: disabled (RX=34, TX=35)

Use BUS SERIAL <port> ENABLE [baudrate] to enable a port
Use BUS SERIAL <port> DISABLE to disable a port
```

`[ELM327]` marks the port the ELM327 output (`OUTPUT ADD ELM327 SERIAL<n>`) is on.

### Notes

- I2C and SPI changes take effect on next reboot (use `SYSTEM REBOOT` after `SAVE`); CAN bus changes apply at once
- All sensors of a type use the selected bus (no per-sensor bus assignment)
- Bus configuration is saved to EEPROM and included in JSON exports
- A serial port can carry the console or the log (`CONSOLE TRANSPORT`, `LOG TRANSPORT`) or an output (`OUTPUT ADD`)
- Enabled serial ports register their pins with the pin registry to prevent conflicts

### ELM327 Serial Emulator

Available on boards whose `board.h` declares `SUPPORTS_ELM327`. The ELM327
emulator is an output, on a serial port or over BLE (see
[Output Configuration](#output-configuration)).

- `OUTPUT ADD ELM327 SERIAL<n>` binds it to a port; the port must be enabled first (`BUS SERIAL <n> ENABLE <baud>`)
- One serial port at a time; `OUTPUT <id> TRANSPORT SERIAL<m>` moves it, live
- The port must be its own: not the framed nRF link's, the console's or the log's
- `OUTPUT DEL <id>` removes the emulator and leaves the port enabled
- Changes take effect immediately; use `SAVE` to persist across reboots
- It answers only the inputs routed to it (`SET <pin> ROUTE <id> ENABLE`)

For full setup instructions (HM-10 wiring, phone app configuration), see
[`docs/guides/outputs/DIRECT_BLE_OBD_GUIDE.md`](../guides/outputs/DIRECT_BLE_OBD_GUIDE.md).

---

## AT Command Passthrough

Send a raw AT command to an attached serial module (HM-10, HC-05, ELM327 chip, etc.) and capture its reply, without rewiring the module to a USB-serial adapter.

### Syntax

```
AT <port> <command>
```

- `<port>` — serial port number (1–N, must already be enabled via `BUS SERIAL <port> ENABLE`)
- `<command>` — the AT string to send. Sent **raw with no CR/LF appended** (HM-10 and most BLE modules require this)

The command waits up to ~500 ms for a response, extending the window while bytes are still arriving, then prints what was received.

`AT` is refused (`ERROR: Serial<n> is in use`) on a port whose bytes belong to something else: the framed nRF52840 link (it is not an AT module, and raw bytes would break its framing), the port the `AT` command itself was typed on, or a port a `JSON IMPORT` is arriving on. A port that is a console link but idle, such as an HM-10 with no phone connected, is fine.

### Examples

```
BUS SERIAL 5 ENABLE 9600        # Bring up Serial5 at the module's baud rate first
AT 5 AT                         # Probe — HM-10 should answer "OK"
AT 5 AT+NAMEpreOBD              # Set BLE advertised name
AT 5 AT+BAUD0                   # Set HM-10 baud to 9600 (the BLE-friendly rate)
AT 5 AT+RESET                   # Reset module
```

### Notes

- The port must be active (`BUS SERIAL <port> ENABLE`) — `AT` will not auto-enable it
- HM-10 modules accept AT commands without line endings; HC-05 modules in AT mode require `\r\n` (which `AT` does not append — use a USB-serial adapter for HC-05 configuration)
- Stale bytes in the RX buffer are drained before the command is sent, so responses are not mixed with leftover module output

See [`BLUETOOTH_HARDWARE_GUIDE.md`](../guides/hardware/BLUETOOTH_HARDWARE_GUIDE.md) for module-specific AT command references.

---

## Console and Log

The **console** is where commands come in and replies go out; the **log** is
where diagnostic messages go (filtered by `LOG LEVEL` and `LOG TAG`). Each has
a **primary** and an optional **secondary** transport. Sensor data is not on
either: each output has its own transport (see [Output Configuration](#output-configuration)).

### Commands

```
CONSOLE STATUS                            # The console's and the log's transports (any mode)
CONSOLE TRANSPORT <transport>             # The console's primary
CONSOLE TRANSPORT <transport> SECONDARY   # Its secondary (NONE clears it)
LOG TRANSPORT <transport> [SECONDARY]     # The log's primary / secondary
```

**Transports:** `USB`, `SERIAL1`–`SERIAL8`, `ESP32_BT`, and `NONE` for a secondary.
`LIST TRANSPORTS` shows which are up.

The console reads commands from both of its transports and answers on the one
a command came from. If neither is usable (a serial port that was turned off),
it answers on USB, so the CLI stays reachable; a RealDash output on USB pauses
meanwhile.

A stream a RealDash or ELM327 output uses can't carry the console or the log
(one format per stream). The log stays off the framed nRF link's port, where
its text would land in the app's replies. The framed port's text channel is
always part of the console while the port is framed.

`SYSTEM RESET` keeps the console and log transports (they are part of the
link you may be using). Flashing firmware with a new configuration layout
resets them to USB + Serial1 for the console and USB for the log.

### Two ports at once

A secondary console transport lets two ports share control: a laptop on USB
and a Bluetooth module, say.

```
BUS SERIAL 7 ENABLE 9600                  # Serial7 (e.g. an HM-10 at 9600 baud)
CONSOLE TRANSPORT SERIAL7                 # The HM-10 as the console's primary
CONSOLE TRANSPORT USB SECONDARY           # USB stays a console too
SAVE
```

Back to USB only:
```
CONSOLE TRANSPORT USB
CONSOLE TRANSPORT NONE SECONDARY
SAVE
```

### Notes

- A serial port must be enabled first (`BUS SERIAL <n> ENABLE <baud>`)
- A port an output needs to itself (RealDash, ELM327) is refused; the error names the output (`OUTPUT <id> TRANSPORT` or `DISABLE` frees it)
- The transports are saved with `SAVE` and restored at boot

---

## Display Configuration

Configure display hardware and refresh rate.

**Note:** Unit preferences have moved to `SYSTEM UNITS`.

### Commands

```
DISPLAY STATUS                   # Show display hardware status
DISPLAY ENABLE                   # Enable display
DISPLAY DISABLE                  # Disable display
DISPLAY TYPE <LCD|OLED|NONE>     # Set display type (OLED: 128x64 SH1107, Feather F405 only)
DISPLAY ADDRESS <hex>            # Set LCD I2C address: 0x20-0x27 or 0x38-0x3F (next reboot)
```

### DISPLAY STATUS Output

```
=== Display Configuration ===
Status: Enabled
Type: LCD
LCD I2C Address: 0x27
```

The display redraws every 500 ms (`LCD_UPDATE_INTERVAL_MS` in `src/config.h`).
The old refresh-rate setting was removed: it was stored but never used.

For unit configuration, use `SYSTEM UNITS` commands.

### Examples

```
# Configure display hardware
DISPLAY TYPE LCD
DISPLAY ADDRESS 0x27

# View configuration
DISPLAY STATUS

# Change LCD I2C address (a PCF8574A backpack); takes effect on next reboot
DISPLAY ADDRESS 0x3F
SAVE
SYSTEM REBOOT
```

---

## System Configuration

Global configuration affecting all subsystems.

### Query System

```bash
SYSTEM STATUS            # Show all global configuration, and whether there are unsaved changes
SYSTEM DUMP              # Show complete system dump (all subsystems)
SYSTEM DUMP JSON         # Export active configuration as JSON (copy/paste)
SYSTEM DUMP REGISTRY JSON  # Export firmware catalogs as JSON (Teensy/ESP32 only)
SYSTEM PINS              # Show all pin allocations (diagnostic)
SYSTEM PINS JSON         # Every digital pin, open or what holds it (Teensy/ESP32/STM32 only)
INFO <pin>               # Query one pin (e.g., A0, CAN:0)
```

**SYSTEM STATUS** shows the number of active inputs, the ADC reference and
resolution, sea-level pressure, the sensor/alarm/display intervals, and the
log-filter and display settings.

It also shows how long preOBD's main loop has been held up at worst:

```
Longest loop pass: 0.9 ms, 446.1 ms running a command (since entering RUN)
```

The first figure is the longest pass that ran no command: how late a sensor
read or an output can be. The second is the longest pass that ran a command,
where a long reply on a slow port takes most of the time (here a `SYSTEM DUMP
JSON` over the ESP32-S3's USB port). Both start over when
the board switches between CONFIG and RUN, so to time something, switch, let it
run, then ask.

**SYSTEM DUMP** shows complete configuration including all inputs, outputs, display, and system parameters.

**SYSTEM DUMP JSON** exports the active user configuration as JSON (inputs, system settings) for backup/restore.

**SYSTEM DUMP REGISTRY JSON** exports the firmware's compile-time catalogs (available applications, sensors, units, etc.) as a single JSON object. Equivalent to calling all `LIST … JSON` commands in one round-trip.

**SYSTEM PINS JSON** lists every pin with digital I/O, for a client that offers
one for a digital sensor or a relay. `state` is `open`, `input` or `in_use`, and
`by` names what holds it. An open pin may also have a `busRole` (a bus signal it
can carry) or a `caution` (why it is a poor choice). It doesn't touch the pins,
so it can't tell whether something is wired to one:
```json
[{"pin":4,"label":"4","state":"in_use","by":"User Button"},
 {"pin":13,"label":"13","state":"open","busRole":"SPI0 SCK","caution":"On-board LED"},
 {"pin":16,"label":"A2","state":"input","by":"Engine Coolant Temperature"}]
```

**SYSTEM PINS** lists every pin the firmware holds, by category. Each entry in
the pin registry (`Registry: N`) appears exactly once; inputs are counted
separately. A RELAY action whose pin claim was refused is listed as not driven,
and anything no category names is listed under **Other Pins**:
```
=== Pin Allocation Status ===
Registry: 10 | Inputs: 3 | Actions: 2

System Pins:
  Pin  4: Button  - User Button
  Pin  5: Buzzer  - Buzzer
  Pin  7: Output  - RGB LED Red
  Pin  8: Output  - RGB LED Green
  Pin  9: Output  - RGB LED Blue

Bus Pins:
  Pin  0: Reserved  - Serial1
  Pin  1: Reserved  - Serial1
  Pin 18: Reserved  - Wire
  Pin 19: Reserved  - Wire

Input Pins:
  Pin A0: Input     - Oil Pressure (OIL)
  Pin A1: Input     - Coolant Temp (CLT)
  CAN:0: Input     - Engine RPM (RPM)

Action Pins:
  Pin 22: Output    - Action #1
  Pin 23: Output    - Action #2 (not driven)
```

**INFO <pin>** queries a specific pin to check if it's allocated:
```bash
INFO A0        # Check if pin A0 is in use
INFO CAN:0     # Check CAN virtual pin 0
INFO 22        # Check digital pin 22
```

Example output:
```
Pin A0: Input     - Oil Pressure (OIL)
```
or if available:
```
Pin 13: Available
```

**Use cases:**
- Debugging pin conflicts before adding new inputs
- Understanding current pin usage across all subsystems
- Planning hardware wiring by checking available pins
- Troubleshooting configuration errors

### Configure Global Defaults

**Default Units** — the units a new input starts in. Existing inputs keep
theirs; change one with `SET <pin> UNITS`. Factory values: C, bar, metres, km/h.
```bash
SYSTEM UNITS TEMP <C|F>                    # Temperature units
SYSTEM UNITS PRESSURE <BAR|PSI|KPA|INHG>   # Pressure units
SYSTEM UNITS ELEVATION <M|FT>              # Elevation units
SYSTEM UNITS SPEED <KPH|MPH>               # Speed units
```

**Calibration Constants:**
```bash
SYSTEM SEA_LEVEL <hPa>                     # Sea level pressure for altitude calculations
```

**Timing:** sensors are read at the rate their sensor type sets (50 ms for most), and rules are checked every 50 ms; shape an alarm's timing with the rule's debounce and warmup. The old interval setting was removed: it never changed either rate (#601). Per-output intervals are configured with `OUTPUT <id> INTERVAL`.

### Examples

```bash
# Set global defaults (set units before adding inputs)
SYSTEM UNITS TEMP F
SYSTEM UNITS PRESSURE PSI
SYSTEM SEA_LEVEL 1013.25

# View configuration
SYSTEM STATUS
SYSTEM DUMP

# Export for sharing
SYSTEM DUMP JSON

# Check pin allocations
SYSTEM PINS                # Show all pins
INFO A0             # Check if A0 is available
INFO CAN:0          # Check CAN virtual pin
```

**System Control:**
```bash
SYSTEM REBOOT                                  # Restart the device
SYSTEM RESET CONFIRM                           # Factory reset (erase config + reboot)
SYSTEM RESET CONFIG CONFIRM                    # Erase config, keep buses/serial/display, reboot
```

**System Control Examples:**
```bash
# Simple reboot
SYSTEM REBOOT

# Factory reset (requires CONFIRM for safety)
SYSTEM RESET CONFIRM                           # Erases all config except serial ports, and reboots

# Start the configuration over on a working unit
SYSTEM RESET CONFIG CONFIRM                    # Also keeps I2C/SPI/CAN buses and the display

```

**Comparison of Reset Commands:**

| Command | Clears Config? | Reboots? | Use Case |
|---------|---------------|----------|----------|
| `SYSTEM REBOOT` | No | Yes | Clean restart |
| `SYSTEM RESET CONFIRM` | Yes | Yes | Factory reset to defaults |
| `SYSTEM RESET CONFIG CONFIRM` | Yes, not the hardware setup | Yes | Start the configuration over, sensors and display still wired up |

`SYSTEM RESET CONFIRM` keeps the serial port settings (enabled ports, baud rates, framed mode) and the transport routing (which ports carry commands and data). They describe how the board is wired, and a reset sent over a Bluetooth bridge would otherwise cut the link it came over. Change them with `BUS SERIAL`.

`SYSTEM RESET CONFIG CONFIRM` erases inputs, rules, actions and settings (outputs, units, intervals, alarm acknowledge policy, SD log format, sea-level pressure, log levels) but also keeps the hardware setup: the whole `BUS` block (I2C/SPI selection and clocks, CAN buses, baud rates, CAN import mode, output enable and the ELM327 port) and the display (`DISPLAY`). SPI/I2C sensors and an LCD keep working without re-running `BUS` and `DISPLAY`.

---

### Firmware Update (Feather STM32F405)

Stage a new firmware while preOBD keeps running, then install it. Only in the
`feather_f405_ota` build, behind its bootloader ([Feather notes](../getting-started/CHOOSING_HARDWARE.md#feather-stm32f405-notes));
the plain `feather_f405` build has no `SYSTEM UPDATE`.

```bash
SYSTEM UPDATE STATUS                    # What runs, what's staged, the backup, the last result
SYSTEM UPDATE DATA <offset> <base64>    # Stage firmware.ota, a piece at a time (a tool sends these)
SYSTEM UPDATE ABORT                     # Drop a transfer or a staged firmware
SYSTEM UPDATE INSTALL                   # CONFIG mode: says what installing does
SYSTEM UPDATE INSTALL CONFIRM           # CONFIG mode: install the staged firmware (restarts)
```

Every `feather_f405_ota` build writes `firmware.ota` beside `firmware.bin`. `tools/bench/ota_usb.py`
sends it over the USB port, follows the board's replies, and can install it:
```bash
python3 tools/bench/ota_usb.py /dev/ttyACM0 update .pio/build/feather_f405_ota/firmware.ota
```
Each `DATA` line answers `UPDATE OK next=<offset>`, `UPDATE WAIT
next=<offset>` (the board is clearing flash for the transfer: send that offset
again shortly) or `UPDATE ERROR <reason> next=<offset>`; `next` is where to
carry on, so a transfer cut by a reset or a dropped cable resumes instead of
starting over. preOBD keeps running throughout, in RUN mode too: each step is
a few milliseconds, and `STATUS` shows the longest as `Longest pause`.

**Over Bluetooth**, through an nRF52840 on Serial1 in framed mode, the same
file goes through the nRF's OTA characteristics (formats in the
[GATT profile](../development/architecture/BLE_GATT_PROFILE.md#ota-firmware-updates)),
at about 10 KB/s, 40 s for a 390 KB image. The web console's
Firmware update panel sends the file and installs it. `tools/bench/ota_ble.py send
firmware.ota` sends it from a script; install with `SYSTEM UPDATE INSTALL
CONFIRM` over the same Bluetooth link or USB. A transfer resumes after a
dropped link or a reset. One transfer at a time: USB and Bluetooth share it,
so while one is moving (or moved in the last 30 s) the other is refused with
`BUSY` for a different file.

**What is checked, and when:**
- Before anything is written: that the file is for this board and fits.
- After the last byte, in the background: the whole image's SHA-256. `STATUS`
  shows `State: STAGED` when it passes; a corrupt transfer is dropped and
  `STATUS` shows `Last transfer error: BAD_IMAGE`.
- Then, in the background, preOBD copies the firmware it is running to the
  backup slot; `STATUS` says `Backup: ready` when an install can start.
- A staged firmware installs only on `INSTALL CONFIRM`: a reset or a crash
  never installs it.

**Installing** restarts into the bootloader, which writes the new firmware
(about 20 s for a 390 KB image) and starts it. **Outputs and relays are off
for that time**, including a cooling-fan relay. The new firmware confirms
itself after 30 s up, in one go: **leave it running for 30 s after
installing**, since switching off, on and cranking count as three starts.
If the Bluetooth module answered when you installed, the new firmware must
also reach it before it confirms (`STATUS` says `waiting for the Bluetooth
link` meanwhile): an update that breaks the link rolls back. If
it doesn't (it crashes, hangs or is reset first)
within three starts, the bootloader restores the previous firmware and the
configuration it had, and the next `STATUS` (and the boot log) says
`ROLLED_BACK (NOT_CONFIRMED)`. Your configuration carries over an install
unchanged; the new firmware may convert it, as after any upload.

A USB upload (`pio run -e feather_f405_ota -t upload`) always wins: the
bootloader starts whatever valid firmware is in place and never "restores"
over it.

## Mode Commands

Switch between configuration and run modes.

### Commands

```
CONFIG                           # Enter configuration mode
RUN                              # Enter run mode
```

### Mode Behavior

| Mode | Description |
|------|-------------|
| **CONFIG** | All commands enabled. Sensors continue reading but outputs may be paused. Use for setup. |
| **RUN** | Read-only and diagnostic commands work. Commands that mutate persistent state, reboot, or factory-reset are blocked. |

### Available in RUN Mode

Whole commands (no gating):

- `HELP`, `?`
- `VERSION`
- `CONFIG`, `RUN` (mode switching)
- `INFO <pin>`
- `LIST *`
- `AT *` (raw serial passthrough — diagnostic)

Specific subcommands of mixed parents (read-only verbs only — destructive siblings are blocked):

- `SYSTEM STATUS`, `SYSTEM PINS`, `SYSTEM DUMP [JSON | REGISTRY JSON]`, `SYSTEM DIAG ...`
- `LOG STATUS`, `LOG TAGS`
- `RULE LIST`, `RULE <id>`
- `ACTION LIST`, `ACTION <id>`, `ACTION <id> ON|OFF|AUTO`
- `ALARM STATUS`, `ALARM SILENCE`

### Blocked in RUN Mode

Anything that writes EEPROM, mutates active config, factory-resets, or reboots:

- All `SET *` / `CLEAR`
- `OUTPUT *` (but `OUTPUT LIST` / `OUTPUT <id>`), `DISPLAY *`, `CONSOLE TRANSPORT`, `BUS *` (but `BUS CAN [STATUS|JSON]`)
- `SAVE`, `LOAD`, `JSON`, `REBOOT`
- `SYSTEM RESET`, `SYSTEM REBOOT`, `SYSTEM SEA_LEVEL`, `SYSTEM UNITS`
- `LOG LEVEL`, `LOG TRANSPORT`
- `RULE ADD|DEL|RESET`, `RULE <id> ...` edits, `ACTION ADD|DEL`, `ACTION <id> RULE|NAME`
- `ALARM DURATION`, `ALARM SCOPE`
- `SCAN` (when applicable to the build)

Type `CONFIG` to switch to configuration mode and re-enable these.

---

## Persistence Commands

Save and load configuration to/from EEPROM or file storage.

### EEPROM Persistence

Internal persistent storage that survives reboots. Limited write cycles (~100,000).

```
SAVE                             # Save configuration to EEPROM
SAVE EEPROM                      # Save configuration to EEPROM (explicit)
LOAD                             # Load configuration from EEPROM
LOAD EEPROM                      # Load configuration from EEPROM (explicit)
```

**Note:** Use `SYSTEM RESET CONFIRM` to perform a factory reset (clears all configuration and reboots).

### File Storage (SD Card, USB, etc.)

The file storage system uses URI-style paths with optional destination prefixes:

```
SAVE [destination:]filename     # Save to file storage
LOAD [destination:]filename     # Load from file storage
```

**Destination Prefixes:**
- `SD:` - SD card storage (default if no prefix specified; currently the only destination)

**Common File Storage Examples:**

```bash
# Quick save/load (defaults to SD card)
SAVE config.json                    # Saves to SD:/config/config.json
LOAD config.json                    # Loads from SD:/config/config.json

# Named configuration backups
SAVE SD:backup_20260111.json        # Timestamped backup
SAVE SD:summer_setup.json           # Summer configuration
SAVE SD:winter_setup.json           # Winter configuration

# Absolute paths for organization
SAVE SD:/backups/backup_20260111.json
LOAD SD:/backups/backup_20260111.json
```

**Workflow Example - Configuration Backup and Restore:**
```bash
# Save current configuration before making changes
SAVE SD:backup_before_changes.json

# Make configuration changes
RULE ADD A2 OUTSIDE 65 115

# Test the changes
# If something goes wrong, restore from backup
LOAD SD:backup_before_changes.json
SAVE                                # Persist restored config to EEPROM
```

**Path Handling:**
- Relative paths (e.g., `config.json`) are auto-prefixed with `/config/`
- Absolute paths (e.g., `/data/config.json`) are used as-is
- URI prefix + path: `SD:/path/file.json` uses absolute path
- Maximum path length: 32 characters (including destination prefix)

**Error Handling:**
If a file operation fails, you'll see:
```
ERROR: Failed to save configuration
  Check: SD card inserted and formatted
  Check: Filename length < 32 characters
  Check: Destination prefix valid (SD)
```

### What Gets Saved

- All input configurations (pins, applications, sensors, names, alarms, calibrations)
- The outputs (on/off, intervals) and each input's routes
- Display type and unit preferences
- System parameters (sea level pressure, intervals)

### Best Practices

- Save after completing all configuration changes (not after each command)
- EEPROM has ~100,000 write cycles - avoid excessive saves
- Use SD file storage for archival and sharing configurations
- Create timestamped backups: `SAVE SD:backup_20260109.json`
- Test loaded configurations before persisting to EEPROM

---

## Query Commands

View system status and configuration.

### Help System

The help system is hierarchical and organized by category:

```
HELP                             # Show category overview
HELP <category>                  # Show detailed help for category
HELP QUICK                       # Show compact command reference
?                                # Alias for HELP
```

**Available Categories:**
- `HELP LIST` - Discovery commands (list inputs, applications, sensors)
- `HELP SET` - Input configuration (application, sensor, names, units, alarms, calibration)
- `HELP CONTROL` - Input control (enable, disable, clear, info)
- `HELP OUTPUT` - Outputs, their ids, and routes
- `HELP BUS` - I2C / SPI / CAN / serial bus selection
- `HELP DISPLAY` - Display settings (LCD)
- `HELP CONSOLE` - Console and log transports (where commands, replies and the log go)
- `HELP SYSTEM` - System configuration (units, sea level, intervals, diagnostics)
- `HELP CONFIG` - Persistence and modes (save, load, version)
- `HELP EXAMPLES` - Worked examples

**Examples:**
```
HELP                            # Show all categories
HELP SET                        # Show all SET commands
HELP SYSTEM                     # Show SYSTEM commands
HELP QUICK                      # Show compact reference
```

### INFO Command

Query detailed information about configured inputs.

```
INFO <pin>                       # Show complete input configuration and current value
INFO <pin> CALIBRATION           # Show calibration parameters and equations
INFO <pin> ALARM                 # Show alarm configuration and current status
```

**INFO <pin>** displays:
- Application type and sensor type
- Current sensor value (raw and converted)
- Display name and units
- Alarm thresholds (if configured)
- Pin assignment

**INFO <pin> CALIBRATION** displays:
- Active calibration method (Steinhart-Hart, Beta, lookup table, linear, etc.)
- Calibration coefficients or table data
- Conversion equations

**INFO <pin> ALARM** displays the input's canonical alarm **Rule** — the same
record `SET <pin> ALARM` writes — in the `RULE LIST` row format:
- Condition and thresholds, in the input's display units
- Severity and live rule state (`WARMUP` / `READY` / `ACTIVE` / `PARKED`)
- Warmup and debounce times, plus time in the current state
- Any Actions the alarm Rule drives

If the input has no alarm Rule, it says so and points at `SET <pin> ALARM`. Other
Rules watching the same input (warnings, control-only rules) are listed by
`RULE LIST`.

**Examples:**
```
INFO A2                          # Show complete coolant temp sensor info
INFO A2 CALIBRATION              # Show calibration coefficients
INFO A2 ALARM                    # Check alarm status
```

### Other Query Commands

```
VERSION                          # Show firmware version
LIST INPUTS                      # Show all configured inputs
LIST APPLICATIONS                # Show available application types
LIST SENSORS                     # Show sensor categories
LIST SENSORS THERMISTOR          # Show thermistor sensors
LIST SENSORS TEMPERATURE         # Show all temperature sensors
```

`VERSION` also says why the board last restarted, e.g. `Last reset: power-on`.
After an unexpected restart by the watchdog (the firmware froze), Teensy 4
boards add what it was doing and where:

```
Last reset: WATCHDOG in SD (SRSR 0x10 WRSR 0x2), hung at PC 0x6000F69A LR 0x22FB7 after 812 s
```

`in SD` names the slow operation in progress (`SD`, `EEPROM`, `BOOT` during
startup, `LOOP` for everything else). The PC is the code that was stuck; please
include this line when reporting an unexpected restart. Developers can map it to
a function with `tools/watchdog_bench.py where 0x6000F69A`.

On the ESP32-S3 and the STM32, `VERSION` also shows memory use since boot. The
ESP32-S3's line:

```
RAM: heap 286172 B; free 188248 (min 183724, largest block 172020); loop stack 8192, min free 5640 B
```

`min` is the least heap that has been free at any time, `largest block` the
biggest single piece available now, and the last figure the least stack the main
loop has had left.

**Note:** For complete system dumps, use `SYSTEM DUMP` or `SYSTEM DUMP JSON` (see [System Configuration](#system-configuration)).

---

## Diagnostics

```
SYSTEM DIAG                  # Run all diagnostics (integrity + hardware + inputs)
SYSTEM DIAG INTEGRITY        # Validate the firmware's command tables
SYSTEM DIAG HW               # Probe configured peripherals (SD card, display, buses, ...)
SYSTEM DIAG INPUTS           # Per-input fault detection (open / short / out of range)
SYSTEM DIAG INPUTS VERBOSE   # Same, with the raw evidence for each verdict
SYSTEM DIAG PINS             # Sweep all analog pins with live raw/voltage readings
```

`SYSTEM DIAG PINS` is the quickest way to find which pin a sensor is actually
wired to. `SYSTEM DIAG INPUTS` explains why an input reads `ERROR` or `NaN`.
A `FAIL` from `SYSTEM DIAG INTEGRITY` indicates a firmware bug — please file an
issue with the output. All `SYSTEM DIAG` commands work in both CONFIG and RUN mode.

Developer bench builds (built with `-D INCLUDE_WATCHDOG_STALL=1`, never in a
release image) also have `SYSTEM DIAG WATCHDOG STALL <ms> [SCOPE <ms>]`. It stops
feeding the watchdog for `<ms>` (optionally inside a widened watchdog scope)
to check that it still resets the board: after 2 s in RUN, 8 s in CONFIG. It
resets the board on purpose. `tools/watchdog_bench.py stall` runs the checks.

---

## Quick Reference Examples

### Complete Setup Workflow

```
CONFIG
SYSTEM UNITS TEMP F
SET 6 CHT MAX6675
SET A0 OIL_TEMP GENERIC_NTC_BETA
SET A0 CAL BETA 2490 3950 10000 25
SET A2 COOLANT_TEMP VDO_120C_TABLE
SET A3 OIL_PRESSURE GENERIC_PRESSURE_150PSI
SET A6 PRIMARY_BATTERY VOLTAGE_DIVIDER
RULE ADD A2 OUTSIDE 60 120
RULE ADD A3 OUTSIDE 0.5 7.0
BUS CAN CAN1 ENABLE
OUTPUT ADD OBD CAN1
SAVE
RUN
```

### Change Output Intervals

```
CONFIG
OUTPUT 3 INTERVAL 1000      # The SD log (its id from OUTPUT LIST): a row every second
OUTPUT 2 INTERVAL 50        # A RealDash output: the fastest allowed
SAVE
RUN
```

### Add Custom Calibration

```
CONFIG
SET A0 OIL_TEMP GENERIC_NTC_STEINHART
SET A0 CAL STEINHART 2490 1.129e-3 2.341e-4 8.775e-8
SAVE
RUN
```

### Configure Hall Speed Sensor

```
CONFIG
SET 2 VEHICLE_SPEED HALL_SPEED
SET 2 CAL SPEED 100 2008 3.73 2000 300
SET 2 ABBR SPEED
SAVE
RUN
```

---

## Pin Notation

| Type | Format | Examples |
|------|--------|----------|
| Digital | Number | `0`, `1`, `6`, `13` |
| Analog | A + Number | `A0`, `A1`, `A6`, `A15` |
| I2C | `I2C:<n>` | BME280 and other I2C sensors (`I2C:0`, `I2C:1`, ...) |
| CAN import | `CAN` / `CAN:<n>` | `SET CAN <pid>` imports a PID; `CAN:0` addresses it afterwards |
| SPI CS | Number | Use any digital pin for chip select |

---

## Error Messages

If a command fails, you'll see helpful error messages:

```
ERROR: Unknown output 'CANBUS'

ERROR: SET requires CONFIG mode
  Type CONFIG to enter configuration mode
```

Most errors include a usage line or a hint pointing to the `LIST` command that shows valid values.

---

## See Also

- **[Quick Reference](../getting-started/QUICK_REFERENCE.md)** - Command cheat sheet
- **[Advanced Calibration Guide](../guides/configuration/ADVANCED_CALIBRATION_GUIDE.md)** - Custom sensor calibration
- **[Alarm System Guide](../guides/configuration/ALARM_SYSTEM_GUIDE.md)** - Alarm state machine
- **[CONFIG/RUN Mode Guide](../guides/configuration/CONFIG_RUN_MODE_GUIDE.md)** - Configuration workflow

