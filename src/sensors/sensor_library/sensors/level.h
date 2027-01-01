/*
 * level.h - Level / Position Sensors (0-100% normalized analog inputs)
 *
 * Table-based resistive fuel level senders (VDO, Stewart-Warner, Jeep)
 * and generic linear position sensors (e.g. throttle position).
 * Outputs percentage: 0% = Empty/closed, 100% = Full/open.
 */

#ifndef SENSOR_LIBRARY_SENSORS_LEVEL_H
#define SENSOR_LIBRARY_SENSORS_LEVEL_H

#include <Arduino.h>

// ===== PROGMEM STRINGS =====
// Position sensors (linear analog)
static const char PSTR_GENERIC_TPS[] PROGMEM = "GENERIC_TPS";
static const char PSTR_GENERIC_TPS_LABEL[] PROGMEM = "0.5-4.5V linear (throttle)";
static const char PSTR_GENERIC_TPS_DESC[] PROGMEM = "Throttle position, 0 to 100%";

// Fuel level senders (resistive, table-based)
static const char PSTR_VDO_FUEL_LEVEL_180[] PROGMEM = "VDO_FUEL_LEVEL_180";
static const char PSTR_VDO_FUEL_LEVEL_180_LABEL[] PROGMEM = "VDO Fuel Level 3-180\xCE\xA9";
static const char PSTR_VDO_FUEL_LEVEL_180_DESC[] PROGMEM = "European. Resistance rises as the tank fills";
static const char PSTR_VDO_FUEL_LEVEL_240[] PROGMEM = "VDO_FUEL_LEVEL_240";
static const char PSTR_VDO_FUEL_LEVEL_240_LABEL[] PROGMEM = "VDO Fuel Level 240-34\xCE\xA9";
static const char PSTR_VDO_FUEL_LEVEL_240_DESC[] PROGMEM = "European. Resistance falls as the tank fills";
static const char PSTR_VDO_FUEL_LEVEL_75[] PROGMEM = "VDO_FUEL_LEVEL_75";
static const char PSTR_VDO_FUEL_LEVEL_75_LABEL[] PROGMEM = "VDO Fuel Level 75-3\xCE\xA9";
static const char PSTR_VDO_FUEL_LEVEL_75_DESC[] PROGMEM = "Tubular sender. Resistance falls as the tank fills";
static const char PSTR_VDO_FUEL_LEVEL_90[] PROGMEM = "VDO_FUEL_LEVEL_90";
static const char PSTR_VDO_FUEL_LEVEL_90_LABEL[] PROGMEM = "VDO Fuel Level 0-90\xCE\xA9";
static const char PSTR_VDO_FUEL_LEVEL_90_DESC[] PROGMEM = "US standard. Resistance rises as the tank fills";

// Stewart-Warner
static const char PSTR_SW_FUEL_LEVEL_240[] PROGMEM = "SW_FUEL_LEVEL_240";
static const char PSTR_SW_FUEL_LEVEL_240_LABEL[] PROGMEM = "Stewart-Warner Fuel Level 240-33\xCE\xA9";
static const char PSTR_SW_FUEL_LEVEL_240_DESC[] PROGMEM = "US. Resistance falls as the tank fills. Approximate";
static const char PSTR_SW_FORD_FUEL_LEVEL[] PROGMEM = "SW_FORD_FUEL_LEVEL";
static const char PSTR_SW_FORD_FUEL_LEVEL_LABEL[] PROGMEM = "Ford/Chrysler Fuel Level 73-10\xCE\xA9";
static const char PSTR_SW_FORD_FUEL_LEVEL_DESC[] PROGMEM = "US, 1960s-1980s. Resistance falls as the tank fills. Approximate";

// Jeep/AMC
static const char PSTR_JEEP_CJ_FUEL_LEVEL[] PROGMEM = "JEEP_CJ_FUEL_LEVEL";
static const char PSTR_JEEP_CJ_FUEL_LEVEL_LABEL[] PROGMEM = "Jeep CJ Fuel Level 73-10\xCE\xA9";
static const char PSTR_JEEP_CJ_FUEL_LEVEL_DESC[] PROGMEM = "1972-1986. Resistance falls as the tank fills";

// ===== SENSOR ENTRIES (X-MACRO) =====
// X_SENSOR(name, label, description, readFunc, initFunc, measType, calType, defaultCal, minInterval, minVal, maxVal, hash, pinType, ref)
#define LEVEL_SENSORS \
    /* Position sensors (linear analog) */ \
    X_SENSOR(PSTR_GENERIC_TPS, PSTR_GENERIC_TPS_LABEL, PSTR_GENERIC_TPS_DESC, readLinearSensor, nullptr, \
             MEASURE_PERCENT, CAL_LINEAR, &generic_tps_linear_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0xF738, PIN_ANALOG, REF_NONE) \
    /* Fuel level senders (resistive, table-based) */ \
    X_SENSOR(PSTR_VDO_FUEL_LEVEL_180, PSTR_VDO_FUEL_LEVEL_180_LABEL, PSTR_VDO_FUEL_LEVEL_180_DESC, readLevelTable, nullptr, \
             MEASURE_PERCENT, CAL_LEVEL_TABLE, &vdo_fuel180_table_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0x7D88, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_FUEL_LEVEL_240, PSTR_VDO_FUEL_LEVEL_240_LABEL, PSTR_VDO_FUEL_LEVEL_240_DESC, readLevelTable, nullptr, \
             MEASURE_PERCENT, CAL_LEVEL_TABLE, &vdo_fuel240_table_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0x8145, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_FUEL_LEVEL_75, PSTR_VDO_FUEL_LEVEL_75_LABEL, PSTR_VDO_FUEL_LEVEL_75_DESC, readLevelTable, nullptr, \
             MEASURE_PERCENT, CAL_LEVEL_TABLE, &vdo_fuel75_table_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0x331B, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_FUEL_LEVEL_90, PSTR_VDO_FUEL_LEVEL_90_LABEL, PSTR_VDO_FUEL_LEVEL_90_DESC, readLevelTable, nullptr, \
             MEASURE_PERCENT, CAL_LEVEL_TABLE, &vdo_fuel90_table_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0x3358, PIN_ANALOG, REF_NONE) \
    /* Stewart-Warner */ \
    X_SENSOR(PSTR_SW_FUEL_LEVEL_240, PSTR_SW_FUEL_LEVEL_240_LABEL, PSTR_SW_FUEL_LEVEL_240_DESC, readLevelTable, nullptr, \
             MEASURE_PERCENT, CAL_LEVEL_TABLE, &sw_fuel_level_240_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0x82A6, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_SW_FORD_FUEL_LEVEL, PSTR_SW_FORD_FUEL_LEVEL_LABEL, PSTR_SW_FORD_FUEL_LEVEL_DESC, readLevelTable, nullptr, \
             MEASURE_PERCENT, CAL_LEVEL_TABLE, &sw_ford_fuel_level_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0x6EFB, PIN_ANALOG, REF_NONE) \
    /* Jeep/AMC */ \
    X_SENSOR(PSTR_JEEP_CJ_FUEL_LEVEL, PSTR_JEEP_CJ_FUEL_LEVEL_LABEL, PSTR_JEEP_CJ_FUEL_LEVEL_DESC, readLevelTable, nullptr, \
             MEASURE_PERCENT, CAL_LEVEL_TABLE, &jeep_cj_fuel_level_cal, SENSOR_READ_INTERVAL_MS, 0.0, 100.0, 0x0437, PIN_ANALOG, REF_NONE)

#endif // SENSOR_LIBRARY_SENSORS_LEVEL_H
