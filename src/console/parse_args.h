/*
 * parse_args.h - Read the numbers in a command: pins and record ids (#818)
 *
 * atoi() returns 0 for text it can't read and stops at the first character
 * that isn't a digit, and rule #0, action #0 and pin 0 all exist: "RULE DEL x"
 * deleted rule #0 and "SET D5 ..." configured pin 0. A typo must be refused,
 * so anything that picks a pin or a record goes through here.
 */
#ifndef PARSE_ARGS_H
#define PARSE_ARGS_H

#include <stdint.h>

/** Digits only, start to end, 0..max. False (and `*out` untouched) otherwise. */
bool parseUint(const char* text, uint16_t max, uint16_t* out);

/** The id of a rule or an action, 0..254 (RULES_ID_NONE is no id). Prints nothing. */
bool parseRecordId(const char* text, uint8_t* out);

/** "ERROR: '<text>' is not a rule id ...". Returns 1, the handlers' error code. */
int refuseRuleId(const char* text);

/**
 * A pin argument: a pin number, A<n>, I2C:<n>, CAN:<n>, or the bare I2C / CAN
 * (the next free slot). `*isValid` false = refused, and the reason is printed.
 */
uint8_t parsePin(const char* pinStr, bool* isValid);

#endif // PARSE_ARGS_H
