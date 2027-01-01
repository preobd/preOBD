# MEGASQUIRT: MegaSquirt's CAN broadcast for gauges and dashes

`MEGASQUIRT` is an [output](../reference/SERIAL_COMMANDS.md#listing-and-changing-outputs)
that sends preOBD's sensors as the CAN frames a MegaSquirt-2 (MS2/Extra) or
MegaSquirt-3 ECU broadcasts (*CAN realtime data broadcasting format*,
2016-02-17). It is for a gauge, dash or gauge adapter with a MegaSquirt setting.

```
BUS CAN CAN1 BAUDRATE 500000
BUS CAN CAN1 ENABLE
OUTPUT ADD MEGASQUIRT CAN1 [INTERVAL <ms>]     # 20-60000 ms, default 50
```

Not on every board: the Mega 2560 doesn't have it.

> Checked against the protocol document, byte by byte, with the frames read off
> a real 500 kbit/s bus. **Not yet checked with a
> real gauge or dash**, so compare its readings with preOBD's before you rely on them.

## Oil pressure and the generic sensors

MegaSquirt has no channel named oil pressure. Its users wire the sensor to a
"generic sensor input" and tell the gauge which one it is. preOBD always uses
the same four:

| Generic sensor | preOBD application | Unit |
|---|---|---|
| 1 | `OIL_PRESSURE` | psi (gauge pressure) |
| 2 | `FUEL_PRESSURE` | psi (gauge pressure) |
| 3 | `OIL_TEMP` | °F |
| 4 | `TRANS_TEMP` | °F |

On the gauge, choose generic sensor 1 for oil pressure. MegaSquirt's document
gives these channels no unit, so psi is preOBD's choice: if the gauge asks for
the sensor's unit or range, tell it psi. If the reading is out by a factor of
about 7 or 14.5, the gauge expects kPa or bar.

## The bus

MegaSquirt's broadcast runs at **500 kbit/s**, so `MEGASQUIRT` is refused on a
bus at any other rate, and `BUS CAN <bus> BAUDRATE` won't move the rate while a
`MEGASQUIRT` output is enabled there.

The [gauge-network rules of `PREOBD`](README.md#gauge-network-not-car-network)
apply as they are: it is refused on the bus CAN input reads and on a `LISTEN`
bus, and something on the bus must ACK its frames. It can share a bus with
`PREOBD`, `MAXXECU`, `AEMNET` and `OBD`: their CAN IDs don't overlap. Never put it on a bus that has
a real MegaSquirt on it: both would send the same IDs.

## The frames

A MegaSquirt has two broadcasts, and a gauge may read either or both, so
`MEGASQUIRT` sends both, on their default IDs. 11-bit IDs, 8 bytes,
**big-endian**, all at the output's interval (default 50 ms, 20 Hz).

**Simplified dash broadcasting** (base ID 1512):

| ID | Bytes | MegaSquirt channel | preOBD application | Raw value |
|---|---|---|---|---|
| 0x5E8 (1512) | 0-1 | map | `MAP_PRESSURE` | kPa absolute × 10 |
| | 2-3 | rpm | `ENGINE_RPM` | rpm |
| | 4-5 | clt | `COOLANT_TEMP` | °F × 10 |
| | 6-7 | tps | `THROTTLE_POSITION` | % × 10 |
| 0x5E9 (1513) | 4-5 | mat | `INTAKE_AIR_TEMP` | °F × 10 |
| 0x5EA (1514) | 4-5 | egt1 | `EGT` 1 | °F × 10 |
| 0x5EB (1515) | 0-1 | batt | `PRIMARY_BATTERY` | V × 10 |
| | 2-3 | sensors1 | `OIL_PRESSURE` | psi × 10 |
| | 4-5 | sensors2 | `FUEL_PRESSURE` | psi × 10 |
| 0x5EC (1516) | 0-1 | VSS1 | `VEHICLE_SPEED` | m/s × 10 |

**Advanced realtime data** (base ID 1520 + group), the groups preOBD can fill:

| ID | Group | Bytes | MegaSquirt channel | preOBD application | Raw value |
|---|---|---|---|---|---|
| 0x5F0 (1520) | 0 | 6-7 | rpm | `ENGINE_RPM` | rpm |
| 0x5F2 (1522) | 2 | 0-1 | baro | `BAROMETRIC_PRESSURE` | kPa absolute × 10 |
| | | 2-3 | map | `MAP_PRESSURE` | kPa absolute × 10 |
| | | 4-5 | mat | `INTAKE_AIR_TEMP` | °F × 10 |
| | | 6-7 | clt | `COOLANT_TEMP` | °F × 10 |
| 0x5F3 (1523) | 3 | 0-1 | tps | `THROTTLE_POSITION` | % × 10 |
| | | 2-3 | batt | `PRIMARY_BATTERY` | V × 10 |
| 0x5FD (1533) | 13 | 0-7 | sensors1-4 | see above | psi × 10, °F × 10 |
| 0x606 (1542) | 22 | 0-7 | egt1-4 | `EGT` 1-4 | °F × 10 |
| 0x607 (1543) | 23 | 0-7 | egt5-8 | `EGT` 5-8 | °F × 10 |
| 0x61A (1562) | 42 | 0-1 | VSS1 | `VEHICLE_SPEED` | m/s × 10 |

Every field is signed except rpm and speed. Several inputs of one application
(`EGT` 1 to 8) are numbered in pin order, as in
[`PREOBD`](README.md#which-input-goes-in-which-signal). `OUTPUT <id>` lists
which input fills each signal.

Not sent: preOBD's other applications, which MegaSquirt has no channel for, and
MegaSquirt's fuel, ignition and lambda channels, which preOBD doesn't measure
(they are 0). Boost gauges read `map`: fit a MAP sensor as `MAP_PRESSURE`;
`BOOST_PRESSURE` is not sent.

## No data

The protocol has no "not available" value, so `MEGASQUIRT` does as
[`HALTECH`](HALTECH.md#no-data) does:

- a field whose input is not fitted, disabled, faulted or has no reading yet is
  **0**. A gauge shows that as 0 psi or 0 °F, not as a missing sensor;
- a frame none of whose signals has an input routed to this output is **not
  sent**.

`SET <pin> ROUTE <id> DISABLE` takes one input off this output.

## Bus load

All twelve frames at the default 50 ms are about 5% of a 500 kbit/s bus, 13% at
20 ms. `OUTPUT <id>` prints the estimate for its interval and the count of
passes that were skipped or unACKed.
