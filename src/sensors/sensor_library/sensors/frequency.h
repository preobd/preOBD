/*
 * frequency.h - Frequency/Pulse-Counting Sensors
 *
 * RPM sensors (W-phase alternator, ignition pulses) and speed sensors (Hall effect).
 * These sensors measure frequency/pulse rate and convert to RPM or speed.
 */

#ifndef SENSOR_LIBRARY_SENSORS_FREQUENCY_H
#define SENSOR_LIBRARY_SENSORS_FREQUENCY_H

#include <Arduino.h>

// ===== PROGMEM STRINGS =====
// RPM sensors
static const char PSTR_W_PHASE_RPM[] PROGMEM = "W_PHASE_RPM";
static const char PSTR_W_PHASE_RPM_LABEL[] PROGMEM = "W-phase alternator RPM";
static const char PSTR_W_PHASE_RPM_DESC[] PROGMEM = "From the alternator's W terminal";
static const char PSTR_COIL_RPM[] PROGMEM = "COIL_RPM";
static const char PSTR_COIL_RPM_LABEL[] PROGMEM = "Tach output / ignition coil RPM";
static const char PSTR_COIL_RPM_DESC[] PROGMEM = "From ignition pulses";

// Speed sensors
static const char PSTR_HALL_SPEED[] PROGMEM = "HALL_SPEED";
static const char PSTR_HALL_SPEED_LABEL[] PROGMEM = "Hall Effect Speed Sensor";
static const char PSTR_HALL_SPEED_DESC[] PROGMEM = "3-wire vehicle speed sensor";

// ===== SENSOR ENTRIES (X-MACRO) =====
// X_SENSOR(name, label, description, readFunc, initFunc, measType, calType, defaultCal, minInterval, minVal, maxVal, hash, pinType, ref)
#define FREQUENCY_SENSORS \
    /* RPM sensors */ \
    X_SENSOR(PSTR_W_PHASE_RPM, PSTR_W_PHASE_RPM_LABEL, PSTR_W_PHASE_RPM_DESC, readWPhaseRPM, initWPhaseRPM, \
             MEASURE_RPM, CAL_RPM, &default_rpm_cal, SENSOR_READ_INTERVAL_MS, 0.0, 10000.0, 0x1F3A, PIN_DIGITAL, REF_NONE) \
    X_SENSOR(PSTR_COIL_RPM, PSTR_COIL_RPM_LABEL, PSTR_COIL_RPM_DESC, readCoilRPM, initWPhaseRPM, \
             MEASURE_RPM, CAL_COIL, &default_coil_cal, SENSOR_READ_INTERVAL_MS, 0.0, 10000.0, 0x1C1A, PIN_DIGITAL, REF_NONE) \
    /* Speed sensors */ \
    X_SENSOR(PSTR_HALL_SPEED, PSTR_HALL_SPEED_LABEL, PSTR_HALL_SPEED_DESC, readHallSpeed, initHallSpeed, \
             MEASURE_SPEED, CAL_SPEED, &hall_speed_sensor_cal, SENSOR_READ_INTERVAL_MS, 0.0, 300.0, 0xB076, PIN_DIGITAL, REF_NONE)

#endif // SENSOR_LIBRARY_SENSORS_FREQUENCY_H
