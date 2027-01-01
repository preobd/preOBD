/*
 * output_admission.h - May this output run where it is asked to? (#612, §14.4)
 *
 * One validator for every door: OUTPUT ADD / <id> ENABLE / <id> TRANSPORT,
 * JSON IMPORT, and the commands that change a stream under an output
 * (CONSOLE TRANSPORT, LOG TRANSPORT, BUS SERIAL <n> DISABLE | FRAMED ENABLE).
 *
 * The rules:
 *   - the format/transport pair must be compatible (output_table.h);
 *   - one format per stream: CSV may share a stream with the console and the
 *     log; REALDASH and ELM327 need the stream to themselves; no two enabled
 *     outputs share a stream;
 *   - a framed port (the nRF link) carries the console and ELM327 over BLE,
 *     never a raw stream output (2c adds RealDash's BLE channel);
 *   - BLE (the nRF's data channel, the phone's FFE1) carries one enabled
 *     output: ELM327 or RealDash (#612 2c; a second channel, #620, is not planned);
 *   - a CAN sender: not on LISTEN, not on CAN input's bus, no CAN ID shared
 *     with another enabled sender on its bus, and at the rate its format needs
 *     (HALTECH: 1 Mbit/s, MEGASQUIRT, MAXXECU and AEMNET: 500 kbit/s; §14.7 item 3);
 *   - one OBD output, one CSV on SD, one ELM327 on a serial port, one on BLE,
 *     one RealDash on BLE (the code that runs them exists once each).
 * Disabled outputs may coexist; they are checked when enabled.
 *
 * The checks read a SystemConfig (the live one, or JSON IMPORT's staged copy)
 * and the output table, and return the reason as a flash string, or nullptr
 * when the output is admitted.
 */

#ifndef OUTPUT_ADMISSION_H
#define OUTPUT_ADMISSION_H

#include <Arduino.h>
#include "output_table.h"

// May output `selfId` (OUT_ID_NONE for a new one) run as `format` on
// `transport`, enabled, beside the other enabled outputs in `table`?
// Where a loaded table holds two outputs with the same CAN IDs on one bus, the
// lowest enabled id keeps them (boot, LOAD, sync). A command changing output
// <selfId> passes yieldToAll: it is refused beside ANY other enabled output,
// so OUTPUT <id> TRANSPORT can't move a lower id onto a bus a higher one runs on.
const __FlashStringHelper* outputAdmitReason(uint8_t selfId, OutputFormat format, uint8_t transport,
                                            const SystemConfig& cfg, const OutputRecord* table,
                                            bool yieldToAll = false);

// Is there room for another output of this format/kind (the singletons)?
const __FlashStringHelper* outputAddLimitReason(OutputFormat format, uint8_t transport,
                                               const OutputRecord* table);

// The enabled output that needs `transport` to itself (REALDASH, ELM327), or
// any enabled output on it when `anyOutput`; OUT_ID_NONE if none. For the doors
// that put the console or the log on a stream, or change a serial port.
uint8_t outputOnStream(uint8_t transport, bool anyOutput, const OutputRecord* table);

// The other output that holds the one-per-kind slot of <format, transport>
// (OBD; CSV on SD; ELM327 on serial; ELM327 on BLE), or OUT_ID_NONE when
// <selfId> holds it. OUT_ID_NONE as selfId (OUTPUT ADD): any record there.
// Where a table could hold two (EEPROM load, JSON IMPORT, start), the lowest
// enabled id keeps the slot, else the lowest.
uint8_t outputSingletonHolder(uint8_t selfId, OutputFormat format, uint8_t transport,
                              const OutputRecord* table);

// One job per CAN bus (#632): is `transport` the CAN bus CAN input reads?
// (false for a non-CAN transport or with CAN input off). outputAdmitReason
// refuses an output there; separate so the rule is testable without CAN.
bool outputOnCanInputBus(uint8_t transport, const SystemConfig& cfg);

#if INCLUDE_CAN_LAYOUTS
// Is `transport`'s CAN bus at the rate `format` needs (outputFormatCanBaud)?
// True for a format that takes any rate or a transport that isn't CAN.
// outputAdmitReason refuses an output where it isn't; separate to be testable.
bool outputCanRateFits(uint8_t format, uint8_t transport, const SystemConfig& cfg);

// Do two CAN-sending formats own a CAN ID in common? OBD owns 0x7DF, 0x7E0 and
// 0x7E8; a layout (PREOBD, HALTECH ...) the IDs of its frames (can_layout_ids.h). Two enabled outputs
// on one bus with overlapping IDs are refused by outputAdmitReason, at every
// door (CLI, JSON staging, EEPROM load/start, syncOutputsToConfig).
bool outputCanIdsOverlap(OutputFormat a, OutputFormat b);
#endif

#endif // OUTPUT_ADMISSION_H
