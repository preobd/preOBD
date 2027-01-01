# BLE GATT Profile Specification

This document defines the preOBD BLE GATT profile — the services, characteristics, and protocols that enable phone apps and web browsers to configure and control preOBD over Bluetooth Low Energy.

## Table of Contents

1. [Overview](#overview)
2. [Architecture](#architecture)
3. [GATT Profile](#gatt-profile)
4. [Tier 1: Text Command Protocol](#tier-1-text-command-protocol)
5. [Tier 2: Extended Binary Protocol](#tier-2-extended-binary-protocol)
6. [Coprocessor UART Protocol](#coprocessor-uart-protocol)
7. [Web Bluetooth Integration](#web-bluetooth-integration)
8. [Security](#security)
9. [Implementation Notes](#implementation-notes)
10. [Reference](#reference)

## Overview

### Two-Tier Strategy

The BLE interface uses a two-tier architecture:

**Tier 1 — Text Commands over GATT (Universal)**
- Works with any BLE hardware: nRF52840 dev boards, Bluefruit modules, HM-10, ESP32
- Reuses the existing preOBD text command interface (SET, RELAY, OUTPUT, LIST, INFO, etc.)
- Custom preOBD GATT service UUID enables device discovery by apps
- Web Bluetooth webapp provides browser-based configuration
- No changes to preOBD firmware — the BLE device bridges GATT↔UART transparently

**Tier 2 — Extended Binary Protocol (Supported Hardware)**
- Requires a BLE-capable coprocessor (nRF52840) running dedicated firmware
- Adds: OTA firmware updates, alarm push notifications, binary relay control, security
- Defined in this spec, built later

### What This Is NOT

This is a **configuration and control** interface, not a data visualization dashboard. Streaming sensor data for gauges and dashboards is handled by RealDash (CAN/serial), not BLE. The BLE interface is for:

- Configuring inputs, sensors, and calibration
- Controlling relays and outputs
- Reading system status and diagnostics
- Managing alarms
- Firmware updates (Tier 2)

## Architecture

### Tier 1 Data Flow

```
Phone / Web Browser
        │
        │  BLE GATT (preOBD Control Service)
        ▼
nRF52840 board (or any BLE device)
        │
        │  UART (TX/RX, 115200 baud)
        ▼
preOBD main MCU (Teensy, STM32, Mega, etc.)
        │
        │  Existing SerialTransport
        ▼
Message Router → Command Dispatch → Response
```

The nRF52840 acts as a BLE-to-UART bridge with the preOBD GATT profile. preOBD sees it as a standard serial port — no new transport code needed. Any nRF52840 board (Adafruit Feather, Sparkfun, custom PCB) works with two wires (TX/RX) to a hardware serial port.

### Tier 2 Data Flow

```
Phone / Web Browser
        │
        │  BLE GATT (Control + Extended Services)
        ▼
nRF52840 coprocessor
        │
        │  Framed UART protocol
        ▼
preOBD main MCU
```

Tier 2 adds a framing layer on the UART link so commands, OTA data, status updates, and alarm events can share the same serial connection without collision.

## GATT Profile

### UUID Scheme

All preOBD-specific UUIDs use a common 128-bit base:

```
Base: 4f424400-7072-654f-4244-00000000XXXX
      "OBD"    "pr" "eO" "BD"          ^^^^-- varies per characteristic
```

Defined in `src/outputs/applink/ble_gatt_defs.h`.

### Service Map

| Service | UUID | Tier | Purpose |
|---------|------|------|---------|
| preOBD Control | `4f424400-7072-654f-4244-000000000001` | 1 | Text command interface + system status |
| preOBD Extended | `4f424400-7072-654f-4244-000000000002` | 2 | OTA, alarms, binary relay control |
| Nordic UART (NUS) | `6e400001-b5a3-f393-e0a9-e50e24dcca9e` | 1 | Backward compat with BLE terminal apps |
| Device Information | `0x180A` | 1 | Standard BLE SIG device info |

### Characteristics — preOBD Control Service

| Characteristic | UUID (last 4 bytes) | Properties | Description |
|---------------|---------------------|------------|-------------|
| Command TX | `...0010` | Write, Write Without Response | Client writes text commands |
| Command RX | `...0011` | Notify, Read | Device sends text responses |
| System Status | `...0020` | Read, Notify | 32-byte binary device info |

### Characteristics — preOBD Extended Service (Tier 2)

| Characteristic | UUID (last 4 bytes) | Properties | Description |
|---------------|---------------------|------------|-------------|
| Alarm Notify | `...0030` | Notify | Push alarm events to client |
| Relay Control | `...0031` | Read, Write, Notify | Binary relay state and control |
| Live Values | `...0032` | Read, Notify | Per-input live readings (16-byte `PreobdLiveValue`; display units) |
| OTA Control | `...0040` | Write, Notify | Main-MCU firmware update: ops and `STATUS` |
| OTA Data | `...0041` | Write Without Response | Main-MCU firmware update: offset + image bytes |

### Characteristics — Nordic UART Service (NUS)

| Characteristic | UUID | Properties | Description |
|---------------|------|------------|-------------|
| NUS RX | `6e400002-...` | Write, Write Without Response | Client writes (same as serial TX) |
| NUS TX | `6e400003-...` | Notify | Device sends (same as serial RX) |

NUS provides a transparent serial pipe. It exists for backward compatibility with generic BLE terminal apps (nRF Connect, Serial Bluetooth Terminal, etc.). Both NUS and the preOBD Command TX/RX carry the same text command traffic.

### Characteristics — Device Information Service (0x180A)

| Characteristic | UUID | Value |
|---------------|------|-------|
| Manufacturer Name | `0x2A29` | `"preOBD"` |
| Firmware Revision | `0x2A26` | From `version.h` (e.g., `"0.7.0-beta"`) |
| Model Number | `0x2A24` | Platform identifier (e.g., `"Teensy 4.1"`, `"STM32F4"`) |

## Tier 1: Text Command Protocol

### Command Format

Commands are plain ASCII text, identical to the existing serial command interface:

```
COMMAND [SUBCOMMAND] [ARG1] [ARG2] ...\n
```

The client writes the command string (including trailing `\n`) to the **Command TX** characteristic (or NUS RX). The device processes it through the existing command dispatch and sends the response via **Command RX** notifications (or NUS TX).

### Response Framing

Responses are multi-line ASCII text terminated by the prompt string:

```
preOBD>
```

The client buffers incoming notifications until it detects `preOBD> ` (8 characters including trailing space), which marks the end of the response. This is the same prompt the console prints after every command, on every link.

**Example exchange:**

```
Client writes:  VERSION\n

Device notifies (may be split across multiple BLE packets):
  ========================================\r\n
    Firmware: 0.7.0-beta\r\n
    Build: 12345\r\n
    Git: abc1234\r\n
    EEPROM Version: 3\r\n
    Active Inputs: 5/20\r\n
  ========================================\r\n
  \r\n
  preOBD>
```

### Response Parsing

- Lines are terminated with `\r\n` (CRLF)
- Error responses start with `ERROR:`
- Success confirmations are plain text (e.g., `Relay 0 output pin set to 13`)
- Bordered sections use `========` lines
- The prompt `preOBD> ` always follows the last line of output

### MTU Considerations

BLE has a limited packet size. The default ATT MTU is 23 bytes (20 bytes payload). After MTU negotiation, modern devices typically support 247+ bytes.

- **Commands:** Most commands fit in a single write (under 50 bytes). Long commands may need segmentation by the BLE stack (handled automatically by most BLE libraries).
- **Responses:** Multi-line responses are sent as a series of notifications. The client must reassemble them. Each notification contains a chunk of the response text, not necessarily aligned to line boundaries.

### Available Commands

All existing preOBD serial commands work over BLE. Key commands for BLE control:

| Command | Mode | Description |
|---------|------|-------------|
| `HELP` | Any | List available commands |
| `VERSION` | Any | Show firmware version and system info |
| `CONFIG` | Any | Enter configuration mode |
| `RUN` | Any | Enter run mode |
| `LIST INPUTS` | Any | Show all configured inputs |
| `LIST APPLICATIONS` | Any | Show available sensor type presets |
| `LIST SENSORS` | Any | Show available sensor hardware |
| `OUTPUT LIST` | Any | Show the outputs and their status |
| `INFO <pin>` | Any | Show input details for a pin |
| `SET <pin> ...` | CONFIG | Configure an input |
| `RULE LIST` / `ACTION LIST` | Any | Show rules and actions (relays) |
| `ACTION <id> ON\|OFF\|AUTO` | Any | Drive or release an action |
| `OUTPUT <id> ENABLE` | CONFIG | Turn an output on (ids: `OUTPUT LIST`) |
| `OUTPUT <id> DISABLE` | CONFIG | Turn an output off |
| `SAVE` | CONFIG | Save configuration to EEPROM |

See `docs/reference/SERIAL_COMMANDS.md` for the complete command reference.

### System Status Characteristic

The System Status characteristic provides a compact 32-byte binary snapshot of the device state. This is more efficient than parsing text from `VERSION` or `SYSTEM STATUS`.

```
Offset  Size  Type       Field
------  ----  --------   -----
0       4     uint32_le  Magic: 0x704F4244 ("pOBD")
4       1     uint8      Protocol version (PREOBD_BLE_PROTOCOL_VERSION = 2)
5       1     uint8      System mode: 0=CONFIG, 1=RUN
6       1     uint8      Active input count
7       1     uint8      Configured relay count
8       4     uint32_le  Uptime in seconds
12      1     uint8      Firmware major version
13      1     uint8      Firmware minor version
14      1     uint8      Firmware patch version
15      1     uint8      Build number (low byte)
16      16    char[16]   Device name (null-terminated)
------  ----
Total:  32 bytes
```

The struct is defined as `PreobdSystemStatus` in `src/outputs/applink/ble_gatt_defs.h`.

**Read behavior:** Returns the current status snapshot.

**Notify behavior (Tier 2):** The nRF coprocessor notifies the client when system mode changes (CONFIG↔RUN) or on a periodic interval.

## Tier 2: Extended Binary Protocol

> **Status:** Specification only. Not implemented. Requires nRF coprocessor firmware.

Tier 2 adds features that require a real BLE stack and cannot be done through simple UART bridging.

### Alarm Notifications

**Characteristic:** Alarm Notify (`...0030`), Notify

On every per-**rule** severity/kind transition — including return-to-normal
(`severity = NORMAL`, `kind = CLEAR`) — the nRF coprocessor sends a
`PreobdAlarmEvent` notification. The broadcaster emits one frame per firing rule;
`ruleId` (the source of truth is `src/outputs/applink/ble_gatt_defs.h`) lets a client tell
apart two rules that share one source input.

```
Offset  Size  Type       Field
------  ----  --------   -----
0       1     uint8      protocolVersion (PREOBD_BLE_PROTOCOL_VERSION = 2)
1       1     uint8      inputIndex   (source input, 0..MAX_INPUTS-1)
2       1     uint8      severity     0=NORMAL, 1=WARNING, 2=ALARM, 3=INFO
3       1     uint8      kind         0=CLEAR, 1=HIGH, 2=LOW
4       2     uint16_le  sequence     (monotonic, wraps at 65535)
6       4     float32_le value        (current sensor value)
10      4     float32_le threshold    (violated threshold; 0 on CLEAR)
14      4     uint32_le  timestampMs  (device millis() at emit)
18      1     uint8      ruleId       (Rule.id; 0xFF = none) — protocol v2
------  ----
Total:  19 bytes
```

### Action Control

**Characteristic:** Action Control (`...0031`), Read / Write / Notify

With the control engine, a relay is an Action of type `RELAY`. The broadcaster
pushes one 16-byte `PreobdActionState` per Action slot on every state/config
change, plus a 5 s heartbeat so a late subscriber gets the full set. An
unconfigured slot reports `actionId = 0xFF`. The source of truth is
`src/outputs/applink/ble_gatt_defs.h`.

```
Offset  Size  Type       Field
------  ----  --------   -----
0       1     uint8      protocolVersion (PREOBD_BLE_PROTOCOL_VERSION = 2)
1       1     uint8      actionId     (Action.id; 0xFF = unconfigured slot)
2       1     uint8      type         0=RELAY, 1=BEEPER, 2=LED, 3=DISPLAY
3       1     uint8      state        0=OFF, 1=ON (current driven state)
4       1     uint8      target       (pin / channel)
5       1     uint8      ruleRef      (triggering Rule.id; 0xFF = manual)
6       2     uint16_le  sequence     (monotonic, wraps at 65535)
8       1     uint8      behavior     bit0 = invert / active-low
9       1     uint8      failsafe     0=OFF, 1=ON (RELAY only)
10      1     uint8      command      PREOBD_ACTION_CMD_* (WRITABLE; reads back NONE)
11      1     uint8      overrideFlags bits0-1 = 0=AUTO, 1=FORCE_ON, 2=FORCE_OFF
                                       bit2 (0x04) = rule source faulted
                                       bit3 (0x08) = a member rule is demanding ON
                                       bit4 (0x10) = relay not driven (see below)
                                       bit5 (0x20) = ON only because the failsafe holds it
12      4     uint8[4]   reserved
------  ----
Total:  16 bytes
```

**Writable field — `command`** (`actionId` selects the target Action):

| value | name | effect |
|---|---|---|
| 0 | `CMD_NONE` | no-op (status only); no confirming notify |
| 1 | `CMD_MANUAL_ON` | unlinked Action → manual latch ON; rule-driven Action → operator override `FORCE_ON` |
| 2 | `CMD_MANUAL_OFF` | as above, OFF |
| 3 | `CMD_AUTO` | release an operator override, returning to rule control |

A write is confirmed by the notify it provokes — nothing is optimistic. Writes
are gated on `protocolVersion` matching, so a stale client's differently-laid-out
`PreobdRelayState` write is not reinterpreted as an Action command.

An **operator override** outranks both the Rule and the failsafe, is RAM-only
(reverts to `AUTO` on reboot), and is sticky until released. When it is being
held while the rule's source input is untrustworthy, bit 2 of `overrideFlags` is
set so a client can flag it rather than showing an ordinary forced state.

Bit 3 reports whether a member rule is demanding the output right now, whatever
an override is doing: under `FORCE_OFF` it can be set while `state` reads OFF.

Bit 4 (**not driven**) is set on a RELAY whose pin is held by another function,
so this unit never drives it (`ACTION LIST` shows `NOT DRIVEN`). Its `state`
reads OFF, but the pin may carry another signal, so show the relay as not
driven rather than OFF. The device refuses ON/OFF for it (AUTO still releases
an override). Fix it by moving the relay or the other function to a free pin
(`SYSTEM PINS`).

Bit 5 (**failsafe**) is set on a `FAILSAFE ON` relay that is ON with nothing
but the failsafe holding it: no override and no rule demanding it (`ACTION
LIST` shows `FAILSAFE`). Bit 2 gives the reason. With bit 2 set, a sensor the
relay's rule reads has failed. With bit 2 clear, the rule has no reading it
trusts yet: after a boot, `LOAD`, import or re-arm, through the warmup and the
first debounce (a few seconds, up to about a minute for a CAN source), and for
as long as the reading then sits inside the rule's hysteresis band, which can
be indefinitely. So word it as waiting for a reading, not as a warmup. It is
never set with `state` OFF, with an override, or with bit 3.

`CMD_AUTO` and `overrideFlags` are **additive** into a previously-reserved byte:
the frame stays 16 bytes and the protocol version stays 2, so older clients
simply ignore them.

### Relay Control (historical)

> **⚠️ Superseded by the Action Control payload above.** The `...0031`
> characteristic / frame `0x05` carried `PreobdRelayState` before the control
> engine. The layout below is historical.

**Characteristic:** Relay Control (`...0031`), Read / Write / Notify

**Read format (per relay, concatenated):**

```
Offset  Size  Type       Field
------  ----  --------   -----
0       1     uint8      Relay index
1       1     uint8      Mode: 0=DISABLED, 1=AUTO_HIGH, 2=AUTO_LOW, 3=MANUAL_ON, 4=MANUAL_OFF
2       1     uint8      Current state: 0=OFF, 1=ON
3       1     uint8      Reserved (padding)
4       4     float32_le Threshold ON
8       4     float32_le Threshold OFF
12      4     float32_le Monitored input value
------  ----
Total:  16 bytes per relay
```

**Write format (set relay mode/thresholds):**

```
Offset  Size  Type       Field
------  ----  --------   -----
0       1     uint8      Relay index
1       1     uint8      Mode
2       2     uint16     Reserved
4       4     float32_le Threshold ON
8       4     float32_le Threshold OFF
------  ----
Total:  12 bytes
```

**Notify:** Sent when relay state changes (ON↔OFF) or after a write.

### Live Values

**Characteristic:** Live Values (`...0032`), Read / Notify

Per-input live sensor readings for gauge/tile clients (frame type `0x06`). The
host scans `inputs[]` every 500 ms and notifies one `PreobdLiveValue` per input
whose value/flags/units changed, plus a full re-send every 5 s (heartbeat) so a
mid-session subscriber catches up within one heartbeat. Read returns the most
recent frame. `value` is in **display units** (already converted device-side —
contrast the Alarm Notify payload, which is base units); render it against the
input's `units` string from `SYSTEM DUMP JSON`, joining on the dump's per-input
`idx` key (= `inputIndex` here).

```
Offset  Size  Type       Field
------  ----  --------   -----
0       1     uint8      protocolVersion (PREOBD_BLE_PROTOCOL_VERSION = 2)
1       1     uint8      inputIndex   (inputs[] slot; == DUMP JSON "idx")
2       1     uint8      flags        bit0 ENABLED (slot occupied + enabled),
                                      bit1 VALID (0 = sensor fault / non-finite)
3       1     uint8      unitsIndex   (units registry index at emit)
4       2     uint16_le  sequence     (monotonic, wraps at 65535)
6       2     uint16_le  reserved     (0)
8       4     float32_le value        (display units; 0.0 when !VALID)
12      4     uint32_le  timestampMs  (device millis() at emit)
------  ----
Total:  16 bytes
```

### OTA Firmware Updates

**Characteristics:** OTA Control (`...0040`) + OTA Data (`...0041`)

Updates the **main MCU** (the Feather STM32F405 today) while preOBD keeps
running. The nRF only relays: the main MCU stages `firmware.ota` (the build's
own file, a 64-byte manifest and the image) in its SPI flash, checks it, and
copies the running firmware to a backup; installing is the CLI's
`SYSTEM UPDATE INSTALL CONFIRM` in CONFIG mode, sent like any command. The nRF's
own firmware updates through Nordic DFU, never through these characteristics.
Constants: `PREOBD_OTA_*` in `ble_gatt_defs.h`.

**OTA Control write** (with response): one op.

| Op | Bytes | Meaning |
|---|---|---|
| `BEGIN` | `0x01` + the 64-byte manifest | Start, or resume the same image (`RESUME`) |
| `END` | `0x03` | Report (the check starts by itself after the last byte) |
| `ABORT` | `0x04` | Drop the transfer, or a staged image |
| `QUERY` | `0x05` | Report the state |
| `RESET_MCU` | `0x10` | The nRF pulses the main MCU's reset line, only if the MCU has sent nothing for 10 s; otherwise `REFUSED` |

**OTA Data write** (without response): `offset` (u32 LE, from the start of
`firmware.ota`, so the first data byte is at 64) + image bytes; at MTU 247 up
to 240 bytes per write.

**OTA Control notify:** a 9-byte `STATUS`, to the central that sent `BEGIN`.

```
Byte 0:    0x01 (STATUS)
Byte 1:    op answered (0 = unprompted)
Byte 2:    the update journal's state (IDLE 0, CONFIRMED 1, RECEIVING 2, STAGED 3,
           BACKUP_READY 4, INSTALL_REQUESTED 5, INSTALLING 6, TESTING 7, ROLLBACK 8,
           ROLLED_BACK 9); 0xFF = from the nRF, not the main MCU
Byte 3:    code (below)
Bytes 4-7: next, u32 LE: the offset to send next
Byte 8:    window: DATA writes allowed in flight past next
```

Codes: `OK` 0, `RESUME` 1, `BAD_MANIFEST` 2, `WRONG_BOARD` 3, `TOO_BIG` 4,
`BUSY` 5, `OUT_OF_ORDER` 6, `FLASH_ERROR` 7, `HASH_FAIL` 8, `STAGED` 9,
`BACKUP_READY` 10, `NOT_STARTED` 11, `OLD_BOOTLOADER` 12, `WAIT` 13,
`NO_FLASH` 14, `BAD_REQUEST` 15, `BACKUP_FAILED` 16, `REFUSED` 17,
`RESET_SENT` 18, `NO_LINK` 19.

**A client's loop (go-back-N):**
1. Write `BEGIN`. `OK` or `RESUME` gives `next`; the window is 0 at first (the
   board clears flash for the image).
2. Wait for a `STATUS` with a window above 0, then keep at most `window` writes
   past the last `next` heard. The board acknowledges every ~1 KB.
3. On `OUT_OF_ORDER` (a write was lost), or no `STATUS` for ~2 s, carry on
   from `next` (send `QUERY` if nothing comes). On `NOT_STARTED` (the board
   reset), send `BEGIN` again: it resumes.
4. After the last byte the window closes while the board checks the image:
   `STAGED`, then `BACKUP_READY` arrive unprompted. Then send the install
   command on the CLI.

**One transfer, one central:** another central's OTA writes get `BUSY` (state
`0xFF`) until the bound central has been disconnected for 30 s; the same device
reconnecting carries on at once. A transfer over USB holds the board against a
different image the same way. Bench client: `tools/bench/ota_ble.py`.

## Coprocessor UART Protocol

> **Status:** Specification only. Required for Tier 2 features.

For Tier 1, the nRF bridges BLE↔UART transparently (raw text passthrough, no framing). For Tier 2, the UART link needs framing so multiple message types can share the connection.

### Frame Format

```
Byte 0:     Start marker: 0xAA
Byte 1:     Message type
Bytes 2-3:  Payload length (uint16_le, max 512)
Bytes 4+:   Payload (variable length)
Last byte:  CRC8 of bytes 1 through end of payload
```

### Message Types

| Type | Direction | Description |
|------|-----------|-------------|
| `0x01` | nRF → MCU | Text command from BLE client |
| `0x02` | MCU → nRF | Text command response |
| `0x03` | MCU → nRF | System status update |
| `0x04` | MCU → nRF | Alarm event |
| `0x05` | MCU → nRF | Relay state change |
| `0x06` | MCU → nRF | Live input value (16-byte binary per input) |
| `0x10` | nRF → MCU | Connection event (connect/disconnect) |
| `0x20` | nRF → MCU | Main-MCU firmware update op (OTA Control/Data relayed; `LINK_OK`) |
| `0x21` | MCU → nRF | Firmware update `STATUS` (relayed as the notify) or `LINK_CHECK` |
| `0xFF` | Both | Ping/keepalive |

### Backward Compatibility

When the nRF detects that the main MCU does not respond to framed messages (no valid CRC8 responses within 2 seconds of connection), it falls back to Tier 1 transparent passthrough mode. This allows any existing preOBD firmware to work with the nRF coprocessor without modification.

## Web Bluetooth Integration

### Browser Support

| Browser | Platform | Status |
|---------|----------|--------|
| Chrome | Desktop (Windows, macOS, Linux) | Supported |
| Chrome | Android | Supported |
| Edge | Desktop | Supported (Chromium-based) |
| Opera | Desktop | Supported (Chromium-based) |
| Safari | macOS / iOS | Not supported |
| Firefox | All | Not supported |

**iOS workaround:** The third-party browser [Bluefy](https://apps.apple.com/app/bluefy-web-ble-browser/id1492822055) supports Web Bluetooth on iOS.

### Requirements

- **HTTPS or localhost:** Web Bluetooth requires a secure context. The webapp must be served over HTTPS or accessed via `localhost` / `127.0.0.1`.
- **User gesture:** `navigator.bluetooth.requestDevice()` must be triggered by a user gesture (button click, etc.).

### Device Discovery

The webapp requests devices advertising the preOBD Control Service UUID:

```javascript
const device = await navigator.bluetooth.requestDevice({
    filters: [
        { services: ['4f424400-7072-654f-4244-000000000001'] },  // preOBD
        { services: ['6e400001-b5a3-f393-e0a9-e50e24dcca9e'] },  // NUS
        { services: ['0000ffe0-0000-1000-8000-00805f9b34fb'] }    // HM-10
    ],
    optionalServices: [
        '4f424400-7072-654f-4244-000000000001',
        '6e400001-b5a3-f393-e0a9-e50e24dcca9e',
        '0000ffe0-0000-1000-8000-00805f9b34fb',
        0x180A
    ]
});
```

After connecting, the webapp probes for the preOBD service (full mode), then NUS (basic terminal mode), then HM-10 FFE0/FFE1 (HM-10 terminal mode). HM-10 devices cannot implement custom GATT services and rely on their proprietary `0xFFE0`/`0xFFE1` characteristic pair.

preOBD's own nRF52840 also exposes `FFE0`/`FFE1`, as its **BLE data channel** for phone apps (ARCHITECTURE §4.8). It carries one output at a time: the ELM327 emulator (the default; phone OBD apps) or RealDash frames (`OUTPUT ADD REALDASH BLE`; framed `0x31`, dropped by the nRF when the channel is busy). **The FFE0 service is registered before NUS** (`ble_services.cpp`), so it has the lower GATT handles: RealDash on Android takes whichever of NUS and FFE0 it finds first, and with NUS first it subscribed to NUS TX (CLI text only) and timed out (phone bench, 2026-11-10). Keep this order.

### Auto-Detection

```
Connect to device
    │
    ├── preOBD Control Service found?
    │     YES → Full mode
    │           • Command TX/RX via preOBD characteristics
    │           • System Status panel visible
    │           • Quick action buttons enabled
    │
    ├── NUS Service found?
    │     YES → Basic terminal mode
    │           • Command TX/RX via NUS characteristics
    │           • System Status panel shows firmware and board only
    │           • Terminal-only interface
    │
    └── HM-10 Service (0xFFE0) found?
          YES → HM-10 terminal mode
                • Single FFE1 characteristic for both TX and RX
                • System Status panel shows firmware and board only
                • Terminal-only interface
```

## Security

### Tier 1 (Current)

Tier 1 relies on standard BLE pairing. No application-level authentication. The preOBD text command interface has a mode gate (CONFIG vs. RUN) that prevents accidental configuration changes during operation:

- **RUN mode:** Read-only commands only (LIST, INFO, VERSION, etc.)
- **CONFIG mode:** Full access (SET, RELAY, OUTPUT, SAVE, etc.)
- Mode switch: `CONFIG` / `RUN` commands

### Tier 2 (Future)

Tier 2 should implement:

- **BLE bonding:** Paired devices stored in nRF flash. Only bonded devices can access the Extended Service.
- **Encrypted characteristics:** Extended Service characteristics require an encrypted link (MITM protection).
- **Authenticated writes:** Configuration writes (relay, OTA) require a bonded connection.
- **OTA security:** Firmware images should be signed. The nRF verifies the signature before applying the update.

## Implementation Notes

### nRF52840 (Primary Target)

The nRF52840 is the primary BLE target, either as a standalone dev board or integrated into a custom PCB. It runs its own firmware implementing the GATT profile defined here.

**BLE stack options:**
- **Nordic nRF Connect SDK (Zephyr-based):** Recommended for production. Full BLE 5.x support, DFU/OTA built-in.
- **Arduino + Adafruit Bluefruit library:** Simpler for prototyping on Adafruit nRF52840 boards.
- **Zephyr RTOS (standalone):** Alternative to nRF Connect SDK.

**Hardware connection:**
- UART TX/RX between nRF and main MCU at 115200 baud (configurable)
- Optional: GPIO for reset control, flow control (CTS/RTS)
- Power: 3.3V (nRF52840 is 3.3V logic — level shifting needed for 5V MCUs like Mega)

### ESP32 NimBLE (Potential Future Work)

ESP32-S3 and ESP32-C3 could implement the same GATT profile using the NimBLE library, replacing the current `ESP32_BleSerial` transport. This would provide native BLE without an external coprocessor. Not implemented in this version — ESP32 BLE support remains as the existing transparent serial pipe via `BleSerial`.

### External AT-Command Modules

Modules like Adafruit Bluefruit (nRF51-based) support custom GATT via AT commands (`AT+GATTADDSERVICE`, `AT+GATTADDCHAR`). These could potentially implement the preOBD GATT profile through AT command configuration. However, performance and reliability may be limited compared to native nRF52840 implementations.

### HM-10 and Similar UART Bridges

The HM-10 and similar transparent BLE UART modules cannot support custom GATT services. They work with preOBD as simple serial pipes via the existing `SerialTransport`. The webapp detects these devices via their proprietary `0xFFE0` service UUID and uses the single `0xFFE1` characteristic for both TX and RX — referred to as HM-10 terminal mode. This is distinct from NUS: HM-10 modules expose `0xFFE0/0xFFE1`; NUS devices expose `6E400001...`.

## Reference

### File Locations

| File | Description |
|------|-------------|
| `src/outputs/applink/ble_gatt_defs.h` | UUID constants, binary struct definitions, protocol version |
| `webapp/index.html` | Web Bluetooth reference webapp |
| `docs/architecture/BLE_GATT_PROFILE.md` | This specification |
| `docs/reference/SERIAL_COMMANDS.md` | Complete text command reference |
| `docs/architecture/TRANSPORT_ARCHITECTURE.md` | Transport abstraction layer architecture |

### UUID Quick Reference

| Name | UUID |
|------|------|
| preOBD Control Service | `4f424400-7072-654f-4244-000000000001` |
| Command TX | `4f424400-7072-654f-4244-000000000010` |
| Command RX | `4f424400-7072-654f-4244-000000000011` |
| System Status | `4f424400-7072-654f-4244-000000000020` |
| preOBD Extended Service | `4f424400-7072-654f-4244-000000000002` |
| Alarm Notify | `4f424400-7072-654f-4244-000000000030` |
| Relay Control | `4f424400-7072-654f-4244-000000000031` |
| Live Values | `4f424400-7072-654f-4244-000000000032` |
| OTA Control | `4f424400-7072-654f-4244-000000000040` |
| OTA Data | `4f424400-7072-654f-4244-000000000041` |
| NUS Service | `6e400001-b5a3-f393-e0a9-e50e24dcca9e` |
| NUS RX | `6e400002-b5a3-f393-e0a9-e50e24dcca9e` |
| NUS TX | `6e400003-b5a3-f393-e0a9-e50e24dcca9e` |
