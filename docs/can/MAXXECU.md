# MAXXECU: MaxxECU's default CAN output for gauges and dashes

`MAXXECU` is an [output](../reference/SERIAL_COMMANDS.md#listing-and-changing-outputs)
that sends preOBD's sensors as the CAN frames a MaxxECU broadcasts (*MaxxECU
default CAN output protocol*, version 1.3). It is for a gauge, dash or logger
with a MaxxECU setting.

```
BUS CAN CAN1 BAUDRATE 500000
BUS CAN CAN1 ENABLE
OUTPUT ADD MAXXECU CAN1 [INTERVAL <ms>]     # 20-60000 ms, default 20
```

Not on every board: the Mega 2560 doesn't have it.

> Checked against MaxxECU's own DBC file, with the frames read off a real
> 500 kbit/s bus. **Not yet checked with a real gauge or dash**, so compare its
> readings with preOBD's before you rely on them.

## The bus

MaxxECU's output runs at **500 kbit/s**, so `MAXXECU` is refused on a bus at any
other rate, and `BUS CAN <bus> BAUDRATE` won't move the rate while a `MAXXECU`
output is enabled there.

The [gauge-network rules of `PREOBD`](README.md#gauge-network-not-car-network)
apply as they are: it is refused on the bus CAN input reads and on a `LISTEN`
bus, and something on the bus must ACK its frames. It can share a bus with
`PREOBD`, `MEGASQUIRT`, `AEMNET` and `OBD`: their CAN IDs don't overlap. Never put it on a
bus that has a real MaxxECU on it: both would send the same IDs.

## The frames

Nine frames, 11-bit IDs, 8 bytes, **little-endian**, all at the output's interval
(default 20 ms, 50 Hz; a MaxxECU sends the slower ones at 10 Hz).

| ID | Bytes | MaxxECU channel | preOBD application | Raw value |
|---|---|---|---|---|
| 0x520 | 0-1 | RPM | `ENGINE_RPM` | rpm |
| | 2-3 | Throttle position | `THROTTLE_POSITION` | % × 10 |
| | 4-5 | MAP | `MAP_PRESSURE` | kPa absolute × 10 |
| 0x522 | 6-7 | Vehicle speed | `VEHICLE_SPEED` | km/h × 10 |
| 0x530 | 0-1 | Battery voltage | `PRIMARY_BATTERY` | V × 100 |
| | 2-3 | Baro pressure | `BAROMETRIC_PRESSURE` | kPa absolute × 10 |
| | 4-5 | Intake air temp | `INTAKE_AIR_TEMP` | °C × 10 |
| | 6-7 | Coolant temp | `COOLANT_TEMP` | °C × 10 |
| 0x531 | 6-7 | EGT 1 | `EGT` 1 | °C |
| 0x532 | 0-7 | EGT 2-5 | `EGT` 2-5 | °C |
| 0x533 | 0-5 | EGT 6-8 | `EGT` 6-8 | °C |
| 0x536 | 4-5 | Oil pressure | `OIL_PRESSURE` | kPa gauge × 10 |
| | 6-7 | Oil temp | `OIL_TEMP` | °C × 10 |
| 0x537 | 0-1 | Fuel pressure 1 | `FUEL_PRESSURE` | kPa gauge × 10, unsigned |
| 0x540 | 4-5 | Transmission temp | `TRANS_TEMP` | °C × 10 |
| | 6-7 | Differential temp | `DIFF_TEMP` | °C × 10 |

Every field is signed except fuel pressure. Several inputs of one application
(`EGT` 1 to 8) are numbered in pin order, as in
[`PREOBD`](README.md#which-input-goes-in-which-signal). `OUTPUT <id>` lists
which input fills each signal.

- Oil pressure and temperature were added in version 1.3 of the protocol. A
  gauge that only knows version 1.2 won't show them.
- The other fields are 0, including "EGT highest" and "EGT difference": show the
  EGTs themselves.
- `BOOST_PRESSURE` is not sent: fit a MAP sensor as `MAP_PRESSURE`.

### Oil and fuel pressure

MaxxECU's document doesn't say whether oil and fuel pressure are gauge or
absolute. preOBD sends **gauge** pressure, so an engine at rest reads 0. If your
gauge shows about 100 kPa (14.5 psi) too little, it subtracts the atmosphere
itself: please tell us which gauge it is.

## No data

The protocol has no "not available" value, so `MAXXECU` does as
[`HALTECH`](HALTECH.md#no-data) does:

- a field whose input is not fitted, disabled, faulted or has no reading yet is
  **0**. A gauge shows that as 0 kPa or 0 °C, not as a missing sensor;
- a frame none of whose signals has an input routed to this output is **not
  sent**.

`SET <pin> ROUTE <id> DISABLE` takes one input off this output.

## Bus load

All nine frames at the default 20 ms are about 10% of a 500 kbit/s bus.
`OUTPUT <id>` prints the estimate for its interval and the count of passes that
were skipped or unACKed.
