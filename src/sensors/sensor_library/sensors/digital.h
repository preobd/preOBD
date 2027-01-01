/*
 * digital.h - Digital Input Sensors
 *
 * Float switches and other digital on/off sensors. Both float switches read
 * 1 = level OK, 0 = level low (#729); they differ only in which switch state
 * means low (#730).
 */

#ifndef SENSOR_LIBRARY_SENSORS_DIGITAL_H
#define SENSOR_LIBRARY_SENSORS_DIGITAL_H

#include <Arduino.h>

// ===== PROGMEM STRINGS =====
static const char PSTR_FLOAT_SWITCH_NO[] PROGMEM = "FLOAT_SWITCH_NO";
static const char PSTR_FLOAT_SWITCH_NO_LABEL[] PROGMEM = "Float Switch, NO";
static const char PSTR_FLOAT_SWITCH_NO_DESC[] PROGMEM = "Normally open: closes on low level";
static const char PSTR_FLOAT_SWITCH_NC[] PROGMEM = "FLOAT_SWITCH_NC";
static const char PSTR_FLOAT_SWITCH_NC_LABEL[] PROGMEM = "Float Switch, NC";
static const char PSTR_FLOAT_SWITCH_NC_DESC[] PROGMEM = "Normally closed: opens on low level";

// ===== SENSOR ENTRIES (X-MACRO) =====
// X_SENSOR(name, label, description, readFunc, initFunc, measType, calType, defaultCal, minInterval, minVal, maxVal, hash, pinType, ref)
#define DIGITAL_SENSORS \
    X_SENSOR(PSTR_FLOAT_SWITCH_NO, PSTR_FLOAT_SWITCH_NO_LABEL, PSTR_FLOAT_SWITCH_NO_DESC, readFloatSwitchNO, initFloatSwitch, \
             MEASURE_DIGITAL, CAL_NONE, nullptr, SENSOR_READ_INTERVAL_MS, 0.0, 1.0, 0x7128, PIN_DIGITAL, REF_NONE) \
    X_SENSOR(PSTR_FLOAT_SWITCH_NC, PSTR_FLOAT_SWITCH_NC_LABEL, PSTR_FLOAT_SWITCH_NC_DESC, readFloatSwitchNC, initFloatSwitch, \
             MEASURE_DIGITAL, CAL_NONE, nullptr, SENSOR_READ_INTERVAL_MS, 0.0, 1.0, 0x711C, PIN_DIGITAL, REF_NONE)

#endif // SENSOR_LIBRARY_SENSORS_DIGITAL_H
