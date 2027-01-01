# AEMNET: an AEM ECU's CAN frames for gauges and dashes

`AEMNET` is an [output](../reference/SERIAL_COMMANDS.md#listing-and-changing-outputs)
that sends preOBD's sensors as the CAN frames an AEM Infinity ECU broadcasts
([*AEMnet*](https://cdn.shopify.com/s/files/1/0036/0615/1235/files/AEMNet_170116_Public.pdf),
2017-01-16). It is for a gauge or dash that reads an AEM ECU, such as AEM's
X-Series AEMnet gauge (30-0312).

```
BUS CAN CAN1 BAUDRATE 500000
BUS CAN CAN1 ENABLE
OUTPUT ADD AEMNET CAN1 [INTERVAL <ms>]      # 20-60000 ms, default 20
```

Not on every board: the Mega 2560 doesn't have it.

> Checked against AEM's document, with the frames read off a real 500 kbit/s
> bus. **Not yet checked with a real gauge or dash**, so compare its readings
> with preOBD's before you rely on them.

## The bus

AEMnet runs at **500 kbit/s**, so `AEMNET` is refused on a bus at any other rate,
and `BUS CAN <bus> BAUDRATE` won't move the rate while an `AEMNET` output is
enabled there.

The [gauge-network rules of `PREOBD`](README.md#gauge-network-not-car-network)
apply as they are: it is refused on the bus CAN input reads and on a `LISTEN`
bus, and something on the bus must ACK its frames. Its IDs are 29-bit, so it can
share a bus with any other 500 kbit/s output. Never put it on a bus that has a
real AEM ECU on it: both would send the same IDs.

## The frames

Six frames, **29-bit IDs**, 8 bytes, **big-endian**, all at the output's interval
(default 20 ms, 50 Hz; an AEM ECU sends some of them at 25 or 5 Hz).

| ID | Bytes | AEM channel | preOBD application | Value of one bit | Range |
|---|---|---|---|---|---|
| 0x01F0A000 | 0-1 | Engine speed | `ENGINE_RPM` | 0.39063 rpm | 0 to 25,599 rpm |
| | 4-5 | Throttle | `THROTTLE_POSITION` | 0.0015259 % | 0 to 100 % |
| | 6 | Intake air temp | `INTAKE_AIR_TEMP` | 1 °C, signed | up to 127 °C (260 °F) |
| | 7 | Coolant temp | `COOLANT_TEMP` | 1 °C, signed | up to 127 °C (260 °F) |
| 0x01F0A003 | 2-3 | Vehicle speed | `VEHICLE_SPEED` | 0.0062865 km/h | 0 to 412 km/h |
| | 6-7 | Battery volts | `PRIMARY_BATTERY` | 0.0002455 V | 0 to 16.09 V |
| 0x01F0A004 | 0-1 | MAP | `MAP_PRESSURE` | 0.1 kPa absolute | 0 to 6,553 kPa |
| | 3 | Fuel pressure | `FUEL_PRESSURE` | 0.04 bar gauge | 0 to 10.2 bar (148 psi) |
| | 4 | Oil pressure | `OIL_PRESSURE` | 0.04 bar gauge | 0 to 10.2 bar (148 psi) |
| 0x01F0A007 | 3 | Baro press | `BAROMETRIC_PRESSURE` | 0.25 kPa absolute, from 50 kPa | 50 to 113.75 kPa |
| | 6 | Oil temp | `OIL_TEMP` | 1 °C, from -50 °C | -50 to 205 °C (401 °F) |
| 0x01F0A008 | 0 | Trans temp | `TRANS_TEMP` | 1 °C, from -50 °C | -50 to 205 °C (401 °F) |
| 0x01F0A009 | 0-1 | Brake pressure | `BRAKE_PRESSURE` | 0.006895 bar (0.1 psi) gauge | 0 to 451 bar |

A reading past the end of its range shows the end: coolant at 130 °C is sent as
127 °C, and a 24 V battery as 16.09 V. `OUTPUT <id>` lists which input fills each
signal.

- No AEM ECU frame carries exhaust gas or cylinder head temperature, so `EGT`
  and `CHT` are not sent.
- The other fields are 0. A gauge may list their channels too, with values that
  mean nothing: 0 is lambda 0.5 and ignition timing -17°. On the X-Series AEMnet
  gauge you can hide a channel (press PAGE and PEAK together).
- `BOOST_PRESSURE` is not sent: fit a MAP sensor as `MAP_PRESSURE`.

## No data

The protocol has no "not available" value, so `AEMNET` does as
[`HALTECH`](HALTECH.md#no-data) does:

- a field whose input is not fitted, disabled, faulted or has no reading yet is
  **0**. What a gauge shows for it depends on where the field starts: 0 psi for oil
  and fuel pressure, 0 °C (32 °F) for coolant and air, **-50 °C (-58 °F) for oil
  and transmission temperature**, 50 kPa for baro;
- a frame none of whose signals has an input routed to this output is **not
  sent**.

`SET <pin> ROUTE <id> DISABLE` takes one input off this output.

## Bus load

All six frames at the default 20 ms are about 8% of a 500 kbit/s bus.
`OUTPUT <id>` prints the estimate for its interval and the count of passes that
were skipped or unACKed.
