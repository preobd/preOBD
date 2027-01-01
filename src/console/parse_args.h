/*
 * parse_args.h - Read the numbers in a command (#818, #819)
 *
 * atoi() returns 0 for text it can't read and stops at the first character
 * that isn't a digit, and rule #0, action #0 and pin 0 all exist: "RULE DEL x"
 * deleted rule #0 and "SET D5 ..." configured pin 0. A typo must be refused,
 * so every number in a command goes through here: atof() has the same fault,
 * and made "ALARM MAX 12O" a limit of 12.
 */
#ifndef PARSE_ARGS_H
#define PARSE_ARGS_H

#include <stdint.h>

/** Digits only, start to end, 0..max. False (and `*out` untouched) otherwise. */
bool parseUint(const char* text, uint16_t max, uint16_t* out);

/** The same, up to 32 bits. */
bool parseUint32(const char* text, uint32_t max, uint32_t* out);

/** A finite decimal number, start to end: -1.5, 2.54e-6. Not nan, inf or 0x10. */
bool parseNumber(const char* text, float* out);

/**
 * A PID: 12 or 0x0C. False when it isn't a number at all; one that is too big
 * comes back above 0xFF, for the caller to refuse.
 */
bool parsePidLiteral(const char* text, uint16_t* out);

/** parseUint32() that says why it refused: "ERROR: '<text>' is not a whole number ...". */
bool readWhole(const char* text, uint32_t max, uint32_t* out);

/** `count` arguments as numbers; names the first that isn't one, and returns false. */
bool readNumbers(const char* const* args, uint8_t count, float* out);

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
