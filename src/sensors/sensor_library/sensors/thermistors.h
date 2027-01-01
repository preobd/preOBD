/*
 * thermistors.h - NTC Thermistor Sensors
 *
 * Named senders (one entry per resistance curve) and a generic NTC for your own
 * Beta or Steinhart-Hart values.
 */

#ifndef SENSOR_LIBRARY_SENSORS_THERMISTORS_H
#define SENSOR_LIBRARY_SENSORS_THERMISTORS_H

#include <Arduino.h>

// ===== PROGMEM STRINGS =====
// VDO
static const char PSTR_VDO_200C[] PROGMEM = "VDO_200C";
static const char PSTR_VDO_200C_LABEL[] PROGMEM = "VDO 200C";
static const char PSTR_VDO_200C_DESC[] PROGMEM = "Cylinder temperature sender. 10 to 250\xC2\xB0""C";

// Other VDO senders, by the curve number in VDO's catalogue
static const char PSTR_VDO_TEMP_CURVE_6[] PROGMEM = "VDO_TEMP_CURVE_6";
static const char PSTR_VDO_TEMP_CURVE_6_LABEL[] PROGMEM = "VDO 120C, curve 6";
static const char PSTR_VDO_TEMP_CURVE_6_DESC[] PROGMEM = "Temperature sender. 0 to 150\xC2\xB0""C";
static const char PSTR_VDO_TEMP_CURVE_11[] PROGMEM = "VDO_TEMP_CURVE_11";
static const char PSTR_VDO_TEMP_CURVE_11_LABEL[] PROGMEM = "VDO 130C, curve 11";
static const char PSTR_VDO_TEMP_CURVE_11_DESC[] PROGMEM = "Temperature sender. 5 to 130\xC2\xB0""C. Needs 2.49k\xCE\xA9 resistor";
static const char PSTR_VDO_TEMP_CURVE_15[] PROGMEM = "VDO_TEMP_CURVE_15";
static const char PSTR_VDO_TEMP_CURVE_15_LABEL[] PROGMEM = "VDO 140C, curve 15";
static const char PSTR_VDO_TEMP_CURVE_15_DESC[] PROGMEM = "Temperature sender. 0 to 140\xC2\xB0""C";
static const char PSTR_VDO_TEMP_CURVE_18[] PROGMEM = "VDO_TEMP_CURVE_18";
static const char PSTR_VDO_TEMP_CURVE_18_LABEL[] PROGMEM = "VDO 130C, curve 18";
static const char PSTR_VDO_TEMP_CURVE_18_DESC[] PROGMEM = "Temperature sender. 0 to 150\xC2\xB0""C. Needs 2.49k\xCE\xA9 resistor";
static const char PSTR_VDO_120C_DUAL[] PROGMEM = "VDO_120C_DUAL";
static const char PSTR_VDO_120C_DUAL_LABEL[] PROGMEM = "VDO 120C, dual-station";
static const char PSTR_VDO_120C_DUAL_DESC[] PROGMEM = "Temperature sender made for two gauges. 0 to 150\xC2\xB0""C";

static const char PSTR_VDO_120C[] PROGMEM = "VDO_120C";
static const char PSTR_VDO_120C_LABEL[] PROGMEM = "VDO 120C";
static const char PSTR_VDO_120C_DESC[] PROGMEM = "Temperature sender, usually coolant. 0 to 150\xC2\xB0""C";
static const char PSTR_VDO_150C[] PROGMEM = "VDO_150C";
static const char PSTR_VDO_150C_LABEL[] PROGMEM = "VDO 150C";
static const char PSTR_VDO_150C_DESC[] PROGMEM = "Temperature sender, usually oil. 0 to 180\xC2\xB0""C";

// Generic NTC
static const char PSTR_GENERIC_NTC[] PROGMEM = "GENERIC_NTC";
static const char PSTR_GENERIC_NTC_LABEL[] PROGMEM = "Generic NTC";
static const char PSTR_GENERIC_NTC_DESC[] PROGMEM = "Enter your own Beta or Steinhart-Hart values";

// Smiths (British classics)
static const char PSTR_SMITHS_TT6811_TEMP[] PROGMEM = "SMITHS_TT6811_TEMP";
static const char PSTR_SMITHS_TT6811_TEMP_LABEL[] PROGMEM = "Smiths TT6811 Coolant Temp";
static const char PSTR_SMITHS_TT6811_TEMP_DESC[] PROGMEM = "Mini, MG, Triumph, Austin-Healey. 2.5 to 120\xC2\xB0""C";
static const char PSTR_SMITHS_TT4201_TEMP[] PROGMEM = "SMITHS_TT4201_TEMP";
static const char PSTR_SMITHS_TT4201_TEMP_LABEL[] PROGMEM = "Smiths TT4201 Coolant Temp";
static const char PSTR_SMITHS_TT4201_TEMP_DESC[] PROGMEM = "Jaguar E-Type. 30 to 110\xC2\xB0""C";
static const char PSTR_SMITHS_GTR104_TEMP[] PROGMEM = "SMITHS_GTR104_TEMP";
static const char PSTR_SMITHS_GTR104_TEMP_LABEL[] PROGMEM = "Smiths GTR104 Coolant Temp";
static const char PSTR_SMITHS_GTR104_TEMP_DESC[] PROGMEM = "Generic British gauge sender. 20 to 100\xC2\xB0""C, approximate";

// AC Delco / GM OEM
static const char PSTR_ACDELCO_TEMP_PRE79[] PROGMEM = "ACDELCO_TEMP_PRE79";
static const char PSTR_ACDELCO_TEMP_PRE79_LABEL[] PROGMEM = "AC Delco GM Coolant Temp Sender, pre-1979";
static const char PSTR_ACDELCO_TEMP_PRE79_DESC[] PROGMEM = "1967-1978 trucks. 40 to 120\xC2\xB0""C, approximate";
static const char PSTR_ACDELCO_TEMP_POST79[] PROGMEM = "ACDELCO_TEMP_POST79";
static const char PSTR_ACDELCO_TEMP_POST79_LABEL[] PROGMEM = "AC Delco GM Coolant Temp Sender, 1979+";
static const char PSTR_ACDELCO_TEMP_POST79_DESC[] PROGMEM = "1979-1990 trucks. 20 to 120\xC2\xB0""C, approximate. Needs 2.49k\xCE\xA9 resistor";

// Bosch NTC, 2500 ohm at 20C
static const char PSTR_BOSCH_NTC_2K5[] PROGMEM = "BOSCH_NTC_2K5";
static const char PSTR_BOSCH_NTC_2K5_LABEL[] PROGMEM = "Bosch NTC 2.5k\xCE\xA9 Temp Sensor";
static const char PSTR_BOSCH_NTC_2K5_DESC[] PROGMEM = "Coolant or intake air. Volvo, VW, Audi, BMW. -40 to 130\xC2\xB0""C. Needs 2.49k\xCE\xA9 resistor";

// Jeep/AMC
static const char PSTR_JEEP_4_0_TEMP_GAUGE[] PROGMEM = "JEEP_4_0_TEMP_GAUGE";
static const char PSTR_JEEP_4_0_TEMP_GAUGE_LABEL[] PROGMEM = "Jeep 4.0L Coolant Temp Sender (Gauge)";
static const char PSTR_JEEP_4_0_TEMP_GAUGE_DESC[] PROGMEM = "Cherokee XJ, 1984-1996. 0 to 130\xC2\xB0""C. Needs 2.49k\xCE\xA9 resistor";
static const char PSTR_JEEP_RENIX_CTS[] PROGMEM = "JEEP_RENIX_CTS";
static const char PSTR_JEEP_RENIX_CTS_LABEL[] PROGMEM = "Jeep Renix ECU Coolant Temp Sensor";
static const char PSTR_JEEP_RENIX_CTS_DESC[] PROGMEM = "Cherokee XJ 4.0L, 1987-1990. -40 to 130\xC2\xB0""C. Needs 2.49k\xCE\xA9 resistor";
static const char PSTR_JEEP_CJ_TEMP_GAUGE[] PROGMEM = "JEEP_CJ_TEMP_GAUGE";
static const char PSTR_JEEP_CJ_TEMP_GAUGE_LABEL[] PROGMEM = "Jeep CJ Coolant Temp Sender";
static const char PSTR_JEEP_CJ_TEMP_GAUGE_DESC[] PROGMEM = "For the dash gauge. 1972-1986. 49 to 127\xC2\xB0""C, approximate";

// Linear temperature
static const char PSTR_GENERIC_TEMP_LINEAR[] PROGMEM = "GENERIC_TEMP_LINEAR";
static const char PSTR_GENERIC_TEMP_LINEAR_LABEL[] PROGMEM = "0.5-4.5V linear (-40 to 150\xC2\xB0""C)";
static const char PSTR_GENERIC_TEMP_LINEAR_DESC[] PROGMEM = "Temperature sensor with a standard voltage output";

// ===== SENSOR ENTRIES (X-MACRO) =====
// X_SENSOR(name, label, description, readFunc, initFunc, measType, calType, defaultCal, minInterval, minVal, maxVal, hash, pinType, ref)
#define THERMISTOR_SENSORS \
    /* VDO */ \
    X_SENSOR(PSTR_VDO_200C, PSTR_VDO_200C_LABEL, PSTR_VDO_200C_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &vdo200_lookup_cal, SENSOR_READ_INTERVAL_MS, 10.0, 250.0, 0xD002, PIN_ANALOG, REF_NONE) \
    /* Other VDO senders */ \
    X_SENSOR(PSTR_VDO_TEMP_CURVE_6, PSTR_VDO_TEMP_CURVE_6_LABEL, PSTR_VDO_TEMP_CURVE_6_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &vdo_curve6_cal, SENSOR_READ_INTERVAL_MS, 0.0, 150.0, 0xBC5C, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_TEMP_CURVE_11, PSTR_VDO_TEMP_CURVE_11_LABEL, PSTR_VDO_TEMP_CURVE_11_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &vdo_curve11_cal, SENSOR_READ_INTERVAL_MS, 5.0, 130.0, 0x4768, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_TEMP_CURVE_15, PSTR_VDO_TEMP_CURVE_15_LABEL, PSTR_VDO_TEMP_CURVE_15_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &vdo_curve15_cal, SENSOR_READ_INTERVAL_MS, 0.0, 140.0, 0x476C, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_TEMP_CURVE_18, PSTR_VDO_TEMP_CURVE_18_LABEL, PSTR_VDO_TEMP_CURVE_18_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &vdo_curve18_cal, SENSOR_READ_INTERVAL_MS, 0.0, 150.0, 0x476F, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_120C_DUAL, PSTR_VDO_120C_DUAL_LABEL, PSTR_VDO_120C_DUAL_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &vdo_curve19_cal, SENSOR_READ_INTERVAL_MS, 0.0, 150.0, 0x2DE8, PIN_ANALOG, REF_NONE) \
    /* VDO formulas (Steinhart-Hart), so SET <pin> CAL can edit them */ \
    X_SENSOR(PSTR_VDO_120C, PSTR_VDO_120C_LABEL, PSTR_VDO_120C_DESC, readThermistorSteinhart, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_STEINHART, &vdo120_steinhart_cal, SENSOR_READ_INTERVAL_MS, -40.0, 150.0, 0x4C23, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_VDO_150C, PSTR_VDO_150C_LABEL, PSTR_VDO_150C_DESC, readThermistorSteinhart, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_STEINHART, &vdo150_steinhart_cal, SENSOR_READ_INTERVAL_MS, -40.0, 180.0, 0x58E6, PIN_ANALOG, REF_NONE) \
    /* Generic NTC: takes SET <pin> CAL BETA or STEINHART, the one sensor with a \
       choice (#824; see inputAcceptsCalibration()). With neither set it reads \
       as a typical 10 kΩ NTC (#464). */                                       \
    X_SENSOR(PSTR_GENERIC_NTC, PSTR_GENERIC_NTC_LABEL, PSTR_GENERIC_NTC_DESC, readThermistorNtc, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_BETA, nullptr, SENSOR_READ_INTERVAL_MS, -40.0, 150.0, 0xDE26, PIN_ANALOG, REF_NONE) \
    /* Smiths (British classics) */ \
    X_SENSOR(PSTR_SMITHS_TT6811_TEMP, PSTR_SMITHS_TT6811_TEMP_LABEL, PSTR_SMITHS_TT6811_TEMP_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &smiths_tt6811_temp_cal, SENSOR_READ_INTERVAL_MS, 2.5, 120.0, 0x5FA9, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_SMITHS_TT4201_TEMP, PSTR_SMITHS_TT4201_TEMP_LABEL, PSTR_SMITHS_TT4201_TEMP_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &smiths_tt4201_temp_cal, SENSOR_READ_INTERVAL_MS, 30.0, 110.0, 0x43A0, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_SMITHS_GTR104_TEMP, PSTR_SMITHS_GTR104_TEMP_LABEL, PSTR_SMITHS_GTR104_TEMP_DESC, readThermistorSteinhart, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_STEINHART, &smiths_gtr104_temp_cal, SENSOR_READ_INTERVAL_MS, 20.0, 100.0, 0xF273, PIN_ANALOG, REF_NONE) \
    /* AC Delco / GM OEM */ \
    X_SENSOR(PSTR_ACDELCO_TEMP_PRE79, PSTR_ACDELCO_TEMP_PRE79_LABEL, PSTR_ACDELCO_TEMP_PRE79_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &acdelco_pre79_temp_cal, SENSOR_READ_INTERVAL_MS, 40.0, 120.0, 0x6E5B, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_ACDELCO_TEMP_POST79, PSTR_ACDELCO_TEMP_POST79_LABEL, PSTR_ACDELCO_TEMP_POST79_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &acdelco_post79_temp_cal, SENSOR_READ_INTERVAL_MS, 20.0, 120.0, 0x18DA, PIN_ANALOG, REF_NONE) \
    /* Bosch */ \
    X_SENSOR(PSTR_BOSCH_NTC_2K5, PSTR_BOSCH_NTC_2K5_LABEL, PSTR_BOSCH_NTC_2K5_DESC, readThermistorSteinhart, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_STEINHART, &bosch_ntc_m12_cal, SENSOR_READ_INTERVAL_MS, -40.0, 130.0, 0x58C9, PIN_ANALOG, REF_NONE) \
    /* Jeep/AMC */ \
    X_SENSOR(PSTR_JEEP_4_0_TEMP_GAUGE, PSTR_JEEP_4_0_TEMP_GAUGE_LABEL, PSTR_JEEP_4_0_TEMP_GAUGE_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &jeep40_temp_gauge_cal, SENSOR_READ_INTERVAL_MS, 0.0, 130.0, 0x29E8, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_JEEP_RENIX_CTS, PSTR_JEEP_RENIX_CTS_LABEL, PSTR_JEEP_RENIX_CTS_DESC, readThermistorSteinhart, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_STEINHART, &renix_cts_cal, SENSOR_READ_INTERVAL_MS, -40.0, 130.0, 0x34F7, PIN_ANALOG, REF_NONE) \
    X_SENSOR(PSTR_JEEP_CJ_TEMP_GAUGE, PSTR_JEEP_CJ_TEMP_GAUGE_LABEL, PSTR_JEEP_CJ_TEMP_GAUGE_DESC, readThermistorLookup, nullptr, \
             MEASURE_TEMPERATURE, CAL_THERMISTOR_TABLE, &jeep_cj_temp_gauge_cal, SENSOR_READ_INTERVAL_MS, 49.0, 127.0, 0xCDF2, PIN_ANALOG, REF_NONE) \
    /* Linear temperature */ \
    X_SENSOR(PSTR_GENERIC_TEMP_LINEAR, PSTR_GENERIC_TEMP_LINEAR_LABEL, PSTR_GENERIC_TEMP_LINEAR_DESC, readLinearSensor, nullptr, \
             MEASURE_TEMPERATURE, CAL_LINEAR, &generic_temp_linear_cal, SENSOR_READ_INTERVAL_MS, -40.0, 150.0, 0xDF11, PIN_ANALOG, REF_NONE)

#endif // SENSOR_LIBRARY_SENSORS_THERMISTORS_H
