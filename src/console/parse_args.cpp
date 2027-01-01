/*
 * parse_args.cpp - see parse_args.h
 */
#include "parse_args.h"

#include <Arduino.h>
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "../config.h"
#include "../core/message_api.h"
#include "../buses/pinctrl/board_pins.h"
#include "../inputs/input.h"
#include "../inputs/input_manager.h"  // inputs[]
#include "../rules/rules_types.h"     // RULES_ID_NONE

#ifndef FLASHMEM   // Teensy-only attribute: cold code in flash, not RAM1
#define FLASHMEM
#endif

FLASHMEM bool parseUint32(const char* text, uint32_t max, uint32_t* out) {
    if (text == nullptr || *text == '\0') return false;
    uint32_t v = 0;
    for (const char* p = text; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        const uint8_t digit = (uint8_t)(*p - '0');
        if (digit > max || v > (max - digit) / 10) return false;   // before it can overflow
        v = v * 10 + digit;
    }
    *out = v;
    return true;
}

FLASHMEM bool parseUint(const char* text, uint16_t max, uint16_t* out) {
    uint32_t v;
    if (!parseUint32(text, max, &v)) return false;
    *out = (uint16_t)v;
    return true;
}

FLASHMEM bool parseNumber(const char* text, float* out) {
    if (text == nullptr || *text == '\0') return false;
    for (const char* p = text; *p; p++) {   // strtod also takes nan, inf, hex and leading spaces
        const char c = *p;
        if (!((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+' || c == 'e' || c == 'E')) return false;
    }
    char* end = nullptr;
    const float v = (float)strtod(text, &end);   // strtod: avr-libc has no strtof
    if (end == text || *end != '\0' || !isfinite(v)) return false;
    *out = v;
    return true;
}

FLASHMEM bool parsePidLiteral(const char* text, uint16_t* out) {
    if (text == nullptr || *text == '\0') return false;
    const bool hex = text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    const char* p = hex ? text + 2 : text;
    if (*p == '\0') return false;
    uint16_t v = 0;
    for (; *p; p++) {
        if (!(hex ? isxdigit((unsigned char)*p) : isdigit((unsigned char)*p))) return false;
        const uint8_t digit = isdigit((unsigned char)*p) ? *p - '0' : toupper((unsigned char)*p) - 'A' + 10;
        if (v <= 0xFF) v = v * (hex ? 16 : 10) + digit;   // past 0xFF it only has to stay there
    }
    *out = v;
    return true;
}

FLASHMEM bool readWhole(const char* text, uint32_t max, uint32_t* out) {
    if (parseUint32(text, max, out)) return true;
    msg.control.print(FTXT("ERROR: '"));
    msg.control.print(text);
    msg.control.print(FTXT("' is not a whole number from 0 to "));
    msg.control.println((unsigned long)max);
    return false;
}

FLASHMEM bool readNumbers(const char* const* args, uint8_t count, float* out) {
    for (uint8_t i = 0; i < count; i++) {
        if (parseNumber(args[i], &out[i])) continue;
        msg.control.print(FTXT("ERROR: '"));
        msg.control.print(args[i]);
        msg.control.println(FTXT("' is not a number"));
        return false;
    }
    return true;
}

FLASHMEM bool parseRecordId(const char* text, uint8_t* out) {
    uint16_t v;
    if (!parseUint(text, RULES_ID_NONE - 1, &v)) return false;
    *out = (uint8_t)v;
    return true;
}

FLASHMEM int refuseRuleId(const char* text) {
    msg.control.print(FTXT("ERROR: '"));
    msg.control.print(text);
    msg.control.println(FTXT("' is not a rule id. RULE LIST shows them"));
    return 1;
}

static FLASHMEM uint8_t refusePin(const char* text, bool* isValid) {
    if (isValid) *isValid = false;
    msg.control.print(FTXT("ERROR: '"));
    msg.control.print(text);
    msg.control.println(FTXT("' is not a pin. Use a pin number, A<n>, I2C:<n> or CAN:<n>"));
    return 0;
}

FLASHMEM uint8_t parsePin(const char* pinStr, bool* isValid) {
    if (!pinStr) {
        if (isValid) *isValid = false;
        return 0;
    }

    if (isValid) *isValid = true;

    // Handle "I2C" keyword for I2C sensors (BME280, etc).
    // Virtual pins are PIN_I2C_BASE..PIN_I2C_MAX (13 slots, well above real
    // pin numbers) — see the PIN ALLOCATION block in input.h, the single
    // source of truth for this range (#368).
    //
    // Source of truth is the inputs[] array, NOT a static counter. A static
    // counter advances on every parsePin() call regardless of whether the
    // command went on to allocate a slot — so a typo like
    // `SET I2C SENSOR DOESNOTEXIST` would burn a virtual pin number, and
    // 13 such typos would falsely report "too many I2C sensors" until reboot
    // (#196).
    if (strcasecmp(pinStr, "I2C") == 0) {
        uint8_t highest = PIN_I2C_BASE - 1;  // start before I2C range
        for (uint8_t i = 0; i < MAX_INPUTS; i++) {
            if (inputs[i].pin >= PIN_I2C_BASE && inputs[i].pin <= PIN_I2C_MAX) {
                if (inputs[i].pin > highest) highest = inputs[i].pin;
            }
        }
        uint8_t next = highest + 1;
        if (next > PIN_I2C_MAX) {
            msg.control.println(FTXT("ERROR: Too many I2C sensors configured (max 13)"));
            if (isValid) *isValid = false;
            return 0;
        }
        return next;
    }

    // Handle "I2C:n" format for referencing existing I2C sensors (e.g., "I2C:0", "I2C:1")
    if (strncasecmp(pinStr, "I2C:", 4) == 0) {
        uint16_t i2cIndex;
        if (!parseUint(pinStr + 4, 0xFFFF, &i2cIndex)) return refusePin(pinStr, isValid);

        // Validate I2C index range (0-12 for 13 total I2C sensors). MUST agree
        // with the "I2C" allocator branch above (PIN_I2C_BASE..PIN_I2C_MAX) —
        // a prior mismatch let this branch accept index 13 (pin 0xFD) even
        // though the allocator could never hand that pin out (#368).
        if (i2cIndex > (PIN_I2C_MAX - PIN_I2C_BASE)) {
            msg.control.print(FTXT("ERROR: I2C index "));
            msg.control.print(i2cIndex);
            msg.control.println(FTXT(" out of range (valid: 0-12)"));
            if (isValid) *isValid = false;
            return 0;
        }

        // Convert I2C index to virtual pin number
        uint8_t virtualPin = PIN_I2C_BASE + i2cIndex;
        return virtualPin;
    }

    // Handle "CAN" keyword for CAN-imported sensors (OBD-II, J1939, custom).
    // Virtual pins are 0xC0..0xDF (32 slots).
    //
    // Same approach as the I2C branch above: scan inputs[] for the highest
    // allocated CAN pin and return the next slot. The previous implementation
    // kept a static counter that advanced on every parse, which leaked slots
    // on failed commands (#196) — the rebase loop only fired when at least
    // one CAN slot was already allocated, so a fresh boot followed by typos
    // would still burn through the range.
    if (strcasecmp(pinStr, "CAN") == 0) {
        uint8_t highest = 0xBF;  // start before CAN range
        for (uint8_t i = 0; i < MAX_INPUTS; i++) {
            if (inputs[i].pin >= 0xC0 && inputs[i].pin < 0xE0) {
                if (inputs[i].pin > highest) highest = inputs[i].pin;
            }
        }
        uint8_t next = highest + 1;
        if (next >= 0xE0) {
            msg.control.println(FTXT("ERROR: Too many CAN sensors configured (max 32)"));
            if (isValid) *isValid = false;
            return 0;
        }
        return next;
    }

    // Handle "CAN:n" format for referencing existing CAN sensors (e.g., "CAN:0", "CAN:1")
    if (strncasecmp(pinStr, "CAN:", 4) == 0) {
        uint16_t canIndex;
        if (!parseUint(pinStr + 4, 0xFFFF, &canIndex)) return refusePin(pinStr, isValid);

        // Validate CAN index range (0-31 for 32 total CAN sensors)
        if (canIndex > 31) {
            msg.control.print(FTXT("ERROR: CAN index "));
            msg.control.print(canIndex);
            msg.control.println(FTXT(" out of range (valid: 0-31)"));
            if (isValid) *isValid = false;
            return 0;
        }

        // Convert CAN index to virtual pin number
        uint8_t virtualPin = 0xC0 + canIndex;
        return virtualPin;
    }

    // Analog pins. A<n> -> physical pin via the shared analog map, which
    // resolves through the core A* constants so non-contiguous Teensy A-names
    // (4.1 A14..A17 = pins 38..41, not A0+14; 3.x worse) land on the right pin
    // instead of `A0 + n` (#302).
    if (toupper(pinStr[0]) == 'A') {
        uint16_t analogNum;
        if (!parseUint(pinStr + 1, 0xFFFF, &analogNum)) return refusePin(pinStr, isValid);
        if (analogNum >= analogPinCount()) {
            if (isValid) *isValid = false;
            msg.control.print(FTXT("ERROR: Pin A"));
            msg.control.print(analogNum);
            msg.control.print(FTXT(" not available (this board supports A0-A"));
            msg.control.print(analogPinCount() - 1);
            msg.control.println(FTXT(")"));
            return 0;
        }
        return analogPinForIndex((uint8_t)analogNum);
    }

    // Digital pins: any pin the core says this board has (board_pins.h, #570).
    // Read as 16 bits first, so "300" isn't narrowed to pin 44.
    uint16_t num;
    if (!parseUint(pinStr, 0xFFFF, &num)) return refusePin(pinStr, isValid);
    if (num > 0xFF || !boardHasPin((uint8_t)num)) {
        if (isValid) *isValid = false;
        msg.control.print(FTXT("ERROR: Pin "));
        msg.control.print(num);
        msg.control.println(FTXT(" does not exist on this board"));
        return 0;
    }
    return (uint8_t)num;
}
