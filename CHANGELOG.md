# Changelog

All notable changes to preOBD will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.20.0-beta] - 2026-12-31

### Added
- [Sensor lookup page](https://preobd.github.io/preOBD/sensors.html): type the part number, car or name of your sensor and it shows which one to pick
- `MEGASQUIRT`, `MAXXECU` and `AEMNET` (AEM) outputs (`OUTPUT ADD MEGASQUIRT CAN<n>`, on a 500 kbit/s bus) send preOBD's sensors as that ECU's CAN broadcast, for gauges and dashes with a setting for it; on MegaSquirt, oil pressure is generic sensor 1. Not yet tried on a real gauge; available on every board except the Mega. `BUS CAN JSON` lists the CAN formats a board has (`caps.formats`)
- `COIL_RPM` sensor: engine RPM from a 12 V tach output, set with the number of cylinders (`SET <pin> CAL COIL 4`). Tested with simulated pulses only; don't connect an ignition coil directly
- 13 more senders: VDO 3 and 16 bar pressure, four more VDO temperature curves, VDO dual-station temperature and pressure senders, and Stewart-Warner 15, 100 and 150 PSI. `VDO_25BAR` now covers VDO's 28 bar senders too
- `SYSTEM PINS JSON`: every digital pin, whether it is open and what holds it

### Changed
- Sensors are listed once per resistance curve, under a plain name with a description. Names ending in `_TABLE`, `_CURVE`, `_STEINHART` or `_BETA` lose the ending (`VDO_120C_TABLE` is now `VDO_120C`), the three `GENERIC_NTC_…` entries are one `GENERIC_NTC` that takes `CAL BETA` or `CAL STEINHART`, `BOSCH_NTC_M12` is `BOSCH_NTC_2K5`, and `AEM_30_2130_150` is `GENERIC_PRESSURE_150PSI`. The old names no longer work: an input saved with one isn't read until you set its sensor again and `SAVE`, and a JSON backup that uses one needs the new name
- Alternator (W-phase) RPM is averaged over two engine turns: steadier at idle and quicker to follow the revs
- Web console: improvements and bug fixes
- Teensy and Feather STM32F405: startup is 2 s faster when no computer is connected over USB, as in a car. With a computer it still waits up to 3 s for a terminal

### Fixed
- `JEEP_4_0_OIL_GAUGE`, `JEEP_CJ_OIL_THIN`, `JEEP_CJ_OIL_DEEP`, `SMITHS_OIL_PRESSURE_BP` and `SW_OIL_PRESSURE` read the right pressure; before, they read 14.5 times too high, so a low oil pressure alarm could not sound. The Jeep 4.0L sender also read backwards, high with the engine off
- `JEEP_4_0_TEMP_GAUGE` and `JEEP_RENIX_CTS` match the Jeep service manuals; before, at normal engine temperature the 4.0L gauge sender read about 20 °C too high, and the Renix sensor up to 80 °C
- `SMITHS_TT6811_TEMP` (Mini, MG, Triumph) follows the engine as it warms up, from 2.5 °C; before, it showed 70 °C until the coolant passed that
- `VDO_200C` (cylinder temperature) reads from 10 to 250 °C on VDO's full table; before, it stopped at 60 and 200 °C, and in between read up to 5 °C low or 2.5 °C high
- `VDO_2BAR`, `VDO_5BAR` (the default for oil pressure) and `VDO_10BAR` read the right pressure; before, their formula versions read far too high (about 99 bar at rest on the 5 bar sender), so a low oil pressure alarm could not sound
- A sensor with its own bias resistor value (`CAL BIAS`) keeps reading after a reboot; before, sensors that use a curve table read nothing until they were set again
- `INFO <pin> CALIBRATION` shows the Beta equation's T0 in °C, not K
- nRF52840: a phone or browser that connects while the board is off or restarting gets through once the board is back, without having to reconnect
- A mistyped number in a command is refused, not cut short or read as 0; before, `ALARM MAX 12O` set a limit of 12 and `SET CAN 268` imported PID 12
- A mistyped pin, rule id or action id is refused; before, `SET D5 …` set up pin 0, and `RULE DEL x` or `ACTION DEL x` deleted rule or action 0
- Mega: alternator (W-phase) RPM works on its default settings (12 poles, 3:1); before, it showed an error unless you had set your own with `CAL RPM`
- Mega: commands longer than 9 words are read whole; before, a long `RULE ADD` lost its last words without an error (a rule set to `NONE` or `INFO` became an `ALARM`), and `CAL RPM` and `CAL SPEED` were refused with a multiplier
- Engine RPM and Fuel Pressure are offered when you add an input in the web console; before, they could only be set by typing the command
- `MPX5700AP` and `MPX4250AP` read true to their datasheets; before, the MPX5700AP read about 13 kPa (1.9 psi) high at normal air pressure, and the MPX4250AP up to 5 kPa high near 250 kPa, where it could also show a fault

## [0.19.0-beta] - 2026-12-23

### Added
- Feather STM32F405: optional firmware updates over USB or Bluetooth (through the nRF52840), using a second build, `feather_f405_ota`, with its own bootloader. The old firmware keeps running while the new one is sent and checked, and comes back with its configuration if the new one doesn't start properly. Outputs and relays are off for about 20 s during the install, and switching a board between the two builds resets its configuration
- `SYSTEM STATUS` shows the longest pass of the main loop, and `VERSION` on the ESP32-S3 shows free heap and stack

### Changed
- Float switches are set up as `FLOAT_SWITCH_NO` (closes on low level) or `FLOAT_SWITCH_NC` (opens on low level, so a broken wire sounds the alarm) instead of with a build flag, and show OK/LOW on the display. An input saved as `FLOAT_SWITCH` is not read until you set it again and `SAVE`, and a JSON backup that uses that name is refused
- New Engine RPM and Fuel Pressure inputs are shown on the display by default

### Fixed
- A thermocouple module that is missing or has lost its data wire reads as a fault instead of a steady 0 °C, which kept its over-temperature alarm from ever sounding. A MAX6675 whose data wire is shorted to ground still reads 0 °C
- A thermocouple with no SPI bus running shows `NO BUS` in `SYSTEM DIAG INPUTS` and no longer fills the console with errors
- A BME280 that briefly loses power recovers on its own; before, it could report false values (about 0.67 bar and 3,300 m) until a reboot
- `SYSTEM DIAG INPUTS` no longer calls a BME280 an open thermocouple: it says whether the bus is selected and the chip answers
- ESP32-S3: SD logging and `SAVE <file>.json` work with a wired SD card module, and pulling the card stops the log; before, no file could be created
- ESP32-S3: OBD-II readings that take several CAN frames (boost, EGT, run time) are reliable; before, more than a third of the replies could be lost
- SD logging starts at once on a card with many logs; before, everything waited (about 6 s with 250 logs on an ESP32-S3)
- A sensor is refused on a pin it can't use, such as an analog sender on a digital-only pin; before, it was accepted and could show a made-up reading. One already saved that way is named at boot
- An input whose saved sensor isn't in the firmware shows `---` and no longer sets off alarms on a reading of 0 it never took
- Adding a sensor whose bus is selected but not running tells you to `SAVE` and reboot, not to select the bus again
- A console port that receives its own output (TX wired to RX, or a device that echoes) no longer makes the board reset over and over

## [0.18.0-beta] - 2026-12-07

### Added
- ESP32-S3: the ELM327 emulator runs on the built-in Bluetooth (`OUTPUT ADD ELM327 ESP32_BT`), which now presents itself like an HM-10, so phone OBD apps connect with no Bluetooth module; it carries the emulator or the command line, one at a time
- `SYSTEM STATUS` says whether there are unsaved changes (`Unsaved changes: yes|no`): it compares the configuration with what the next boot would load, so changing a setting and changing it back reads as saved; Bluetooth clients get the same answer from the status frame and `SYSTEM DUMP JSON` (not on the Mega)

### Changed
- `RULE LIST`, `RULE <id>` and `INFO <pin> ALARM` show limits, hysteresis, warning edges and the live reading in base units (°C, bar, ...) with the base unit's label, the same units the commands take, so a row can be typed back in as it reads
- `LIST PIDS JSON` gives each PID the application `SET CAN` would give it (`"application"`, `null` for none), so a client can tell which imported values get a default alarm before importing them
- Console text no longer uses the memory the Mega and the Teensy 4 are short of: on the Mega the 64 KB of flash that tables and strings must fit in goes from 34 B to 34.9 KB free, and on Teensy 4 the stack gains about 40 KB (teensy41 44 KB → 84 KB, teensy40 83 KB → 123 KB)

### Fixed
- ESP32-S3: the built-in Bluetooth command line takes commands from devices that don't pair first, such as a Mac, and long replies arrive whole; before, every command from a Mac was refused and a `SYSTEM DUMP JSON` arrived garbled (measured: 10 of 10 intact at 10 KB, from about 3.5 KB of 5 KB before)
- ESP32-S3: the status LED is the DevKitC-1's on-board RGB pixel and lights; before, the LED never lit
- ESP32-S3: `SAVE` keeps the configuration across a reboot; before, it reported success but wrote nothing, so every boot started from defaults
- `SYSTEM DUMP JSON` writes rule limits, hysteresis, alarm and warning values and the sea-level pressure with every digit they need, so a value read from it and sent back sets exactly what was there; before, 80 psi (5.5157957 bar) came back as 5.51580 and the configuration then read as changed
- A long console reply over Bluetooth no longer stops the outputs while it is sent: the `SYSTEM DUMP JSON` the app sends on connect used to leave a gap of about 2 seconds in every output (CAN, OBD answers, SD log); measured on the bench, a PREOBD output at 50 ms kept the same spacing during the dump as at rest (`BUS SERIAL 1` shows the reply queue's use)
- SD logging on the Feather STM32F405 no longer overwrites earlier log files or drops values from rows: the card now runs at 6 MHz, a card read or write that fails is repeated (`SYSTEM SD` shows the count as `retries`), and on every board a new log never replaces an existing file, even when the card can't be read; measured on the bench, 9 of 20 restarts damaged a log before and none after

## [0.17.0-beta] - 2026-11-17

### Added
- A `PREOBD` output (`OUTPUT ADD PREOBD CAN<n>`) broadcasts every input on CAN IDs 0x500-0x508 for gauges and dashes that read a DBC, with the DBC published in `docs/can/preOBD.dbc`; available on every board except the Mega
- A `HALTECH` output (`OUTPUT ADD HALTECH CAN<n>`, on a 1 Mbit/s bus) sends preOBD's sensors as a Haltech ECU's CAN broadcast, so a gauge or dash made for a Haltech ECU shows them with no setup; available on every board except the Mega
- RealDash can connect over Bluetooth LE through the nRF52840 link (`OUTPUT ADD REALDASH BLE`), instead of ELM327 over BLE; it needs the updated nRF firmware
- `SET CAN` gives a standard OBD-II PID its application (0x0C Engine RPM, 0x05 coolant, 0x70 boost as `BOOST_PRESSURE` in gauge pressure, ...), so the CAN outputs carry inputs imported from the car's network; `SET CAN:<n> APPLICATION` can pick another application the PID can carry, converting between absolute and gauge pressure
- The rate at which CAN input asks the ECU is a setting (`BUS CAN POLL`, 50-1000 ms), so a scan tool on the same plug gets room
- The Relay Control Guide explains how to wire a relay so it stays off while preOBD starts or resets (pull resistor, 3.3 V relay modules, NO or NC contact, pins to avoid)

### Changed
- Outputs have ids and their own transport, and inputs are routed to them: `OUTPUT ADD <format> <transport>` adds as many as you like (CSV or RealDash on several streams, beside an SD log), and `OUTPUT LIST`, `OUTPUT <id> ENABLE|DISABLE|INTERVAL|TRANSPORT`, `OUTPUT DEL <id>`, `SET <pin> ROUTE` and `ALARM ENABLE|DISABLE` replace `OUTPUT <name> …`, `OUTPUT STATUS`, `LIST OUTPUTS`, `SET <pin> OUTPUT`, `OUTPUT Alarm` and `BUS SERIAL <n> ELM327`; outputs that would mix formats on one stream are refused with the reason, and the JSON `outputs` is now an array
- `CONSOLE TRANSPORT`/`CONSOLE STATUS`, `LOG TRANSPORT` and `LOG LEVEL CONSOLE|DEBUG` replace `TRANSPORT` and `LOG LEVEL CONTROL|DATA`
- Each CAN bus has one set of settings and does one job, and changes apply without a reboot: `BUS CAN <bus> ENABLE|LISTEN|DISABLE|BAUDRATE` and `BUS CAN <bus> INPUT` replace `BUS CAN INPUT|OUTPUT|BAUDRATE|NONE`
- Rules and relays no longer chatter or drop out: a rule waits its debounce before clearing as well as before tripping, its warning included (set it with `RULE <id> DEBOUNCE <ms>` or `RULE ADD … DEBOUNCE <ms>`; RPM, speed and throttle rules now default to 250 ms); a sensor dropout shorter than 2 seconds is ridden out, and a relay goes to its failsafe after 2 seconds of bad readings instead of on the first; a `FAILSAFE ON` relay (a cooling fan) starts on at boot and stays on until its rule has a reading it trusts, shown as `FAILSAFE` in `ACTION LIST`
- An absolute pressure sensor (MPX4250AP, MPX5700AP) on a gauge application such as boost or oil pressure now reads gauge pressure, 0 at rest, instead of about 1 bar more; a gauge sender on `MAP_PRESSURE` now reads absolute; and every pressure on an OBD-II PID is sent in that PID's reference
- An MCP2515 is set in `wiring.ini` (`CAN_CS_0`, `CAN_INT_0` and `SPI_WIRED_BUS`) instead of being built in, and the firmware owns the SPI pins it uses: a sensor already saved on them keeps them while SPI and CAN stay down and `BUS SPI` names it, and a new one is refused, instead of either being driven by CAN traffic
- The serial console no longer has command history, cursor editing or command-name completion (`VERS` no longer runs `VERSION`), and `<COMMAND> -h` is gone (use `HELP <category>`); it now behaves the same on every board and link
- The mode button is now the user button: `MODE_BUTTON_PIN` in `wiring.ini` is now `USER_BUTTON_PIN`, and `SYSTEM PINS` lists it as "User Button"

### Fixed
- A 0.5-4.5 V pressure sensor wired through a voltage divider (`SET <pin> DIVIDER`) no longer reads high from the pin's internal pull-up, and reads as a fault when disconnected instead of a believable mid-scale value; measured on a Teensy 4.0 with an MPX4250AP behind a 0.654 divider, 0.17 bar of false boost
- `GENERIC_BOOST` reports its real range, 0-5 bar gauge, instead of -1 to 3 bar
- Relays switch off safely: a `LOAD`, import, `SYSTEM RESET` or `ACTION DEL` turns off each relay it removes or moves instead of leaving it on with nothing controlling it; `TEST OUTPUT` drives inverted (active-low) relays the right way round, skips relays you forced on or off, and puts each one back as it was; an inverted relay no longer blips on when its pin is set up; and a relay whose pin is taken by something else is never driven, shows as `NOT DRIVEN` and refuses `ACTION <id> ON/OFF`
- An input on the buzzer, user button, test-mode or MCP2515 chip-select pin now keeps that pin: the built-in reports it at boot and leaves it alone, instead of driving or pulling up the sensor's pin, booting into CONFIG or silencing alarms when the sensor read low, or starting simulated data; `TEST OUTPUT` skips a buzzer that doesn't have its pin
- The RGB LED and the nRF Bluetooth port's pins are left alone when the firmware can't claim them (a pin another function holds, or a full pin table) instead of being driven anyway, and `SYSTEM PINS` lists every pin the firmware holds, including the RGB LED's
- `BUS SERIAL <n> DISABLE` now stops the port, so its TX pin is no longer driven after its pins are freed; it no longer frees pins the port wasn't using (which could leave a relay on with no way to switch it off), and it is refused while that port is a console or the framed Bluetooth link
- Clearing or changing an RPM or speed input now stops it counting pulses on its pin, so a relay later put on that pin no longer shows up as RPM or speed; and a `LOAD`, import or `SYSTEM RESET` now says when it releases a relay you had forced off, since its rule may then switch it on
- On the ESP32-S3 the pin checks now guard the pins the hardware really uses: I2C on 8 and 9 (not 21 and 22) and Serial1 on 15 and 16 (not 9 and 10, which Serial1 never drove). While I2C is in use a sensor can't be set on 8 or 9, and a sensor already saved there keeps it and I2C stays down until it's moved; anything you wired to 9 and 10 for Serial1 belongs on 15 and 16. Serial2 is on 17 and 18, where before it was checked on 16 and 17 but driven on the USB pins (#595)
- On the Mega the SPI bus now holds pin 53 (SS) as well as 50-52, because starting SPI drives it: while SPI is in use a sensor or chip-select can't be set on 53, a sensor already saved there keeps it and SPI (with an MCP2515 or SD card on it) stays down until it's moved, and a build with a `wiring.ini` pin (such as `CAN_CS_0`) on 53 stops with an error naming it
- `JSON IMPORT` and `LOAD SD:` are all or nothing: the whole file is checked first (its board, every record, every pin, and that each rule and action still has what it follows), and anything wrong is named and changes nothing, instead of applying part of the file; a file must say which board it came from and imports only on that board type; action types other than RELAY are refused, as `ACTION ADD` does, and so is an `OUTSIDE` rule whose hysteresis is too wide for it ever to clear
- A corrupt stored configuration no longer reserves pins or brings up buses at boot for inputs that then don't load, which could leave the SD card unmounted with advice to `CLEAR` an input that didn't exist
- `SET CAN:<n> APPLICATION` changes only a CAN input's application and refuses one its PID can't carry, instead of replacing the PID decode so the input stopped reading the car; `SET CAN:<n> SENSOR` is refused for the same reason
- Commands and JSON imports from two links at once (USB, a second serial console and Bluetooth) no longer get mixed together: each link has its own command line, and an import belongs to the link that started it; an import or `LOAD` no longer changes the serial settings of the nRF Bluetooth port (use `BUS SERIAL 1` for that)
- `AT <port>` is refused on the nRF Bluetooth port, on the port it was typed on, and on a port a JSON import is arriving on, instead of reading bytes that belong to them
- Teensy 4.0/4.1 builds could fail to boot at all (no USB, the program button needed) depending on how the code happened to lay out; the Teensy core is now pinned at 1.60, which fixes its startup clock setup (#621)

## [0.16.0-beta] - 2026-11-04

**Upgrading:** the saved configuration is kept (`EEPROM_VERSION` is unchanged). Three things may need attention. An external SD card (Teensy 4.0, ESP32-S3) now needs `SPI_WIRED_BUS` in `wiring.ini` or `BUS SPI <n>` (#381). A RealDash interval saved below 50 ms now runs at 50 ms (#608). The `teensy41_hybrid` and `esp32s3_hybrid` build targets are gone (#556). Not yet run on hardware: the ESP32-S3 external SD path and the Teensy 3.6 CAN pin change (#554).

### Added
- New board: Adafruit Feather STM32F405 Express (`feather_f405`), with every feature: native CAN (bxCAN), the built-in microSD slot, the on-board NeoPixel as status LED, the nRF52840 Bluetooth link, and uploads over USB without a jumper after the first (#100)
- `SYSTEM RESET CONFIG CONFIRM` erases the configuration but keeps the hardware setup (I2C/SPI/CAN buses, serial ports, display), so sensors and the LCD keep working when you start over (#551)
- CAN import reads OBD-II PIDs whose reply is longer than one CAN frame: boost (0x70), exhaust gas temperature (0x78, 0x79) and total engine run time (0x7F). In `ENABLE` preOBD asks the ECU for the rest of the reply; in `LISTEN` it reads them while another tool requests them (#527)
- CAN import can pick any sensor of a PID that carries several (EGT sensors 2–4, boost and MAF sensor B, coolant sensor 2, idle and PTO run time) from the CLI and the webapp, without a JSON import; a sensor the ECU reports as not fitted reads as no value instead of a false reading (#535)
- `SYSTEM SD` and `SYSTEM SD JSON` report whether SD logging is actually working (no card, removed, write errors, logging) and how much space is left on the card, in RUN mode too (#536)
- For developers: `tools/watchdog_bench.py` and a bench-build-only `SYSTEM DIAG WATCHDOG STALL` check that the watchdog still resets a hung board (#543); `pio run -e debug` now builds a Teensy 4.1 image that boots, with full symbols and the stall command (it was `-Og` and hung before USB, #544)
- OLED display: the Feather STM32F405 can show its readings on the Adafruit 128x64 OLED FeatherWing (SH1107) instead of the LCD (#58)
- After an unexpected restart by the watchdog, `VERSION` on Teensy 4 boards says what the firmware was doing and where it was stuck, e.g. `Last reset: WATCHDOG in SD … hung at PC 0x…` (#542)

### Changed
- The LCD no longer shows an icon before each input (they were often wrong, and on some boards garbled at boot); right-hand cells gain a column, units are printed when they fit whole (`°C`, `V`), and the degree sign is the LCD's built-in one (#579)
- Pin checks now use what each board's Arduino core says it has: `SET` refuses a pin the board doesn't have on every board (Teensy 3.6 and ESP32-S3 accepted any number), ESP32-S3 refuses the GPIOs wired to its own flash and PSRAM (26–37), Teensy 3.6 offers A0–A24, and an ESP32-S3 reports itself as `ESP32S3` in `SYSTEM DUMP JSON` (#570)
- A Teensy 4.1 now leaves about 45 KB for the firmware's working memory (stack), up from 4.9 KB in 0.15.0-beta; Teensy 4.x builds now fail if it drops below 16 KB (#555, #557)
- The watchdog now keeps running in CONFIG mode on every board, relaxed to 8 s, instead of being switched off on boards that allow it; it only restarts a board whose firmware has frozen, never an idle one, and every board now behaves the same (#541)

### Removed
- `DISPLAY INTERVAL`: the LCD always redrew every 500 ms whatever it was set to. `SYSTEM DUMP JSON` no longer exports `display.updateInterval`, and `JSON IMPORT` ignores it in older files (#607)
- `SYSTEM INTERVAL SENSOR/ALARM`: neither setting ever changed how often sensors are read or alarms are checked. Sensors keep their own read rates (50 ms for most), rules are checked every 50 ms, and a rule's debounce and warmup set its timing. `SYSTEM DUMP JSON` no longer exports `system.timing`, and `JSON IMPORT` ignores it in older files (#601)
- Hybrid CAN mode and its build targets `teensy41_hybrid` and `esp32s3_hybrid` (a native CAN controller plus an MCP2515 as an extra bus): the MCP2515 bus never worked on either (#556), and every board now drives all of its CAN buses with one controller type (#556, #573)

### Fixed
- Turning an output on or off by importing a configuration file or by `LOAD` now takes effect straight away instead of after the next reboot (only starting CAN output for the first time still needs one, and says so); `BUS SERIAL <n> ELM327 ENABLE` now starts the emulator without a reboot and `DISABLE` on a port that isn't the ELM327 port is refused; turning off the alarm output also silences the buzzer and clears the alarm LED (#610)
- Output send intervals are range-checked: RealDash takes 50 ms or more and Serial 100 ms or more (faster overran a 115200-baud link), and SD logging 1 ms or more. A value that is too large no longer wraps to a different one, an interval on an output that has none is refused, and an imported interval takes effect without a reboot. A saved or imported interval outside the new range is moved to the nearest allowed value, so a RealDash interval saved below 50 ms now runs at 50 ms (#608)
- `SYSTEM UNITS` now sets the units a temperature, pressure, elevation or speed input starts in when its application is set (or a CAN PID is imported); before, it was stored and shown but ignored. Factory elevation and speed defaults are now metres and km/h, matching what new inputs already got, but a board set up earlier keeps its saved ft/mph, so its new elevation and speed inputs now start in those (`SYSTEM UNITS ELEVATION M` / `SPEED KPH` to switch) (#606)
- An external SD card is no longer mounted when a configured input uses its CS pin (both drove the same chip-select), and the boot error now says to `CLEAR` or move that input instead of blaming wiring.ini (#594)
- When the pin table is full, the boot error now says so and what to turn off, instead of pointing at `SYSTEM PINS` or wiring.ini for an owner that doesn't exist (#599)
- An external SD card (Teensy 4.0, ESP32-S3) now runs on the SPI bus preOBD manages, so `BUS SPI` and the pin checks see it; it needs `SPI_WIRED_BUS` in `wiring.ini` or `BUS SPI <n>`, runs at up to 12 MHz instead of 25 MHz (at 25 MHz a breadboarded module read data wrong and the card looked unformatted), and an external `SD_PIN` on the Feather F405 is now a build error instead of silently using the built-in slot (#381)
- The LCD's I2C address setting now works: a display at 0x3F (or any other backpack address) can be used, the hardware check tests the address you set, and an address no LCD can have is refused (#590)
- A missing or unplugged LCD no longer restarts the Feather STM32F405 every few seconds, and an LCD that is reconnected comes back by itself (#586)
- An unplugged BME280 no longer slows down or freezes every other I2C device on the Feather STM32F405, and while it is unplugged its readings show as errors instead of false values (#589)
- Feather STM32F405: SD logging no longer stops after its first row with a false write error (#583)
- The LCD no longer cuts a reading that doesn't fit its cell: `1650` behind a long label could show as `16`. Decimals are dropped first, then the label is shortened, and a number that still doesn't fit shows as `####`; `ERR`/`CFG`/`---` are no longer clipped either (#581)
- The RGB status LED's alarm and warning blinks now blink; they showed as solid on every board (#100)
- HALL_SPEED no longer reads low above 2 kHz (38.6 km/h with the default calibration): it ignored any pulse within 500 µs of the last one and silently reported a half or a third of the real speed. Noise rejection now follows the calibration's `max_speed_kph`, and a speed above it reads as no value (#577)
- BME280 elevation now uses the sea-level pressure set with `SYSTEM SEA_LEVEL`; it always used 1013.25 hPa. `SYSTEM SEA_LEVEL` and `JSON IMPORT` refuse a value outside 850–1100 hPa (a typo such as `SYSTEM SEA_LEVEL abc` used to store 0) (#574)
- `JSON IMPORT` (and `LOAD SD:`) refuses a file that uses pins this board doesn't have, or whose analog inputs (`A14`) are on a different pin here, and names each one, instead of importing it; a file from another board type that fits is imported with a note naming both boards (#567)
- `JSON IMPORT` (and `LOAD SD:`) restores a `SYSTEM DUMP JSON` exactly: an `inputs` array now replaces all inputs instead of keeping ones added since the backup, and serial port settings and log levels come back too; a serial port that is carrying commands keeps its settings. `SYSTEM DUMP JSON` lists `json_import_replace` in `firmware.capabilities`, so a client knows not to clear the inputs first (#561, #562, #603)
- `BUS CAN INPUT`/`OUTPUT` refuses a bus whose pins are held by a serial port, a configured input or an Action, as `BUS I2C`/`BUS SPI` already did, and a bus that cannot start at boot no longer takes the configured input in its way down with it; `BUS CAN` names what is blocking the bus (#563, #564)
- Teensy 4: disabling a framed serial port (`BUS SERIAL 1 DISABLE`) and saving no longer leaves a board that crashes on every boot and needs the program button to recover (#558)
- Teensy 4: CAN2 and CAN3 work; only CAN1 was ever started, though `BUS CAN` offered all three. Teensy 3.6: bus 0 now drives the CAN0 pins (3/4) that `SYSTEM PINS` lists, and bus 1 (pins 33/34) works (#554)
- `SYSTEM RESET CONFIRM` keeps the serial port settings (enabled ports, baud rates, framed mode) and the transport routing; resetting them cut a Bluetooth bridge off from the board the reset was sent from (#549)
- Teensy 4.x boards no longer reset at random while SD logging (every few minutes at the default rate, within seconds at fast intervals) or occasionally when switching to RUN; changing the watchdog timeout could itself trigger a reset (#537)

## [0.15.0-beta] - 2026-10-06

**Breaking (OBD-II output): some PIDs moved.** Standard PIDs now use the SAE J1979 encoding, so any scan tool reads them correctly with no setup. Boost and EGT moved to J1979's 0x70 and 0x78, and sensors J1979 has no PID for moved to preOBD's 0xAA–0xB7. Saved inputs keep their old PID, and the saved configuration is kept on upgrade (`EEPROM_VERSION` is unchanged). Set those inputs up again or use `SET <pin> OBD_PID`, update Torque custom PIDs, and re-import the RealDash XML (#516).

### Added
- OBD-II output answers the start-up checks gauges and scan tools make: monitor status (PID 01) as MIL off with no codes, and stored, pending and permanent trouble codes (Modes 03, 07, 0A) as none, over CAN and Bluetooth (ELM327) (#528)
- CAN input in `ENABLE` mode now polls the ECU for each imported OBD-II PID, so `SET CAN <pid>` reads without a scan tool on the bus (`LISTEN` stays passive), and `INFO CAN:<n>` shows when the last frame arrived (#476)
- `SCAN PIDS` asks the car's ECUs which OBD-II PIDs they support, and `SET CAN <pid> <ecu>` imports a PID from a second ECU such as the transmission (#511)
- Webapp: a CAN Bus panel shows the CAN input, ECU polling and imported sensors live, and "Add CAN sensor" asks the car's ECUs which PIDs they support and imports the ones you tick (#515)
- `BUS CAN JSON`, `SCAN STATUS JSON`, `SCAN RESULTS JSON` and `SCAN SUPPORTED JSON` report live CAN state and scan results as JSON, in RUN as well as CONFIG; `SCAN CAN` now counts real frames and payload lengths (#510, #511)

### Changed
- OBD-II output behaves like a real ECU, and an OBDLink LX reads it like a stock car. RPM, MAP, barometric and fuel pressure, and battery voltage now read correctly; RPM used to read 16× low. CHT no longer stops at 215 °C (#516). CAN output now only answers requests: it no longer sends every sensor on 0x7E8 unasked, so `OUTPUT CAN INTERVAL` is refused. Each input's CAN output setting now applies to CAN and Bluetooth (ELM327) alike. Bluetooth (ELM327) replies now match a genuine OBDLink/ELM327 byte for byte, with spaces on by default (`41 0C 1A F8`) (#528)
- Arduino Mega: 195 B more free RAM, because the compiler no longer builds `switch` lookup tables, which avr-gcc keeps in RAM (#509)

### Fixed
- Arduino Mega: the firmware boots again (it printed nothing or garbage and reset every few seconds). Its MCP2515 CAN bus can be configured with `BUS CAN` (it reported no CAN bus), and `INFO` and `LOG TAGS` print names instead of garbage. Its command line no longer has history or cursor editing, which freed the RAM the stack needed: 86.4% of RAM used, was 97.4% (#523, #524, #147)
- Bluetooth OBD apps (ELM327) no longer stop getting answers after a long reply, such as boost or EGT read with headers on. Every later request used to go unanswered until preOBD was restarted (#528)
- The OBD-II responder now answers requests over CAN on Teensy; it never received them. CAN input sharing a bus with CAN output no longer reboot-loops the board when the CAN output module is off (#495)
- CAN input polling no longer floods the bus. Each imported PID is requested at most 20 times a second (was up to 100), and a PID the ECU doesn't support no longer stalls the round. With the ignition off, an unanswered request is dropped after 50 ms: about 180 frames/s, was about 3,650 (#506, #507, #508)
- Imported OBD-II PIDs are decoded and labelled to the J1979 standard, with their real units (RPM, km/h, kPa, g/s, …) instead of `C` or `%`. They accept `SET <pin> UNITS` and keep it across a reboot. PIDs 0x31, 0x4D and 0x4E are new, and 0x6F, 0x78, 0x7F, 0xA4, 0xAA, 0xC3 and 0xC4 were removed because they never decoded correctly. An input imported on 0.14.0-beta from a pressure PID (MAP, fuel pressure, …) or from 0x5A, 0x5E, 0x66 or 0x67 needs `SET CAN <pid>` run again (#496, #509)
- `SET CAN` works on the Arduino Mega; it read the PID table from the wrong memory (#496)
- `SET CAN <pid>` inputs now go to every data output (CAN, RealDash, serial, SD) and the display like any other input; they were created with all outputs off. For a CAN input created earlier, run `SET CAN:<n> OUTPUT ALL ENABLE` (#501)
- CAN input no longer records an ECU's "PID not supported" reply or the start of a multi-frame reply as PID 0x03 / 0x10 (MAF), which put phantom PIDs in `SCAN CAN` results (#511)
- `JSON IMPORT` restores CAN inputs: a `SYSTEM DUMP JSON` backup or an app profile used to drop every imported CAN PID (#499)
- A `JSON IMPORT` record whose sensor measures a different quantity than its application is refused before it changes anything. Over an existing input it used to leave that input half-rewritten (#502)
- Webapp: editing an imported CAN sensor no longer turns it into a coolant-level switch on Save, and it offers the units of what the PID measures (kPa/psi for MAP); `SYSTEM DUMP JSON` now gives each input's `measurementType` (#517)

## [0.14.0-beta] - 2026-09-29

**Breaking: EEPROM configuration is reset on upgrade.** The stored config layout changed (`EEPROM_VERSION` 6 → 7) to carry the Rule record's new warning-threshold fields; the firmware detects the old version and starts from defaults. Back up your setup with `SYSTEM DUMP JSON` before flashing and restore it afterwards with `JSON IMPORT`.

### Added
- `SET <pin> CAL VOLTAGE_DIVIDER <r1> <r2> [<correction> [<offset>]]` sets a battery input's divider resistors and trim from the serial console; this was only possible through a JSON import, so not at all on the Arduino Mega (#478)
- `CLEAR <pin> SAVE` (and `CLEAR <pin> CALIBRATION SAVE`) clears and saves to EEPROM in one command; `CLEAR` now reminds you to `SAVE`, and rejects unrecognised trailing words instead of clearing the whole input (#320)
- `RULE <id> SEVERITY INFO|WARNING|ALARM|NONE` changes a rule's severity in place, keeping its id, limits and the relays/actions linked to it (previously only possible by deleting and re-adding the rule) (#470)
- `RULE <id> LIMIT ABOVE|BELOW <limit>` / `OUTSIDE <lo> <hi>` moves any rule's limits in place, keeping its id, severity and the relays/actions linked to it (previously only possible by deleting and re-adding the rule, which dropped those links) (#457)
- Alarm acknowledgement is now per rule and reachable remotely: `ALARM SILENCE` (or the mode button) mutes only the alarms sounding at that moment, `ALARM DURATION <secs|CLEAR>` and `ALARM SCOPE <BUZZER|ALL>` set how long and what it mutes, and `ALARM STATUS` shows what is acknowledged (#433)
- Per-rule configurable warning threshold: `WARN` on `RULE ADD`, `RULE <id> WARN`, and `SET <pin> ALARM WARN` set each side of an alarm rule's pre-trip warning band to AUTO (derived), NONE (skip it), or an explicit value (#425)
- A disconnected/faulted sensor now announces itself on the alarm channel as an INFO-tier FAULT event instead of silently clearing the alarm (#443)
- Webapp: an Acknowledge button on the health headline (the device's `ALARM SILENCE`, with a `SILENCED · buzzer[ + LED]` chip and the device's remaining time read back from `ALARM STATUS`), and alarm values shown in the input's display units at the LCD's precision (`230°F exceeded 220°F`, `1.3 bar`) instead of raw base units to one decimal (#441, #442)
- BLE status now tells connected clients the moment an alarm is acknowledged (at the dash button or from another phone) or the configuration is changed by another client, so the webapp and other Bluetooth clients update immediately instead of polling; needs both the main board and the nRF52840 updated, and older firmware on either side keeps working as before (#455)
- The board now reports why it last reset (watchdog, CPU fault, brown-out, reboot, power-on) in `SYSTEM STATUS` and, with register detail, in `VERSION`; an unexpected reset also prints a one-line warning ahead of the boot banner. Teensy 3.x/4.x and ESP32 only (#454)

### Changed
- An acknowledged alarm now stays silent until that alarm clears by default, instead of re-sounding every 30 s; a timed window is still available with `ALARM DURATION <secs>` and a second alarm always sounds regardless (#433 follow-up)

### Fixed
- The nRF52840 BLE board's link to the main board now receives by DMA on its second UART, so Bluetooth radio activity can no longer make it drop bytes, and uploads over it (e.g. `JSON IMPORT`) are ~15% faster; wire the flow-control pins, without which a large `SYSTEM DUMP JSON` to a slow client still loses data (#491)
- The LCD pages through inputs in groups of eight every 4 s when more than eight are shown (a ninth was drawn off-screen or over the eighth), and an input hidden with `SET <pin> DISPLAY DISABLE` no longer takes a cell; `DISPLAY STATUS` shows how many are on the LCD (#480)
- The one-line `SET <pin> <application> <sensor>` form (e.g. `SET 6 CHT MAX6675`) now creates the application's default alarm, like `SET <pin> APPLICATION`; inputs configured that way had no alarm at all (#487)
- On-device `HELP` and the CONFIG banner no longer advertise removed commands (`RELOAD`, top-level `RESET`, `RELAY` subcommands, `SET <pin> ALARM WARMUP|PERSIST`) and now say CONFIG keeps sensors running; `DISPLAY TYPE OLED` is refused since no OLED driver exists (#474)
- CAN import now receives OBD-II PIDs with 1-, 3-, 4- or 5-byte replies (coolant temp `0x05`, speed `0x0D`, …); previously only 2-byte PIDs such as RPM were matched and the rest never updated (#473)
- The LCD now shows a reading of exactly 0 (0 oil pressure, 0 RPM, a low float switch, 0 °C) instead of `---`, which now means only that the input hasn't been read yet (#481)
- The default low-coolant / low-oil alarm (`COOLANT_LEVEL`, `OIL_LEVEL` on a float switch) now sounds when the level is low; it previously could never trip and showed a constant warning while the level was fine. A rule restored from an older `SYSTEM DUMP JSON` backup keeps the old band; `RULE RESET <id>` rebuilds it (#477)
- `SET <pin> CAL PRESSURE_LINEAR` now accepts sensor voltages up to the supply divided by the input's divider ratio, so a 5 V 0.5–4.5 V sender behind a divider can be calibrated on a 3.3 V board (it was capped at 3.3 V), and accepts a negative value at the low end (vacuum, sub-zero temperature); `SET <pin> DIVIDER` now refuses a ratio the input's calibration no longer fits under, and a ratio on sensors that ignore it (resistive senders, thermistors, battery-voltage inputs) instead of accepting a setting with no effect — `1.0` still clears it on any input (#459, #467)
- Inputs on the generic NTC thermistor sensors (`GENERIC_NTC_STEINHART`, `GENERIC_NTC_BETA`) are now actually read — they had no read function, so a custom-calibrated generic thermistor never produced a value (#464)
- `SET <pin> CAL <profile>` now refuses a calibration the input's sensor can't read (e.g. STEINHART on a linear pressure sensor), which was accepted and then either ignored or, on RPM/speed/CAN inputs, misread; `CAL PRESET` now really restores the sensor's preset (it could leave a linear sensor on a generic 0.5–4.5 V curve), and such a saved mismatch is dropped at boot (#460)
- `SET <pin> UNITS` and `SYSTEM UNITS` now refuse an unknown unit name instead of silently switching to Celsius, and `SET <pin> UNITS` refuses a unit of the wrong kind (e.g. °F on a pressure input); a configuration import with bad or missing units falls back to the application's default units with a note, and a saved input left with mismatched units by older firmware is repaired at boot (#458)
- Webapp: importing a configuration file over Bluetooth now uses the device's byte-counted import, so the payload is no longer echoed back over the same link — large configs import reliably in about half a second instead of stalling until the device's 45-second timeout (#450)
- Framed BLE link: a large configuration import no longer corrupts the connection — previously a bulk `JSON IMPORT` could lose bytes mid-frame, after which the board stopped answering any Bluetooth command and reconnecting filled the terminal with binary garbage until the board was rebooted (#449)
- Changing an alarm's shape (`SET <pin> ALARM` between MIN / MAX / band) now keeps an explicit `WARN` edge on the side it was set for instead of silently carrying it to the other side, and a mistyped `WARN` value is rejected rather than accepted as 0 (#427, #428)
- BLE alarm events: deleting or disabling a firing alarm now sends a CLEAR that names that rule (clients no longer show it as firing until reconnect), and a client that connects (or reconnects after a drop) while an alarm is already active receives the held alarm on connect instead of after the next transition; `SYSTEM DUMP JSON` reports the alarm rule's `ruleId` per input (#429, #430, #431)
- Webapp: a tripped standalone WARNING-severity rule now reads "exceeded"/"below" instead of "approaching", which is reserved for an alarm rule's pre-trip band (#432)
- nRF52840 coprocessor: a client that subscribes to alarm, action or live-value notifications now receives the current state right away — including a second phone or browser joining while an alarm is already active, which previously showed "all normal" until the next alarm transition (#435)
- `SYSTEM DUMP JSON` / `JSON IMPORT` now carry an input's `SET <pin> DIVIDER` ratio (`"divider"` key); a profile capture or JSON restore previously dropped it silently, leaving the restored input reading wrong by the ratio (#445)

## [0.13.0-beta] - 2026-09-13

### Added
- `SYSTEM DIAG HW` now reports the RGB LED's colour, effect and winning priority, so the LED's state can be read over a serial link instead of only by looking at the board (#419)
- `tools/check_layering.py` reports `src/`'s cross-directory dependencies against a tracked exceptions list, wired into a tracked `.githooks/pre-commit` (#401)

### Changed
- Flash usage drops sharply: the sensor, application and unit registries and their calibration data are now defined once instead of being duplicated into every translation unit that includes them — mega2560 goes from 85.6% to 69.0% of flash (−42 KB), teensy41 −76 KB (#400)
- The CLI says "rules engine" where it used to say "control engine"; the `RULE` and `ACTION` commands, the BLE protocol and all stored configuration are unchanged (#401)
- `src/` is reorganised into purpose-named directories (`core/`, `comms/`, `storage/`, `sensors/`, `pinctrl/`, `drivers/`, `rules/`, `cli/`, …) and the catch-all `src/lib/` is gone — no functional change, but anyone building from source or carrying local patches will see a different tree (#401, #402, #411, #418)

### Fixed
- The CONFIG-mode LED now lights: the normal-state green was claiming a higher priority than the mode indication and had been masking it permanently (#419)

## [0.12.0-beta] - 2026-09-11

### Added
- `SYSTEM DIAG PINS` (and its JSON twin) now annotates an unclaimed platform-default I2C/SPI/CAN pin with its hardware role, so e.g. a Teensy's A4/A5 reading "pulled high" with no bus running shows as the I2C SDA/SCL pull-ups instead of a mystery reading (#304)
- BLE: the Action state frame now reports whether a member Rule is demanding the output, so a client can tell an operator force that is countermanding a live demand (a fan the rules want on, forced off) from one holding against nothing — previously only Warning/Alarm rules were visible to clients, hiding exactly the notify-free control rules that drive fans and shift lights (#348)

### Fixed
- A pin conflict during boot (a stale `wiring.ini`, a build-time collision, or an unstartable serial port) is no longer silently discarded for lack of a transport to print it to — the refusal is now buffered and replayed once the router comes up, so the reason a feature isn't working is actually visible (#396)
- A declared `*_WIRED_BUS` no longer reserves its pins when nothing in the stored configuration needs that bus, so a wired-but-idle I2C/SPI declaration no longer holds SDA/SCL or MOSI/MISO/SCK hostage against inputs and Actions that could otherwise use them (#394)
- `BUS SERIAL <n> ENABLE` no longer persists the port as enabled when the firmware itself refuses it (pin conflict): the config write now happens only after the port actually starts, so a later `SAVE` can't silently reclaim pins from a working Action or bus at the next boot (#390)
- Sensor/application measurement-type compatibility (e.g. refusing a pressure sensor on a temperature application) and custom-calibration validation now live in shared functions every writer calls, closing gaps where JSON import and the CLI's two-step `SET APPLICATION`/`SET SENSOR` form could accept a mismatched or partially-validated configuration the combined-syntax form already refused; `CAL_SPEED` and CAN-imported calibrations now survive a `SYSTEM DUMP JSON` → `JSON IMPORT` round trip instead of exporting as an unimportable record, and system-config import now validates into a staged copy before committing, fixing a null-pointer crash risk and an absent-key-zeroes-the-interval bug (#383, #382)
- Unified the `inputs[]` pin encoding (I2C virtual pins now cap at 13 slots everywhere, matching what could actually be allocated) and closed the pre-config window where a broadcaster could read the sensor/rule/action tables before they were loaded, with a debug-build assert and boot-order test fixtures to catch a future regression at its source instead of on the wire (#368, #369)
- Pin ownership is now resolved from the stored configuration rather than the live tables, so a configured input is visible to the boot-time bus claim instead of only to the CLI (every input was silently invisible before `inputs[]` loaded, and pin 0 looked permanently taken), a bus you have selected but not yet rebooted into can defend its pins against a later `BUS SERIAL` command, enabling a serial port over a configured sensor's pin is refused instead of dropping that input at the next boot, a `*_WIRED_BUS` declaration now outranks a serial port on the copper it names, and a build-time pin collision in `wiring.ini` is reported instead of silently discarding the second pin (#385, #384, #379)
- `pio run -e esp32s3dev`/`esp32s3_hybrid` no longer fail on a clean checkout: `avinabmalla/ESP32_BleSerial` was withdrawn from the PlatformIO registry, so both boards now pin it to a git tag the same way the Teensy boards already pin `FlexCAN_T4`/`WDT_T4` (#380)
- A bus now comes up only if the stored config explicitly selects it or a build-time `I2C_WIRED_BUS`/`SPI_WIRED_BUS`/`CAN_WIRED_BUS` declaration says it's physically wired — closing the last spot where the firmware still guessed a bus instance instead of asking, which used to silently claim Wire (or CAN1's pins on teensy40) out from under configured inputs; a need that goes unmet is now reported with what to run instead (#377)
- A hand-tuned sensor calibration now survives a config save/load instead of silently reverting to the sensor's preset curve: `JSON IMPORT` parsed no calibration parameters at all and reported success, so a mobile-app profile round trip left the input reading wrong; imported calibrations now go through the same validating setters `SET <pin> CAL` uses, a record whose calibration is refused leaves nothing behind instead of an enabled input the summary claims it did not import, and `SYSTEM DUMP JSON` writes coefficients with enough digits to come back bit-exact (#373)
- I2C and SPI sensors now bring their own bus up: the buses a saved configuration needs are resolved from its stored records and the display together, and acquired in one pass before anything loads, so a BME280 or a MAX6675 no longer works only when a display happens to be configured — and every bus, not just I2C, now refuses to start on a pin a configured input already holds (#358)
- BLE: the Action heartbeat now re-sends only the Actions you have configured instead of every slot in the table, so a five-Action board stops spending ~92% of that traffic announcing empty slots to no purpose; deleting an Action still pushes clearing frames for a few seconds afterwards so a connected client drops its tile (#365)
- Importing a config no longer finishes building an input the firmware just refused, and a rejected `SET` on an existing input no longer leaves it rewritten with the new application's units and OBD-II PID or silently re-enabled: `setInputApplication()` populated the slot before validating it, and the JSON import path claimed the pin itself and then discarded the refusal, installing a live sensor read on a bus-reserved pin (#363, #364)
- BLE: slots that never held an input no longer emit a stray "this input is gone" live-value frame — the broadcaster snapshotted slot occupancy before the configuration was loaded, so every still-blank slot looked like an input that had just been removed and was granted the post-removal repeat window (#352)
- BLE: a client subscribing mid-session now catches up on *every* configured Action and input instead of only the first three — the periodic re-send emitted the whole table in one burst, which overran the UART's 64-byte transmit buffer after three frames, and the slots it dropped were never retried because nothing about them had changed; the re-send now resumes where the backpressure stopped it (#350)
- `SET` on a pin a bus has reserved no longer resets the board a couple of seconds after printing its (correct) refusal: the rejected input left a half-built slot marked enabled with no read function installed, which the sensor loop then called into, so probing which pins are free cost the user CONFIG mode and every unsaved change (#361, #353)
- I2C pins are no longer left unreserved when the LCD is fitted: the display used to bring the bus up itself without telling the bus manager, so `SET A5` on a Teensy was accepted for a pin the LCD was clocking and wedged the bus until the watchdog reset the board — configs already saved with such a pin are now dropped on load instead of reset-looping, and `BUS I2C <n>` and `DISPLAY TYPE LCD` now refuse a bus whose SDA/SCL an input already holds instead of silently dropping that input at the next boot (#351, #354)
- A bus no longer comes up on a pin another function already holds: I2C printed a warning and started anyway while SPI and CAN discarded the reservation result outright, so on a Teensy 4.x with Serial4 configured `BUS I2C 1` brought Wire1 up on the UART's own pins (16/17) and reported success — all three now claim their pins as a group *before* the peripheral is started, refuse to start when the claim is denied, and leave nothing half-reserved behind (#359)

### Changed
- Internal: slot occupancy and the post-removal repeat window, which the live-value and Action broadcasters each carried an identical private copy of, now live in the shared broadcaster template, so the four transport bugs that had to be fixed one broadcaster at a time (#337, #349, #350, #352) are ruled out by construction for every broadcaster — nothing changes on the wire
- Build flags now say what they mean: `board.h` declares `SUPPORTS_*` ("this board can"), `boards/resolve.h` derives the `INCLUDE_*` that the firmware tests ("this code is in the image"), and whether a feature is actually *on* stays runtime state — commenting a `SUPPORTS_*` line out of `board.h` is now the documented way to reclaim a feature's flash and RAM (#357)
- A display is no longer assumed just because the board can drive one: boards with no saved configuration now default to no display and declare one with `DISPLAY TYPE LCD`, so a board without a screen keeps its I2C pins (18/19 = A4/A5 on Teensy 4.x) free for inputs; existing saved configurations are unaffected (#351)
- The LCD can now live on any I2C bus (`BUS I2C <n>`) instead of being pinned to bus 0, freeing SDA/SCL on the default bus for use as inputs; this replaces the unmaintained `marcoschwartz/LiquidCrystal_I2C` with `mathertel/LiquidCrystal_PCF8574` (#351)
- BLE: live-value catch-up (cold start, reconnect resync, and the 5 s heartbeat) now covers only configured inputs instead of every slot in the table, so the burst scales with how many inputs you have rather than with the board's maximum; clearing an input still pushes frames for a few seconds afterwards so a connected client drops its tile promptly, and live frames now distinguish a removed input from a merely disabled one (#337)

## [0.11.0-beta] - 2026-08-25

### Added
- Control engine: `RULE <id> ENABLE|DISABLE` parks or re-arms a Rule without deleting it — the enabled flag was previously reachable only through `JSON IMPORT`, so from a terminal the only choices were "delete it" or "leave it armed"; a parked Rule keeps its Action memberships, shows as `PARKED` in `RULE LIST`, and can neither fire nor force an Action's failsafe (#346)
- Control engine: an Action can now be driven by several Rules and runs while any of them is active (`ACTION <id> RULE ADD|REMOVE <ruleId>`), so one cooling fan can be demanded by coolant temp, trans temp and an A/C request at once — a live Rule's demand outranks a faulted sibling sensor, and existing configs load unchanged (#343)
- Registry: every application preset now declares a car-area group (Engine, Drivetrain, Induction, Exhaust, Electrical, Environment, Other) exported as `"group"` in `LIST APPLICATIONS JSON`, and `SYSTEM DIAG PINS` gains a `JSON` variant
- BLE: live per-input sensor values are now pushed over a new Extended Service characteristic (16-byte `PreobdLiveValue`, frame 0x06, display units, 500 ms change scan + 5 s heartbeat), and `SYSTEM DUMP JSON` gains per-input `pinLabel` and `unitsFactor`/`unitsOffset` and now includes disabled inputs
- Control engine: the per-input alarm facade (`SET <pin> ALARM`, webapp Inputs panel) now supports one-sided alarms — a Min-only floor (`SET <pin> ALARM MIN <v>`) or Max-only ceiling (`SET <pin> ALARM MAX <v>`), not just a Min+Max band — and one-sided alarms round-trip through `SYSTEM DUMP JSON` (#312)
- `JSON IMPORT` gains a byte-counted form (`JSON IMPORT <byte-count>`) for programmatic senders that already know their payload length, alongside the existing paste-and-`END JSON` sentinel form for interactive use; `SYSTEM DUMP JSON`'s `firmware` object gains `capabilities[]`
- nRF BLE firmware now advertises a unique per-device name (`preOBD-XXXX`, suffixed with the last two octets of the device's BLE MAC) instead of a fixed `preOBD`, so multiple units are distinguishable in a scan
- Control engine: a rule-driven Action can now be forced by hand without unlinking its Rule — `ACTION <id> ON|OFF` sets an operator override that outranks both the rule and the sensor-loss failsafe (flagged and reported when held against a faulted source), `ACTION <id> AUTO` releases it, and the same commands work over BLE; the override is RAM-only and reverts to AUTO on reboot (#329)
- `OUTPUT SD_Log FORMAT LONG|WIDE` selects the SD log layout — `WIDE` (default) is one row per sample with a column per input, `LONG` is the original one-row-per-reading `Time,Sensor,Value,Units` layout, kept so existing log-parsing scripts keep working; the setting persists and round-trips through `SYSTEM DUMP JSON` as `outputs.sd.format`

### Changed
- **Breaking: EEPROM configuration is reset on upgrade.** The stored config layout changed (`EEPROM_VERSION` 5 → 6) to carry the control-engine Rule/Action arena and the per-input flag fixes below; the firmware detects the old version and starts from defaults. Back up your setup with `SYSTEM DUMP JSON` before flashing and restore it afterwards with `JSON IMPORT`.
- SD logging now writes one CSV row per sample with a column per input (`millis,CLT_C,OILP_PSI,…`) to sequentially numbered `LOG####.CSV` files, honours `OUTPUT SD_Log INTERVAL`, records faulted sensors as `ERROR`, and reports whether rows are actually landing via `SYSTEM DIAG HW` — replacing a row-per-reading format that could silently log nothing after a filename collision, a full card, or a removed card

### Fixed
- Control engine: three CLI gaps closed — `ACTION <id> NAME` with no text now clears an Action's label (there was no reachable spelling of "unnamed", so a client's blank-name save just errored), `INFO <pin> ALARM` now reports the input's live alarm Rule instead of the retired legacy alarm fields (it read `Enabled: NO / Min 0 / Max 0` even with an alarm firing), and `CLEAR <pin>` now removes the Rules sourced from that pin instead of orphaning them — an orphaned Rule could hold a `FAILSAFE ON` relay energized indefinitely, and a Rule whose input is missing is now inert rather than faulted (#336, #338, #345)
- Control engine: an Action no longer snaps its relay ON with no operator command — driving an unlinked Action with `ACTION <id> ON`, linking it to a Rule, then later deleting or unlinking that Rule left the manual state armed and dormant until the link went away; an Action whose driver changes now always starts de-asserted, and `RULE DEL` / `SET <pin> ALARM OFF` report any relay they de-energize instead of dropping it silently (#329)
- SD logging: pulling the card mid-drive no longer resets the board on Teensy — removal is now detected before the write, every blocking card operation widens the watchdog the way `initSD()` always has, and the logger latches a card-removed fault (reported by `SYSTEM DIAG HW`, which also probes the slot instead of echoing the boot-time mount) instead of stalling the engine loop; boards whose SD library exposes no presence probe are unchanged (#331)
- Boot: the Teensy no longer risks a watchdog reset loop during startup — `initSD()` arms the 2 s watchdog and Teensy 4.x cannot disarm it, but nothing fed it again until the end of `setup()`, leaving the sensor-stabilise `delay(1000)` and everything around it running on roughly 100 ms of margin
- `SYSTEM DUMP JSON`/`JSON IMPORT` round-trips per-input `enabled`/`alarmEnabled`/`displayEnabled` correctly — the flags were exported as raw integers (0/1) instead of JSON booleans, so `JSON IMPORT` silently discarded the actual value and reset every input to its hardcoded default (e.g. a disabled input always came back enabled) on a profile load and a manual paste
- `RULE LIST` now shows alarm limits and hysteresis converted to the source input's display units with a unit suffix instead of a bare base-unit number, and a faulted/disconnected sensor shows `ERROR` instead of a raw NaN token in `RULE LIST`, `LIST INPUTS`, and `INFO <pin>` (#324, #325)
- Disabled inputs now survive an EEPROM save/reboot, `LIST INPUTS`/`INFO <pin>` show the value converted to its display units instead of raw base units, and the webapp's error-detection regex now catches indented `ERROR:` banners (#317, #318, #319)
- BLE alarm notifications now carry a rule id (`PreobdAlarmEvent` 18→19 bytes, protocol version 2), so the webapp keys firing state by rule and a CLEAR on one rule no longer wipes a still-firing rule on the same input (#310)
- `JSON IMPORT` now emits its completion prompt — previously nothing ever printed `preOBD> ` after an import finished, silently hanging every client waiting on it (the reference webapp's file-import feature included); a sentinel-mode buffer overflow no longer lets the rest of an in-flight payload spill into the next CLI command, and an abandoned import now times out instead of holding its buffer forever

## [0.10.0-beta] - 2026-07-12

### Added
- Control engine: a new `INFO` Rule severity below `WARNING` — a Rule set `INFO` notifies (webapp log breadcrumb via the alarm channel) and still drives its Actions, but never lights the LED/buzzer or raises the system alarm state; the webapp "Alarms" panel is now "Notifications" (EEPROM clean reset) (#308)
- Webapp: first-class Rules and Actions management — a new tabbed panel (below Alarms) to create, edit, and delete threshold Rules and relay/GPIO Actions (name, pin, polarity, failsafe, and rule-linking) with live Action on/off and manual override, replacing the read-only Actions card list (#279)
- Control engine: Actions now carry an optional operator label (`ACTION <id> NAME <text>`, shown in `ACTION LIST` and round-tripped through `SYSTEM DUMP JSON`/`JSON IMPORT`), so a name like "Cooling Fan" set in the webapp travels to the CLI and other clients instead of showing as a bare id (EEPROM clean reset)
- `SYSTEM DIAG PINS`: a live analog-pin sweep that reads every analog-capable pin — configured or not — and flags floating vs driven pins, so you can find which input a sensor is wired to during setup (#280)
- `docs/feature_costs.md` + `tools/measure_feature_costs.py`: a per-flag flash/RAM cost matrix for the memory-constrained mega2560 build, so a configuration can be sized before compiling (#145)
- Control engine: a unified Rules → Actions + built-in Annunciator pipeline replacing the separate per-input alarm and relay subsystems — define threshold Rules (`RULE`: ABOVE/BELOW/OUTSIDE-band with hysteresis, debounce, warmup, and a derived two-tier warning/alarm severity), drive relay/GPIO outputs with sensor-loss failsafe and manual override (`ACTION`), and let applications seed a default Rule on `SET <pin> APPLICATION`; alarms and relays are now Rules/Actions, so `SET ALARM` and `RELAY` are deprecated and the BLE relay panel is replaced by an Action broadcaster (`PreobdActionState`). Clean EEPROM break (SystemConfig v12).
- Control engine Rule + Action tables are now included in `SYSTEM DUMP JSON` and the SD/`CONFIG` save-load round-trip (top-level `rules`/`actions` arrays), so they survive a config backup-restore (#281 follow-up)
- Control engine: Action target pins now participate in pin-conflict detection — `ACTION ADD` rejects a target already claimed by a bus, system pin, RGB output, configured input, or another action, and the pin shows up in `SYSTEM PINS` (#281 follow-up)

### Fixed
- Webapp: the input editor now pre-fills the OBD-II PID/length from the selected application's defaults (as it already does for the alarm band), so an application with a default PID (e.g. Boost Pressure → `0x6F`) shows its assignment in the form and inputs table immediately instead of only after a full config re-read
- Free-text CLI arguments typed after a **lowercase** command (e.g. `action 0 name "Cooling Fan"`) are no longer force-uppercased and split at spaces — the case-insensitive command fallback now tokenizes args exactly like the primary path (quote-aware, case-preserving), so a quoted multi-word value keeps its case and spaces (`"Cooling Fan"`, not `COOLING`); command keywords stay case-insensitive as before, and the fix also frees ~160 B of AVR RAM by dropping a redundant tokenizer buffer
- `LOG TAG <tag>` now matches the tag name case-insensitively (like `LOG LEVEL` and every other CLI lookup) — previously a tag only resolved when upper-cased, which happened by accident only for lowercase-typed commands; `LOG TAG sd DISABLE` now works regardless of command case
- Analog `A<n>` pins now map correctly on Teensy, where the core's A-names are non-contiguous — `SET A14` on a Teensy 4.1 silently configured pin 28 instead of 38, and pins were relabelled wrongly on output (pin 38 shown as "A24", digital pins ≥14 shown as analog). Both directions now resolve through the core `A*` constants via a single shared map, so `SET`, `SYSTEM PINS`, `LIST INPUTS`, and diagnostics agree (#302)
- Auto-seeding an alarm Rule on `SET <pin> APPLICATION` no longer fails silently when the table fills: the control-engine Rule/Action tables moved out of `SystemConfig` into a shared front-growing EEPROM config-store arena (inputs + rules + actions share one budget, truncating loudly on overflow), with RAM caps raised to a uniform 64 (8× the old limit; AVR stays at 2) so the engine supports many rules per input and many actions per rule (#296)
- Per-input alarm Min/Max now drives the control-engine alarm Rule end to end — `SET <pin> ALARM <min> <max>` / `DISABLE` upserts (or removes) the input's annunciator Rule in place (without re-arming an already-warmed rule), the config dump reads the band back from that Rule, the input editor gains an explicit "Alarm enabled" toggle pre-filled from the application defaults, and the webapp's alarm banners now distinguish a WARNING (approaching, yellow) from a fired ALARM (exceeded, red) instead of labelling every event an exceeded alarm — replacing the deprecated `SET ALARM` no-op the webapp was silently writing to (#295)

### Changed
- Webapp: Rules/Actions panel polish — the Add button moves to the footer beside Save to EEPROM (matching the Inputs panel), Action-less rules now read "Built-in" in the Fires column, and the input alarm Min/Max is labelled as the two-sided band it is, pointing users to the Rules panel for one-sided ABOVE/BELOW alarms (firmware follow-up #312)
- Webapp: the Relays panel is now an **Actions** panel that reads the control-engine `PreobdActionState` wire format (type / target pin / source Rule / failsafe / driven state) with a manual ON/OFF toggle for manual Actions; Rule-driven Actions show as read-only status, and the System Status tile now reports the Action count (#281 follow-up)
- Build configuration restructured into per-board folders (`boards/<board>/` with `board.h`, `board.ini`, and a gitignored `wiring.ini` overlay) plus a shared `resolve.h`: hardware pins now live in your own wiring overlay rather than a tracked profile, wired feature flags are derived from capability + pin presence, and the buzzer pin macro `ALARMS_PIN` is renamed `BUZZER_PIN` (#283)

## [0.9.0-beta] - 2026-06-18

### Added
- Webapp: OBD-II PID assigned to each input is now always shown in the inputs table, and the input editor lets you set/clear `OBD_PID` and `OBD_LENGTH` directly
- `SET <pin> OBD_PID <0xNN>` / `SET <pin> OBD_LENGTH <1-5>` to assign or clear the OBD-II Mode 01 PID an input reports as, with the assignment now shown in `LIST INPUTS` / `SYSTEM DUMP`
- nRF52840 firmware: two-central BLE concurrency — a webapp (Control Service) and a phone OBD app (HM-10 `FFE1`) can connect and run at the same time (e.g. live config while Torque streams), with per-connection notify fan-out, connection ref-counted advertising/IRQ/framing lifecycle, and dual-link radio tuning; bench-verified at ~16 PID/s concurrent
- Webapp build-time version stamp: `tools/inject_webapp_version.py` rewrites a webapp-scoped git id (`b<count> @<sha>`) into the footer and the service-worker cache name during the GitHub Pages deploy, replacing the `document.lastModified` stopgap; local working copies show a `DEV` marker with a live last-modified timestamp (#226)
- Host-side ELM327 routing over the framed transport (type `0x30`): the main MCU answers ELM327 AT/OBD queries arriving as `0x30` frames using the existing emulator, so a future concurrent BLE client (Torque/OBD Fusion) can stream alongside the webapp's text channel
- nRF52840 firmware: ELM327-over-BLE for phone OBD apps via an HM-10 (FFE0/FFE1) GATT channel that wraps their traffic into framed type `0x30` and unwraps responses, plus a Nordic UART Service (NUS) terminal channel — OBD apps and the webapp/terminal now ride separate BLE characteristics (single connected central this cycle; concurrent two-central support is a follow-up)
- nRF52840 firmware (Phase 1): BLE↔UART transparent bridge on Adafruit ItsyBitsy nRF52840, enabling phone-based control of the host MCU's serial CLI over BLE; includes Nordic Secure DFU for nRF self-update
- nRF52840 firmware (Phase 2): Tier 2 framed UART protocol with auto-detect on BLE connect, falling back to Tier 1 transparent passthrough if the host doesn't speak the framing — keeps current Teensy behavior unchanged while enabling future multi-channel transports
- nRF52840 firmware (Phase 3): software-paced flow control on the host-MCU UART link via two GPIOs (`PIN_NRF_RTS_OUT` / `PIN_NRF_CTS_IN` in platformio.ini build flags); the nRF asserts its RTS when its Serial1 RX ring fills past a high-water mark so the host stops transmitting, unblocking reliable multi-KB bulk responses like `SYSTEM DUMP JSON` at 115200 baud. Both nRF and host must opt in for the throttle to engage; users who haven't wired CTS/RTS can instead drop the link baud below the BLE drain ceiling via `BUS SERIAL <port> BAUDRATE 9600` (also 19200/38400 work) to avoid overflow.
- Host-side MuxTransport with per-port framed-mode opt-in via `BUS SERIAL <port> FRAMED ENABLE|DISABLE`. When enabled, the chosen serial port runs the binary framing protocol used by the nRF coprocessor (text payload wrapped in `[0xAA][TYPE][LEN][PAYLOAD][CRC8]` frames per ARCHITECTURE.md §3); when disabled (default) it acts as a transparent passthrough. Backwards-compatible with HM-10, stock Bluefruit, and pre-framed nRF firmware. MVP scope is text channel only (types 0x01/0x02 + 0xFF ping); Status/Alarm/Relay/OTA broadcasters come in follow-up PRs.
- Live System Status push from host MCU to BLE clients via framed transport (type 0x03); the host packs a 32-byte `PreobdSystemStatus` snapshot (mode, active input count, relay count, uptime, firmware version) every loop tick and forwards it whenever state changes or a 5s heartbeat fires, replacing the webapp's polling read with real-time notifications
- Live alarm push from host MCU to BLE clients via framed transport (type 0x04) on the Alarm Notify characteristic (`...0030`); per-input severity/kind transitions emit 18-byte `PreobdAlarmEvent` notifications including return-to-normal, replacing webapp polling with real-time alarm notifications
- Binary relay control over BLE via framed transport (type 0x05) on the Relay Control characteristic (`...0031`): the host MCU pushes 16-byte `PreobdRelayState` notifications on every mode/state/threshold change, and clients can write the same struct to remotely set mode (DISABLED/AUTO_HIGH/AUTO_LOW/MANUAL_ON/MANUAL_OFF) and thresholds; existing CLI `RELAY` commands continue to work in parallel
- Webapp framed-mode UI: discovers the Extended Service when present, subscribes to live System Status updates, surfaces alarm events in a real-time panel with a top firing banner (severity color coding, friendly "exceeded N°F" messages, "Firing for Nm Ns" duration), and renders a binary Relay Control panel with per-row mode dropdown + threshold edits + Apply that writes the 16-byte `PreobdRelayState` directly to the GATT characteristic; vocabulary and visual tones (ok / warn / bad) aligned with the in-progress mobile companion app; degrades cleanly to the existing transparent-mode UI on HM-10 / stock Bluefruit / framed-disabled setups
- Native `pio test -e native` unit-test harness (host toolchain + Arduino stub layer) covering the framed-mode wire codec, the per-input alarm state machine, DJB2 registry hashing, and the Alarm/Relay broadcaster payloads (emit + inbound relay writes) — automating the protocol-correctness half of #221 without hardware
- `SYSTEM DIAG` command — on-device diagnostics in three sections: `INTEGRITY` (dispatch-table self-check; replaces the standalone `SELFTEST` command), `HW` (peripheral presence probes — LCD/BME280 I²C ACK, SD mount), and `INPUTS` (per-input live reading sanity); bare `SYSTEM DIAG` runs all three, each with its own pass/fail verdict
- `TEST INJECT <pin> <value>` / `TEST CLEAR` — hold an input at a fixed value for deterministic bench testing (e.g. driving an input past its alarm threshold), then restore live readings; independent of the time-based TEST scenarios
- `BUS CAN NONE` — disable CAN entirely in one command (mirrors `BUS I2C NONE` / `BUS SPI NONE`), freeing the CAN pins on next reboot
- `TEST OUTPUT` — pulse each output (RGB LED, buzzer, configured relays) in turn for wiring verification (scan-tool "output test" pattern); CONFIG-mode only, feeds the watchdog through its blocking sequence
- Native dispatch-routing tests (`test/test_dispatch`): command/subcommand routing logic extracted into `command_dispatch.cpp` and exercised on the host against a synthetic table — covers case-folding, the configModeOnly/runModeAllowed mode gates, unknown-token handling, and argc/argv/tokenIndex forwarding (#192)
- `SYSTEM DIAG INPUTS` now classifies each input's electrical state from a raw, un-clamped read (OPEN / SHORTED / OUT OF RANGE / NEAR LIMIT / IN RANGE), with `SYSTEM DIAG INPUTS VERBOSE` showing the raw ADC → resistance → value evidence chain — distinguishing a disconnected sensor from a believable value the display path would otherwise clamp (#238)

### Changed
- CONFIG mode no longer freezes the engine: sensors, alarm evaluation, and live outputs (OBD/ELM, CAN broadcast, RealDash, serial-bound ELM327) keep running in CONFIG so no connected client sees stale data while another is configuring — only physical actuation (relay switching, alarm buzzer) and the recording outputs (serial CSV, SD logging) stay suppressed in CONFIG; CONFIG is now purely a write-gate (#268)
- Webapp no longer puts the device into CONFIG mode on connect: it loads configuration in RUN (SYSTEM DUMP / LIST are RUN-legal) and enters CONFIG only for the brief window each write batch needs (Apply / Save / Revert / Import / Remove), restoring the prior mode afterward so an explicit manual CONFIG choice is left untouched — live data keeps streaming to the webapp and any concurrent OBD app instead of freezing while a dashboard sits connected (#268)
- Webapp System Status now uses a single combined Firmware tile (clean host version + full nRF build string) with a one-glance alarm-count health headline, and the terminal absorbed the Quick Actions buttons while dropping the misleading fixed "9600 BAUD" label
- nRF CMD_RX notifications now chunk to the negotiated ATT MTU (up to 244 bytes) instead of a fixed 20, cutting notify calls ~12× on bulk text responses like `SYSTEM DUMP JSON`
- `RELAY MODE MANUAL_ON|MANUAL_OFF` now actuates the pin immediately (instead of only on the next RUN-mode loop) and is usable in RUN mode as a live operator override, alongside `RELAY STATUS`/`LIST`; the configuration subcommands (`PIN`/`INPUT`/`THRESHOLD`, `MODE AUTO_*`/`DISABLED`) remain CONFIG-only (#250)
- `TEST_MODE_PIN` is now optional: a profile can enable `ENABLE_TEST_MODE` for CLI-driven injection (`TEST INJECT`/`CLEAR`/etc.) without dedicating a GPIO to the boot-time hardware trigger (#249)
- `BUS SERIAL` list view now tags framed-mode ports with `[FRAMED]` (mirroring the existing `[ELM327]` tag), so the multi-port summary matches the per-port detail view
- Renamed `MEASURE_LEVEL` measurement type to `MEASURE_PERCENT` to reflect its actual usage covering normalized 0–100% values (TPS, fuel level, engine load, accelerator pedal) rather than fluid levels (#209)

### Fixed
- Relay panel no longer shows "No relays configured" when the webapp connects some time after boot: the relay broadcaster now re-sends every relay slot on a 5s heartbeat (and immediately on a client's connect-time ping), so a late client gets the full relay state instead of just the one stale snapshot cached on the nRF (#271)
- Hall-effect speed sensor could momentarily read 0 km/h: its pulse-timeout check compared a cached `millis()` against the ISR-written pulse timestamp in a way that could underflow (and mixed the millis/micros timebases); now snapshots the ISR timestamp first and compares on a single micros() timebase, matching the W-phase RPM sensor (#275)
- Zombie BLE central eviction: a webapp on a sleeping host keeps its link alive at the OS level but stops consuming, squatting one of two connection slots so another device can't connect; the webapp now sends a periodic liveness keepalive and the nRF disconnects a control central that goes silent past a timeout (~2 min), freeing the slot and re-arming advertising (#266)
- Two-central bulk-traffic fairness: a webapp bulk burst (e.g. `SYSTEM DUMP JSON`) no longer starves a concurrently streaming OBD app's ELM327 round-trips until it disconnects — the nRF drains text and ELM327 notifies from separate stashes and the host services ELM327 requests during long framed writes (#263)
- Alarms now arm when enabled at runtime (`SET <pin> ALARM ENABLE`) and when restored from EEPROM at boot, instead of staying stuck at state `DISABLED` until the input's application was re-applied; re-issuing the enable on an already-armed alarm is idempotent (no longer resets its warmup/active state)
- `SET CAL BIAS` on a preset Steinhart/Beta/Polynomial sensor no longer zeroes the curve coefficients (which made the reading return INF); the lookup-table read now also honors a custom bias override (#247)
- Feed the watchdog in the `AT` command's serial response-drain loop (a chatty peer could extend it past the 2s timeout and reset the MCU) (#243)
- `SYSTEM DUMP JSON` now emits per-port `framed` and `elm327` fields, completing round-trip config visibility for framed-mode and ELM327 port binding (#230)
- Gate the nRF framed-transport subsystem (MuxTransport + Status/Alarm/Relay broadcasters) behind `ENABLE_FRAMED_TRANSPORT`; the Mega2560 omits it and runs a plain transparent `Serial1`, recovering ~1.6 KB SRAM to fit the 8 KB budget

## [0.8.1-beta] - 2026-05-11

### Added
- `SET <pin> DISPLAY ENABLE/DISABLE` serial command to toggle per-input LCD display flag (#142)

### Changed
- Aligned all application abbreviations and display labels with OBD2/SAE J1979 scanner conventions; establishes consistent xFT suffix for drivetrain fluid temps (TFT/DFT/GFT/TCFT) and E-prefix for engine fluids (ECT/EOT/EOP); synced standard PID import table to match (#208)
- **BREAKING CLI**: grammar redesign per #189 phase 3 — calibration profiles regrouped under `SET <pin> CAL <profile>` (STEINHART/BETA/PRESSURE_LINEAR/PRESSURE_POLY/RPM/SPEED/BIAS/PRESET); top-level `ENABLE`/`DISABLE` replaced by `SET <pin> INPUT ENABLE/DISABLE`; `SET <pin> NAME` now sets the 32-char display label and the 8-char abbreviation moves to new `SET <pin> ABBR`; `SYSTEM PINS <pin>` retired in favor of `INFO <pin>`; `SET <pin> CALIBRATION PRESET` retired in favor of `CLEAR <pin> CALIBRATION` (or `SET <pin> CAL PRESET`); `H` added as a HELP alias and a configuration hint is appended after "Input not configured" errors. Old verbs are removed without deprecation aliases. JSON config schema is unchanged. Webapp updated in lockstep
- `CalibrationOverride` union members `rpm`, `speed`, and `can` now use `RPMCalibration`, `SpeedCalibration`, and `CANSensorCalibration` typedefs directly, eliminating duplicate field definitions and padding drift risk; EEPROM version bumped to 5 to invalidate stale AVR layouts (#175, #72)
- Restructured `command_table.cpp` (3,453 → 1,419 lines) around a generic subcommand dispatch primitive; `cmd_set`, `cmd_bus`, `cmd_system` split into focused per-command files with PROGMEM-resident dispatch tables; adds `SELFTEST` command for runtime dispatch-table validation (#118, #186, #191)
- CLI plumbing pass: shared `requireInput`/`printInputFieldSet`/`printSaveReminder` helpers eliminate ~45 lines of leaf boilerplate, unify five different SAVE-reminder wordings, and ensure every config-mutating leaf prints the reminder; `HELP SET`/`BUS`/`SYSTEM` now generated from the dispatch tables, closing the BUS/SERIAL ELM327 help drift (#189)

### Fixed
- `SET <pin> NAME` and `SET <pin> ABBR` now route through `requireInput`, producing the standard "Input not configured" error on unknown pins instead of silently failing (#205)
- Pre-existing bugs in `cmd_set` surfaced during the command_table refactor: RPM/SPEED arity check no longer accepts arbitrary excess parameters; `SET CAN <pid>` rejects non-numeric arguments instead of allocating phantom CAN sensors; BIAS bounds inlined to avoid file-scope macro leak (#187, #188, #190)
- RUN-mode safety: destructive `SYSTEM` and `LOG` subcommands (RESET, REBOOT, SEA_LEVEL, UNITS, INTERVAL, LEVEL, TAG) are now blocked in RUN mode while read-only verbs (STATUS, PINS, DUMP, TAGS) remain available; mode gating now lives entirely in `COMMANDS[].configModeOnly` and per-`Subcommand` `runModeAllowed` flags rather than a hardcoded allowlist (#194)
- `parsePin("CAN")` and `parsePin("I2C")` no longer leak virtual pin slots when a command fails after parsing; the per-keyword static counters were replaced with a scan of `inputs[]` for the highest allocated slot, so failed commands no longer falsely exhaust the virtual pin range (#196)
- AVR RAM optimization: leaf-handler string literals in `cmd_set`, `cmd_bus`, `cmd_system`, `cmd_log`, and other command handlers wrapped in `PSTR()`/`streq_P()` so they live in flash instead of being copied to `.data` on boot — saves ~296 bytes RAM on mega2560 (98.4% → 94.8%) (#199)
- Missing trailing newline added to `src/lib/sensor_types.h` (#178)
- `allocateInputSlot` now zeroes the slot before use, eliminating stale flags, calibration data, and alarm thresholds from previously-cleared inputs (#180)
- Input slots are now freed on partial-failure during configuration (e.g. `setInputSensor` failure after slot allocation), preventing orphaned slots (#179)
- SPI and I2C buses now default to NONE and only initialize when explicitly selected via `BUS SPI/I2C <N>`; fixes spurious pin reservation conflicts at boot (e.g. RGB LED blocked by unconfigured SPI0) (#168)
- CAN HAL `write()` clamps `len` to 8 before `memcpy` to prevent buffer overflow in frame construction (#112)
- RPM ISR reads on AVR are now atomic, and timeout check uses `micros()` consistently with the ISR (#111, #116)
- CAN-imported sensors now support a configurable per-sensor stale-data timeout via `SET <pin> CAN_TIMEOUT <ms>` (100–30000ms), replacing a hardcoded 2000ms for all sensors (#173)
- `readCANSensor` now copies preset `CANSensorCalibration` out of PROGMEM via `memcpy_P` before access, fixing CAN sensor import on AVR (Mega2560) where direct dereference returned RAM garbage (#177)

## [0.8.0-beta] - 2026-04-30

### Added
- Web Bluetooth webapp for browser-based device configuration and diagnostics, installable as a PWA via GitHub Pages
- BLE GATT profile specification (Tier 1 text command service + Tier 2 binary protocol spec) with shared UUID definitions for firmware and clients
- HM-10 BLE module support in webapp with auto-detection alongside preOBD GATT and Nordic UART services
- `AT <port> <command>` serial command for sending raw AT commands to attached BLE/serial modules
- 8 new classic-car monitoring application presets
- Disconnect detection for linear sensors: out-of-range voltages return NAN, optional pin pull-up for low-Z signal-conditioned sensors, and per-input `divider_ratio` (set via `SET <pin> DIVIDER <ratio>`) for running 5V sensors on 3.3V ADCs through a voltage divider (#155, #157)

### Changed
- Board profiles (`src/profiles/`) now own all feature flags and hardware pin assignments; `config.h` is application constants only; system pin fields removed from SystemConfig/EEPROM; JSON config decoupled from SD logging via new `SUPPORTS_SD` hardware capability flag (#163, #165, #166)
- Watchdog kick batched across `WatchdogKickingPrint` writes and kick interval raised; watchdog now fed during JSON serialization to survive slow BLE UART bridges
- Documentation accuracy pass: fixed broken intra-doc links, refreshed README and docs index to cover BLE, ESP32-S3, and recently-added guides

### Fixed
- `esp32s3_hybrid` and `teensy41_hybrid` build envs now compile cleanly (#146)
- Correctness and safety fixes in sensor interpolation and resistance calculation (#110, #113, #114)
- SystemConfig persistence on platforms with small EEPROM (Teensy 4.0): config address is now derived per-platform and decoupled from MAX_INPUTS

## [0.7.6-beta] - 2026-04-24

### Changed
- Replaced scattered per-platform `#ifdef` sizing constants with per-env profile headers (`src/profiles/`)

### Removed
- Dropped `USE_STATIC_CONFIG` build flag, `uno_static` env, and `tools/configure.py` (#148)

## [0.7.5-beta] - 2026-04-22

### Added
- Added Smiths, Stewart-Warner, AC Delco, and Bosch NTC sensors to the sensor library

## [0.7.4-beta] - 2026-04-16

### Added
- JSON IMPORT command for streaming bulk sensor configuration over serial CLI
- JSON export of firmware static catalogs via `LIST ... JSON` and `SYSTEM DUMP REGISTRY JSON`

### Fixed
- Control-plane responses now return to the transport that sent the command; unsolicited messages (alarms, etc.) still multi-cast to all configured transports

## [0.7.3-beta] - 2026-04-13

### Added
- ELM327 AT command emulator output module for direct BLE OBD-II app connectivity without hardware adapter
- Added Jeep 4.0L sensor family (gauge temp sender, Renix ECU CTS, oil pressure sender)
- Extended OBD-II PID discovery chain (0x00→0x20→0x40…) so apps find all configured PIDs automatically
- TRANSPORT command SECONDARY keyword for simultaneous multi-port control (e.g. USB + Bluetooth)

## [0.7.0-beta] - 2026-02-07

### Added
- Per-input output routing to selectively route inputs to CAN, RealDash, Serial, or SD
- Pin allocation status reporting via SYSTEM PINS command
- CAN sensor import from external ECUs (OBD-II, J1939, custom protocols)
- CAN controller hardware abstraction layer (FlexCAN, TWAI, MCP2515)
- Hybrid CAN controller mode for mixing native and SPI controllers
- Per-bus CAN baud rate configuration
- CAN input listen-only mode for passive bus monitoring
- Platform-specific watchdog HAL drivers
- RGB LED status indicator with priority system and configurable effects

### Changed
- Watchdog and CAN bus refactored to use HAL with platform-specific drivers
- Teensy 3.6 migrated from external MCP2515 to native FlexCAN

### Fixed
- Shared CAN bus validation when input/output use the same physical bus

## [0.6.5-beta] - 2025-01-27

### Added
- Enhanced logging system with levels and subsystem tags
- Vehicle speed sensing with hall effect sensor support
- OBD-II request/response for ELM327/Torque compatibility
- Hierarchical help system organized by category
- Relay output control with threshold-based automation and hysteresis
- Test mode serial command
- ESP32-S3 BLE transport support
- Bus configuration system with pin registry
- Modular category-based sensor library

### Changed
- CLI library migrated from microrl to embedded-cli
- CAN output supports both broadcast and request/response modes
- Serial output migrated to message bus API

### Fixed
- Static build compatibility for pinTypeRequirement field
- SD card initialization centralized to prevent reboot on save
- HELP display corruption on AVR platform
- Various pin registry and serial port configuration fixes

## [0.6.0-beta] - 2025-12-31

### Added
- Transport abstraction layer with MessageRouter for multi-transport communication
- ESP32 Bluetooth Classic and UART Bluetooth module support
- ESP32 native CAN (TWAI) implementation

### Changed
- Serial commands and output routing migrated to MessageRouter API

## [0.5.0-alpha] - 2025-12-22

### Added
- Beta equation thermistor calibration
- Runtime custom calibration for pressure and thermistor sensors
- JSON configuration system with SD card backup/restore
- Registry-based architecture with hash-based sensor/application lookups
- String-based unit system replacing hardcoded enums
- Runtime display, output, and system configuration commands
- RPM pulley ratio calibration

### Changed
- Alarm system rewritten with AlarmContext state machine
- EEPROM storage uses hashes instead of indices for portability
- LCD display driven by registry pattern matching

### Removed
- Legacy enum-based sensor/application system
- Deprecated example configs and setup scripts

### Fixed
- Compilation warnings on Arduino Mega
- Button press false detection with proper INPUT_PULLUP
- PROGMEM string handling in INFO command
- Alarm threshold min/max validation

## [0.4.0-alpha] - 2025-12-03

### Added
- First public release
- 17+ sensor types with 30+ pre-calibrated configurations
- Multiple outputs: LCD, CAN bus (OBD-II), serial CSV, SD logging, RealDash
- Runtime serial configuration with EEPROM persistence
- Static configuration mode for memory-constrained boards
- Test mode with predefined scenarios

### Fixed
- Watchdog boot loop in CONFIG mode
- EEPROM checksum calculation order
- LCD garbage display on checksum mismatch

## [0.3.4-alpha] - 2025-11-26
## [0.3.2-alpha] - 2025-11-15
## [0.3.0-alpha] - 2025-11-05
## [0.2.0-alpha] - 2025-10-28

Previous development releases. See git history for details.

---

[Unreleased]: https://github.com/preobd/preOBD/compare/v0.11.0-beta...HEAD
[0.11.0-beta]: https://github.com/preobd/preOBD/compare/v0.10.0-beta...v0.11.0-beta
[0.10.0-beta]: https://github.com/preobd/preOBD/compare/v0.9.0-beta...v0.10.0-beta
[0.9.0-beta]: https://github.com/preobd/preOBD/compare/v0.8.1-beta...v0.9.0-beta
[0.8.1-beta]: https://github.com/preobd/preOBD/compare/v0.8.0-beta...v0.8.1-beta
[0.8.0-beta]: https://github.com/preobd/preOBD/compare/v0.7.6-beta...v0.8.0-beta
[0.7.6-beta]: https://github.com/preobd/preOBD/compare/v0.7.5-beta...v0.7.6-beta
[0.7.5-beta]: https://github.com/preobd/preOBD/compare/v0.7.4-beta...v0.7.5-beta
[0.7.4-beta]: https://github.com/preobd/preOBD/compare/v0.7.3-beta...v0.7.4-beta
[0.7.3-beta]: https://github.com/preobd/preOBD/compare/v0.7.0-beta...v0.7.3-beta
[0.7.0-beta]: https://github.com/preobd/preOBD/compare/v0.6.5-beta...v0.7.0-beta
[0.6.5-beta]: https://github.com/preobd/preOBD/compare/v0.6.0-beta...v0.6.5-beta
[0.6.0-beta]: https://github.com/preobd/preOBD/compare/v0.5.0-alpha...v0.6.0-beta
[0.5.0-alpha]: https://github.com/preobd/preOBD/compare/v0.4.0-alpha...v0.5.0-alpha
[0.4.0-alpha]: https://github.com/preobd/preOBD/releases/tag/v0.4.0-alpha
