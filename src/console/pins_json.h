/*
 * pins_json.h - SYSTEM PINS JSON: every digital pin and what holds it (#817)
 *
 * What a client needs to offer a pin for a digital sensor or a relay, which
 * SYSTEM DIAG PINS JSON can't: that one samples the analog pins only. Reads
 * the same three ownership sources as a claim (ARCHITECTURE.md §12.2) and
 * touches no pin: whether a digital pin is wired can't be measured without
 * changing its mode.
 */
#ifndef PINS_JSON_H
#define PINS_JSON_H

#include <Arduino.h>

#if SUPPORTS_JSON_EXPORT
/**
 * A JSON array, one object per pin with digital I/O, in pin order:
 *   pin      the number SET takes
 *   label    its A-name where it has one ("A2"), else the number
 *   state    "open", "input" (a configured input, enabled or not) or "in_use"
 *   by       input: its name; in_use: what holds it. Absent when open
 *   busRole  the bus signal it can carry ("I2C0 SDA"), where it has one
 *   caution  why it is a poor choice even when open (BOARD_CAUTION_PINS)
 */
void writePinsJson(Print& out);
#endif

#endif // PINS_JSON_H
