# JSON Configuration Guide

preOBD can export its whole configuration as JSON and import it again. Use it to:

- **Back up** a working setup before you change things
- **Restore** a setup after a factory reset or on a replacement board
- **Keep several setups** on an SD card (street, track, dyno) and swap between them
- **Edit in bulk** — change a file on your computer instead of typing many commands

> **Board support:** JSON export/import is available on Teensy 3.6/4.0/4.1, the
> Feather STM32F405 and ESP32-S3. It is left out of the Arduino Mega build to fit its flash and RAM.
> SD card save/load additionally needs an SD card (built in on Teensy 4.1).

## Table of Contents
- [Export](#export)
- [Import](#import)
- [SD Card Backup and Restore](#sd-card-backup-and-restore)
- [File Format](#file-format)
- [Things to Know](#things-to-know)
- [For Developers](#for-developers)

---

## Export

```
SYSTEM DUMP JSON
```

Prints the complete active configuration as JSON. Copy it from the serial
terminal into a file. It works in both CONFIG and RUN mode.

(`SYSTEM DUMP REGISTRY JSON` is different: it exports the firmware's built-in
catalog of sensors, applications and units, not your configuration.)

---

## Import

In CONFIG mode:

```
JSON IMPORT
```

then paste the JSON and finish with a line containing only:

```
END JSON
```

The imported configuration takes effect immediately but is **not saved** until
you run `SAVE`. Check it first with `LIST INPUTS`, `RULE LIST` and `OUTPUT LIST`.

Tools that send the file programmatically can use `JSON IMPORT <byte-count>` and
stream exactly that many bytes, with no `END JSON` line. Wait for the reply
`Ready for <n> bytes` before sending them.

An import belongs to the link it was started on (USB, a serial port or
Bluetooth). Commands from the other links keep working while it runs. A
second import is refused (`ERROR: JSON import already in progress on <link>`),
and the import never changes the settings of the serial port it arrives on.
It is cancelled if its link stops being a console link, and ends after 45 s
with no data.

---

## SD Card Backup and Restore

```
SAVE SD:mycar.json          # write the configuration to the SD card
LOAD SD:mycar.json          # read it back (then SAVE to keep it)
```

- `SAVE` / `LOAD` on their own (or with `EEPROM`) use the internal EEPROM, as usual.
- A filename without a prefix goes to the SD card: `SAVE mycar.json`.
- A relative name is stored under `/config/` on the card; start it with `/` to
  choose the folder yourself (`SAVE SD:/backups/2026-09.json`).
- Paths are limited to 32 characters including the `SD:` prefix.

**Backup and restore workflow:**

```
CONFIG
SAVE SD:before_changes.json     # backup
... make changes, test them ...
LOAD SD:before_changes.json     # didn't work out: restore
SAVE                            # make the restored config permanent
RUN
```

---

## File Format

The file is a single JSON object. `SYSTEM DUMP JSON` on your own board is the
best reference; the overall shape is:

```json
{
  "schemaVersion": 1,
  "mode": "runtime",
  "firmware": { "version": "0.13.0-beta", "platform": "...", "env": "...", "maxInputs": 40, "...": "..." },
  "system": {
    "outputs":   [ { "id": 0, "format": "OBD", "transport": "CAN1", "enabled": true },
                   { "id": 1, "format": "ELM327", "transport": "BLE", "enabled": true },
                   { "id": 2, "format": "CSV", "transport": "SD", "enabled": true, "interval": 5000, "csv": "WIDE" } ],
    "alarm":     { "enabled": true, "silenceSeconds": 30, "silenceLed": false },
    "display":   { "enabled": true, "type": "LCD", "address": "0x27",
                   "defaultUnits": { "temperature": "CELSIUS", "pressure": "BAR", "elevation": "METERS", "speed": "KPH" } },
    "constants": { "seaLevelPressure": 1013.25 },
    "buses":     { "i2c": 0, "spi": 0, "...": "...",
                   "can": [ { "bus": 0, "mode": "NORMAL", "baudrate": 500000, "input": true } ],
                   "canPollMs": 50 },
    "serial":    { "ports": [ { "port": 1, "enabled": true, "baudrate": 9600, "framed": false } ] },
    "console":   { "transport": "USB", "secondary": "SERIAL1" },
    "log":       { "transport": "USB", "secondary": "NONE",
                   "consoleLevel": "INFO", "debugLevel": "WARN", "enabledTags": "0xFFFFFFFF" }
  },
  "inputs": [
    {
      "idx": 0,
      "pin": 16,
      "pinLabel": "A2",
      "abbr": "ECT",
      "name": "Engine Coolant Temperature",
      "app": "COOLANT_TEMP",
      "sensor": "VDO_120C",
      "units": "CELSIUS",
      "alarm": { "ruleId": 0, "min": -1.0, "max": 100.0 },
      "enabled": true,
      "displayEnabled": true,
      "routeMask": 31
    }
  ],
  "rules": [
    { "id": 0, "input": 16, "condition": "OUTSIDE", "severity": "ALARM",
      "limitLo": -1.0, "limitHi": 100.0, "hysteresis": 0.0,
      "warmupMs": 60000, "debounceMs": 500, "enabled": true }
  ],
  "actions": [
    { "id": 0, "type": "RELAY", "target": 23, "rule": 1, "name": "Cooling Fan",
      "invert": false, "failsafe": "ON" }
  ]
}
```

### Outputs and the alarm

`system.outputs` is the output table (`OUTPUT LIST`): each output's `id`,
`format`, `transport` and `enabled`, plus `interval` for CSV and RealDash and
`csv` (`LONG` or `WIDE`) for the CSV output on SD. On import the array
**replaces** the table, ids kept: an output it leaves out is deleted, as
`OUTPUT DEL` would.

- A record this board can't hold is skipped with a NOTE: an id past its
  `MAX_OUTPUTS`, a duplicate id, a format the build lacks, a transport the
  format can't use.
- An enabled output that couldn't run on the file's own settings is imported
  switched off with a NOTE: two outputs on one stream, RealDash or ELM327 on a
  stream the console or log uses, a port that is off or framed, OBD on a bus
  that is off or `LISTEN` or that CAN input reads (one job per bus). The rest of the file still imports.
- Without an `inputs` array in the same file, an id that now means a different
  output is routed to every input (as `OUTPUT ADD` does); with one, the
  inputs' `routeMask` decides.
- Changes apply at once: outputs start, stop and move, and buses change rate
  or mode.

`system.console` (`transport`, `secondary`) is exported for information only:
an import never moves the console, which could cut the link the import
arrives on. `system.log` carries `consoleLevel`, `debugLevel` and
`enabledTags`, which import, and its `transport` and `secondary`, which are
export-only too.

`system.buses.can` has one entry per CAN bus: `mode` (`OFF`, `NORMAL`,
`LISTEN`), `baudrate`, and `input` (`true` on the bus CAN input reads). On
import it replaces the CAN settings: a bus it leaves out is off.

`system.buses.canPollMs` is `BUS CAN POLL`: the least time between CAN input
polling rounds, 50 to 1000. Left out, it keeps the current value. A value out
of range or not a whole number keeps it too, with
`NOTE: buses.canPollMs out of range (50-1000); kept <current>`.

`system.alarm` is the built-in alarm output: `enabled` (`ALARM ENABLE|DISABLE`)
and its acknowledgement policy (`ALARM DURATION`, `ALARM SCOPE`).

A file saved by older firmware (an `outputs` object keyed by name, the
`canInputBus`-style bus keys, `outputMask` on inputs) is not read: those keys
are ignored.

### Inputs

| Field | Meaning |
|-------|---------|
| `pin` | The board's pin number. **This is what import uses** — see [Things to Know](#things-to-know) |
| `pinLabel` | The pin as you'd type it (`A2`, `I2C:0`, `CAN:0`). Import checks that an analog label (`A2`) is that analog pin on this board; otherwise informational |
| `app`, `sensor` | Application and sensor names, as in `SET <pin> <app> <sensor>` |
| `units` | Display units |
| `abbr`, `name` | Short (LCD) and full labels |
| `enabled`, `displayEnabled` | Input on/off; shown on the LCD or not |
| `routeMask` | Which outputs this input is routed to: bit *n* is output *n* (`OUTPUT LIST`), as `SET <pin> ROUTE` sets them |
| `divider` | Voltage-divider ratio, present only when one is set (`SET <pin> DIVIDER`) |
| `obd2` | `{ "pid", "length" }` when the input reports as an OBD-II PID |
| `alarm` | Read-only summary of the input's alarm Rule — edit the `rules` array instead |
| `calibration` | Present only for a custom calibration — see below |

### Custom calibration

A custom calibration looks like this:

```json
"calibration": {
  "type": "THERMISTOR_BETA",
  "source": "CUSTOM",
  "params": { "biasResistor": 2490, "beta": 3950, "r0": 10000, "t0": 25 }
}
```

| `type` | `params` |
|--------|----------|
| `THERMISTOR_STEINHART` | `biasResistor`, `steinhartA`, `steinhartB`, `steinhartC` |
| `THERMISTOR_BETA` | `biasResistor`, `beta`, `r0`, `t0` |
| `THERMISTOR_TABLE`, `PRESSURE_TABLE` | `biasResistor` |
| `PRESSURE_POLYNOMIAL` | `biasResistor`, `polyA`, `polyB`, `polyC` |
| `LINEAR` | `voltageMin`, `voltageMax`, `outputMin`, `outputMax` |
| `VOLTAGE_DIVIDER` | `r1`, `r2`, `correction`, `offset` |
| `RPM` | `poles`, `pulleyRatio`, `calibrationMult`, `timeoutMs`, `minRPM`, `maxRPM` |
| `SPEED` | `pulsesPerRev`, `tireCircumferenceMm`, `finalDriveRatio`, `calibrationMult`, `timeoutMs`, `maxSpeedKph` |
| `CAN_IMPORT` | `sourceCanId`, `sourcePid`, `dataOffset`, `dataLength`, `isBigEndian`, `scaleFactor`, `offset`, `timeoutMs` |

`source` must be `"CUSTOM"` for the parameters to apply (`"PRESET"` means "use the
sensor's built-in calibration"), and `type` must match the calibration type of the
input's sensor.

Some calibrations can **only** be set through JSON: the battery voltage divider
resistors (`VOLTAGE_DIVIDER` — `r1`, `r2`, `correction`, `offset`) and custom CAN
frame decoding (`CAN_IMPORT`). The others can also be set with `SET <pin> CAL ...`.

### Rules

| Field | Meaning |
|-------|---------|
| `id` | Rule id (referenced by actions) |
| `input` | The **pin number** the Rule watches |
| `condition` | `ABOVE`, `BELOW` or `OUTSIDE` |
| `severity` | `NONE`, `INFO`, `WARNING` or `ALARM` (default `NONE`) |
| `limitLo`, `limitHi` | Limit (`ABOVE`/`BELOW` use `limitLo`), or the band for `OUTSIDE` — in base units (°C, bar, ...) |
| `hysteresis` | Hysteresis band width |
| `warmupMs`, `debounceMs` | Warmup after arming, and how long the condition must hold (max 65535 ms) |
| `enabled` | `false` = parked |
| `warnLo`, `warnHi` | `ALARM` rules only: a number sets the warning edge, `null` means no warning tier, and leaving the key out means automatic |

`warmupMs` can only be changed through JSON; `debounceMs` also through `RULE <id> DEBOUNCE <ms>`.

### Actions

| Field | Meaning |
|-------|---------|
| `id` | Action id |
| `type` | `RELAY` |
| `target` | Output pin |
| `rule` / `rules` | The Rule id it follows, or an array of ids when it follows several; leave out for manual-only |
| `name` | Optional label |
| `invert` | Active-low output |
| `failsafe` | `ON` or `OFF` — state when the Rule's sensor fails |

---

## Things to Know

- **All or nothing.** The import checks the whole file before it changes
  anything. If any check fails, each problem gets its own `ERROR:` line, then
  `ERROR: Config not imported; nothing was changed`, and the board keeps its
  configuration exactly as it was. One input, rule or action the board refuses
  refuses the whole file.
- **A file imports only on the board type it came from.** Pins are board pin
  numbers: `A2` is pin 16 on a Teensy 4.x but a different number on another
  board. Every file must carry `firmware.platform` (every `SYSTEM DUMP JSON`
  does) and it must name this board, or the file is refused. A hand-written
  file needs it too: `"firmware": {"platform": "TEENSY40"}` (`VERSION` and
  `SYSTEM DUMP JSON` show this board's name). Every input pin and every `RELAY`
  target must also exist on this board, and an input whose `pinLabel` is an
  analog name (`A14`) must be on that analog pin here; each one that doesn't is
  named in an `ERROR: Pin <n> ...` line.
- **Pins are checked against everything that holds them**: running buses and
  serial ports (the one the import arrives over included), the SD card's chip
  select, built-in pins, the buses the file itself selects, the file's other
  inputs and its `RELAY` targets. A bus or port the file turns off keeps its
  pins until the reboot, so an input on them is refused until then. A pin an
  old relay used is free for the file's input when the file replaces the
  actions.
- **Missing sections are left alone.** A file with only `inputs` leaves the
  system settings, Rules and Actions as they were.
- **An `inputs` array replaces all inputs**, just as a `rules` or `actions` array
  replaces that whole table. Inputs that aren't in the file are removed, so
  restoring a backup gives you exactly the inputs it had. Even an empty
  `"inputs": []` removes every input.
- **Rules and actions must still have what they follow.** Every Rule must watch
  an input the result has (the file's inputs, or the current ones if the file
  has none), and every Action must follow Rules the result has. A file with
  inputs but no `rules` keeps the current Rules, so it is refused if it drops
  an input one of them watches.
- **Serial ports take effect after `SAVE` and a reboot**, as `BUS SERIAL <n>
  BAUDRATE` does. A port that is running and carries commands keeps its
  settings, since the import may be arriving over it; a `NOTE:` names it, and
  `BUS SERIAL` changes it.
- **Log levels and tags** (`log`: `consoleLevel`, `debugLevel`, `enabledTags`) apply straight away. The `console` and `log` transports are export-only: an import never moves them, since that could cut the link the import arrives on (use `CONSOLE TRANSPORT` / `LOG TRANSPORT`).
- **Missing fields take defaults**, so an older export still imports on newer firmware.
- **`schemaVersion` must be 1** and `mode` must be `"runtime"`; anything else is refused.
- **Import doesn't save.** Run `SAVE` afterwards.

---

## For Developers

Changing the configuration format (adding fields, calibration types, or
bumping the schema version) is covered in the contributor checklist:
[JSON_SCHEMA_CHANGES.md](../../development/JSON_SCHEMA_CHANGES.md). The code lives in
`src/config/json_config.cpp` and `src/rules/rules_json.cpp`.

## See Also

- [Serial Commands Reference](../../reference/SERIAL_COMMANDS.md#persistence-commands) — `SAVE` / `LOAD`
- [EEPROM Structure](../../development/architecture/EEPROM_STRUCTURE.md) — how the configuration is stored internally
