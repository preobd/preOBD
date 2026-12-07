/*
 * json_float.h - a float in JSON with the 9 significant digits it needs
 *
 * ArduinoJson stores a value that fits in a float AS a float (VariantImpl.hpp:
 * setFloat) and prints a 4-byte float with only 6 significant digits
 * (TextFormatter.hpp: `sizeof(T) >= 8 ? 9 : 6`), so a value could not survive
 * DUMP -> IMPORT or DUMP -> CLI: a Steinhart B of 0.0002341 came back as
 * 0.000234, and 80 psi stored as 5.5157957 bar dumped as 5.51580, which a
 * client sending it back writes as a different float. Casting to double doesn't
 * help: the library narrows it straight back. So render the number here with
 * nine significant digits and hand ArduinoJson finished text (serialized() with
 * a non-const char* copies the buffer).
 *
 * The trade-off is cosmetic: an inexact decimal dumps as 1.02100003 rather
 * than 1.02. Exactness wins: clients round-trip these values (#130).
 *
 * Header-only so the native tests that #include rules_json.cpp get it too.
 */

#ifndef JSON_FLOAT_H
#define JSON_FLOAT_H

#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

template <typename TKey>
static inline void jsonSetFloat(JsonObject obj, TKey key, float value) {
    if (!isfinite(value)) {          // JSON has no NaN/Inf spelling
        obj[key] = 0;
        return;
    }

    // Nine significant digits: shift the decimal count by the exponent.
    int decimals = 8;
    float magnitude = fabsf(value);
    if (magnitude > 0.0f) {
        decimals = 8 - (int)floorf(log10f(magnitude));
        if (decimals < 0) decimals = 0;
        if (decimals > 30) decimals = 30;
    }

    char buf[48];
    dtostrf(value, 0, (unsigned char)decimals, buf);

    // Trim the trailing zeros dtostrf's fixed-notation output leaves behind
    // ("2200.00000" -> "2200"), keeping the dump readable.
    char* dot = strchr(buf, '.');
    if (dot != nullptr) {
        char* end = buf + strlen(buf) - 1;
        while (end > dot && *end == '0') *end-- = '\0';
        if (end == dot) *end = '\0';
    }
    obj[key] = serialized(buf);
}

#endif // JSON_FLOAT_H
