/*
 * jeep_calibrations.h - Jeep/AMC Sensor Calibration Data
 *
 * Calibration data for Jeep CJ/SJ (1970s-1980s) and XJ Cherokee 4.0L (1984-1996)
 * sensors. Covers both gauge-cluster senders and Renix EFI ECU sensors.
 *
 * Data source: Jeep service manuals where noted; the CJ temperature curve is
 * community-derived. Each table names its own source.
 */

#ifndef JEEP_CALIBRATIONS_H
#define JEEP_CALIBRATIONS_H

#include <Arduino.h>
#include "../../calibration_types.h"
#include "../../sensor_calibration_data.h"

// Jeep sensors use SENSOR_BIAS_LOW_Z (100Ω) or SENSOR_BIAS_HIGH_Z (2.49kΩ) depending on the
// sender family. Both are defined in sensor_calibration_data.h and map to fixed hardware
// positions on the preOBD PCB.

// ===== JEEP 4.0L COOLANT TEMP GAUGE SENDER =====
// Drives the dash gauge, not the ECU. Single-wire NTC, body-grounded.
// Source: 1993 Cherokee service manual, instrument panel, temperature gauge
//   resistance table: 1365 ohms at 100F, 93.5 at 220F, 55.1 at 260F.
// The manual gives only those three points. Between them the table follows the
// usual NTC law (constant beta); below 38C and above 127C it is extrapolated,
// with beta 3900 on the cold side. A Steinhart-Hart fit of the three points is
// no use: it never reads below about 23C.
// Bias: 2.49k position on the preOBD PCB.
static const float jeep40_temp_resistance[] PROGMEM = {
    7743.0, 5990.0, 4677.0, 3682.0, 2923.0, 2339.0, 1885.0, 1530.0, 1365.0, 1227.0,
     968.0,  769.0,  615.0,  496.0,  402.0,  328.0,  269.0,  222.0,  184.2,  153.6,
     128.7,  108.4,   93.5,   81.4,   72.2,   64.2,   57.2,   55.1,   51.2
};
static const float jeep40_temp_temperature[] PROGMEM = {
       0.0,    5.0,   10.0,   15.0,   20.0,   25.0,   30.0,   35.0,   37.8,   40.0,
      45.0,   50.0,   55.0,   60.0,   65.0,   70.0,   75.0,   80.0,   85.0,   90.0,
      95.0,  100.0,  104.4,  110.0,  115.0,  120.0,  125.0,  126.7,  130.0
};

static const PROGMEM ThermistorLookupCalibration jeep40_temp_gauge_cal = {
    .bias_resistor = SENSOR_BIAS_HIGH_Z,
    .resistance_table = jeep40_temp_resistance,
    .temperature_table = jeep40_temp_temperature,
    .table_size = 29
};

// ===== JEEP RENIX ECU COOLANT TEMP SENSOR =====
// Renix EFI ECU sensor, 1987-1990 Cherokee 4.0L (not the gauge sender).
// 2-wire NTC.
// Source: Renix service manual, coolant temperature sensor table: 100700 ohms at
//   -40F, 25000 at 0F, 13500 at 20F, 7500 at 40F, 3400 at 70F, 1600 at 100F,
//   450 at 160F, 185 at 212F. The fit is within 0.8C of all eight.
// Bias: 2.49k position on the preOBD PCB.
static const PROGMEM ThermistorSteinhartCalibration renix_cts_cal = {
    .bias_resistor = SENSOR_BIAS_HIGH_Z,
    .steinhart_a = 1.438703e-03f,
    .steinhart_b = 2.359986e-04f,
    .steinhart_c = 8.381295e-08f
};

// ===== JEEP 4.0L OIL PRESSURE GAUGE SENDER =====
// Resistance rises with pressure.
// Source: 1993 Cherokee service manual, instrument panel, oil pressure gauge
//   resistance table: 1 ohm at 0 PSI, 46 at 40, 87 at 80.
// 1984-1991 vehicles use a different sender (53005218), whose resistance we
// have found no published figures for.
// Bias: 100 ohm position on the preOBD PCB.
static const float jeep40_oil_resistance[] PROGMEM = {
     1.0, 46.0, 87.0
};
static const float jeep40_oil_pressure[] PROGMEM = {
    PSI_TO_BAR(0), PSI_TO_BAR(40), PSI_TO_BAR(80)
};

static const PROGMEM PressureTableCalibration jeep40_oil_gauge_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = jeep40_oil_resistance,
    .pressure_table = jeep40_oil_pressure,
    .table_size = 3
};

// ===== JEEP CJ COOLANT TEMP GAUGE SENDER (1972-1986) =====
// AMC-era single-wire NTC, body-grounded gauge sender
// OE part: Crown J3177594 and equivalents
// Electrical: 9-73Ω low-resistance NTC, drives analog gauge via pulsed voltage regulator
// Source: AMC FSM resistance specs + community temperature correlation
// WARNING: Temperature mapping is approximate — FSM only documents gauge positions,
// not precise R-vs-T data. Accuracy estimated ±5°C.
// Bias: 100Ω position on preOBD custom PCB (low-impedance sender, 9–73Ω)
static const float jeep_cj_temp_resistance[] PROGMEM = {
    73.0, 36.0, 20.0, 13.0, 9.0
};
static const float jeep_cj_temp_temperature[] PROGMEM = {
    49.0, 82.0, 99.0, 116.0, 127.0
};

static const PROGMEM ThermistorLookupCalibration jeep_cj_temp_gauge_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = jeep_cj_temp_resistance,
    .temperature_table = jeep_cj_temp_temperature,
    .table_size = 5
};

// ===== JEEP CJ OIL PRESSURE SENDER — 1" THIN GAUGE (~1982-1986) =====
// Crown #3212004 and equivalents
// Electrical: 9-70Ω, resistance decreases with pressure
// Source: Bench-tested Crown #3212004 (JeepForum), confirmed against FSM spec ranges
// Resistance stored ASCENDING (9→70Ω) with pressure DESCENDING (80→0 psi)
// to satisfy readPressureTable()'s interpolateAscending() requirement.
// Bias: 100Ω position on preOBD custom PCB (low-impedance sender, 9–70Ω)
static const float jeep_cj_oil_thin_resistance[] PROGMEM = {
     9.0, 14.0, 23.0, 33.0, 70.0
};
static const float jeep_cj_oil_thin_pressure[] PROGMEM = {
    PSI_TO_BAR(80), PSI_TO_BAR(60), PSI_TO_BAR(40), PSI_TO_BAR(20),
    PSI_TO_BAR(0)
};

static const PROGMEM PressureTableCalibration jeep_cj_oil_thin_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = jeep_cj_oil_thin_resistance,
    .pressure_table = jeep_cj_oil_thin_pressure,
    .table_size = 5
};

// ===== JEEP CJ OIL PRESSURE SENDER — 2" DEEP GAUGE (1976-~1982) =====
// OE sender for 2" deep oil pressure gauge
// Electrical: 33-240Ω, resistance decreases with pressure
// Source: 1979 Jeep CJ Factory Service Manual (FSM spec midpoints)
// Resistance stored ASCENDING (33.5→240Ω) with pressure DESCENDING (80→0 psi)
// to satisfy readPressureTable()'s interpolateAscending() requirement.
// Bias: 100Ω position on preOBD custom PCB (sender max 240Ω; at 0 psi:
//   V = 5 × 100/340 = 1.47V → 1202 counts on 10-bit ADC, adequate resolution)
static const float jeep_cj_oil_deep_resistance[] PROGMEM = {
     33.5,  67.0, 103.0, 153.0, 240.0
};
static const float jeep_cj_oil_deep_pressure[] PROGMEM = {
    PSI_TO_BAR(80), PSI_TO_BAR(60), PSI_TO_BAR(40), PSI_TO_BAR(20),
    PSI_TO_BAR(0)
};

static const PROGMEM PressureTableCalibration jeep_cj_oil_deep_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = jeep_cj_oil_deep_resistance,
    .pressure_table = jeep_cj_oil_deep_pressure,
    .table_size = 5
};

// ===== JEEP CJ FUEL LEVEL SENDER (1972-1986) =====
// AMC-era fuel tank float sender (potentiometer-type)
// Electrical: 10-73Ω, resistance decreases as fuel level rises (Full = low R)
// Source: AMC Factory Service Manual (3 confirmed points: Empty/Half/Full)
// Quarter-tank points (25%, 75%) are linearly interpolated — float sender
// resistance is approximately linear with float arm position.
// Bias: 100Ω position on preOBD custom PCB (low-impedance sender, 10–73Ω)
// Stored DESCENDING (73→10Ω) with level ASCENDING (0→100%) per LevelTableCalibration
// convention for descending senders (ascending = false).
static const float jeep_cj_fuel_resistance[] PROGMEM = {
    73.0, 48.0, 23.0, 16.5, 10.0
};
static const float jeep_cj_fuel_level[] PROGMEM = {
     0.0, 25.0, 50.0, 75.0, 100.0
};

static const PROGMEM LevelTableCalibration jeep_cj_fuel_level_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = jeep_cj_fuel_resistance,
    .level_table = jeep_cj_fuel_level,
    .table_size = 5,
    .ascending = false
};

#endif // JEEP_CALIBRATIONS_H
