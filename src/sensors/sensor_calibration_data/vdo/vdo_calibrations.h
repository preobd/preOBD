/*
 * vdo_calibrations.h - VDO Sensor Calibration Data
 *
 * Contains all VDO sensor calibrations stored in PROGMEM (flash memory).
 * Includes thermistor lookup tables, Steinhart-Hart coefficients, and
 * pressure sensor polynomial calibrations.
 *
 * "SingleViu manual" below is the Continental/VDO SingleViu operating manual,
 * 28-0190-0113.1, rev 3.0, 14/06/2023, Appendix B (sensor curves).
 * "VDO temperature sender catalogue" is VDO TU00-0770-5104620 / -7104620, 10/2005:
 * every sender's curve number, and the curve tables.
 */

#ifndef VDO_CALIBRATIONS_H
#define VDO_CALIBRATIONS_H

#include <Arduino.h>
#include "../../calibration_types.h"
#include "../../sensor_calibration_data.h"

// ===== VDO 120°C (323 095) TABLE DATA =====
// Source: VDO temperature sender catalogue, curve table 1 (thermistor 92-027-004)
// SingleViu manual curve 5.3 is the same, rounded, 40-120°C.
// Valid range: 0°C to 150°C (extrapolated beyond 120°C)
// Resistance vs Temperature lookup table for VDO 120°C (323 095) sensors
static const float vdo120_resistance[] PROGMEM = {
    1743.15, 1364.07, 1075.63, 850.09, 676.95, 543.54, 439.29, 356.64, 291.46,
    239.56, 197.29, 161.46, 134.03, 113.96, 97.05, 82.36, 70.12, 59.73, 51.21,
    44.32, 38.47, 33.4, 29.12, 25.53, 22.44, 19.75, 17.44, 15.46, 13.75, 12.26, 10.96
};

static const float vdo120_temperature[] PROGMEM = {
    0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80, 85, 90, 95, 100,
    105, 110, 115, 120, 125, 130, 135, 140, 145, 150
};

// ===== VDO 150°C (323 057) TABLE DATA =====
// Source: VDO temperature sender catalogue, curve table 2 (thermistor 92-027-006)
// SingleViu manual curve 5.5 is the same, rounded, 50-150°C.
// Resistance vs Temperature lookup table for VDO 150°C (323 057) sensors
static const float vdo150_resistance[] PROGMEM = {
    3240.18, 2473.60, 1905.87, 1486.65, 1168.64, 926.71, 739.98, 594.90, 481.53,
    392.57, 322.17, 266.19, 221.17, 184.72, 155.29, 131.38, 112.08, 96.40, 82.96,
    71.44, 61.92, 54.01, 47.24, 41.42, 36.51, 32.38, 28.81, 25.70, 23.0, 20.66, 18.59,
    16.74, 15.11, 13.66, 12.38, 11.25, 10.24
};

static const float vdo150_temperature[] PROGMEM = {
    0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80, 85, 90, 95, 100, 105,
    110, 115, 120, 125, 130, 135, 140, 145, 150, 155, 160, 165, 170, 175, 180
};

// ===== THERMISTOR TABLE CALIBRATIONS =====

// VDO 120°C (323 095) using lookup table
static const PROGMEM ThermistorLookupCalibration vdo120_lookup_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo120_resistance,
    .temperature_table = vdo120_temperature,
    .table_size = 31
};

// VDO 150°C (323 057) using lookup table
static const PROGMEM ThermistorLookupCalibration vdo150_lookup_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo150_resistance,
    .temperature_table = vdo150_temperature,
    .table_size = 37
};

// ===== THERMISTOR STEINHART-HART CALIBRATIONS =====

// VDO 120°C (323 095) using Steinhart-Hart (curve-fitted from lookup table)
// Steinhart-Hart coefficients curve-fitted from VDO resistance table
// Accuracy: ±1°C across 20-120°C range
// Bias: SENSOR_BIAS_LOW_Z (100Ω)
static const PROGMEM ThermistorSteinhartCalibration vdo120_steinhart_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .steinhart_a = 1.764445997570e-03,
    .steinhart_b = 2.499534389889e-04,
    .steinhart_c = 6.773335597401e-08
};

// VDO 150°C (323 057) using Steinhart-Hart (curve-fitted from lookup table)
// Steinhart-Hart coefficients curve-fitted from VDO resistance table
// Accuracy: ±1°C across 20-150°C range
// Bias: SENSOR_BIAS_LOW_Z (100Ω)
static const PROGMEM ThermistorSteinhartCalibration vdo150_steinhart_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .steinhart_a = 1.591623373219e-03,
    .steinhart_b = 2.659356969556e-04,
    .steinhart_c = -1.610552525653e-07
};

// ===== PRESSURE SENSOR CALIBRATIONS =====

// VDO 5-bar (360 003) pressure sensor polynomial calibration
// Source: VDO datasheet curve-fit; agrees with SingleViu manual curve 3.11
// Polynomial: R = -0.3682*P² + 36.465*P + 10.648
// Valid range: 0-5 bar
// Bias: SENSOR_BIAS_LOW_Z (100Ω)
static const PROGMEM PolynomialCalibration vdo5bar_polynomial_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .poly_a = -0.3682,
    .poly_b = 36.465,
    .poly_c = 10.648
};

// VDO 2-bar (360 043) pressure sensor polynomial calibration
// Source: VDO datasheet curve-fit; agrees with SingleViu manual curve 3.14
// Polynomial: R = -3.1515*P² + 93.686*P + 9.6307
// Valid range: 0-2 bar
// Bias: SENSOR_BIAS_LOW_Z (100Ω)
static const PROGMEM PolynomialCalibration vdo2bar_polynomial_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .poly_a = -3.1515,
    .poly_b = 93.686,
    .poly_c = 9.6307
};

// ===== PRESSURE SENSOR TABLE DATA =====

// VDO 2-bar (360 043) table - Resistance in ASCENDING order
// Source: VDO datasheet; agrees with SingleViu manual curve 3.14
static const float vdo2bar_resistance[] PROGMEM = {
    10.0, 55.0, 100.0, 144.0, 168.0, 184.0
};
static const float vdo2bar_pressure[] PROGMEM = {
    0.0, 0.5, 1.0, 1.5, 1.8, 2.0
};

// VDO 5-bar (360 003) table - Resistance in ASCENDING order
// Source: VDO datasheet; agrees with SingleViu manual curve 3.11
static const float vdo5bar_resistance[] PROGMEM = {
    10.0, 48.0, 82.0, 116.0, 184.0
};
static const float vdo5bar_pressure[] PROGMEM = {
    0.0, 1.0, 2.0, 3.0, 5.0
};

// ===== PRESSURE TABLE CALIBRATIONS =====

// VDO 2-bar (360 043) using lookup table
static const PROGMEM PressureTableCalibration vdo2bar_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo2bar_resistance,
    .pressure_table = vdo2bar_pressure,
    .table_size = 6
};

// VDO 5-bar (360 003) using lookup table
static const PROGMEM PressureTableCalibration vdo5bar_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo5bar_resistance,
    .pressure_table = vdo5bar_pressure,
    .table_size = 5
};

// ===== VDO 200°C (Cylinder Temperature) TABLE DATA =====
// Source: VDO temperature sender catalogue, curve table 12 (thermistor 92-027-005).
// SingleViu manual curve 5.1 has the same sender in 8 rounded points; read
// from those, it was up to 4.6°C low (at 65°C) and 2.5°C high (at 130°C).
// Valid range: 10 to 250°C. The sender is rated to 200°C. Below about 9.5°C it
// passes 5000Ω, which the 100Ω bias reads as an open circuit.
// Resistance in DESCENDING order (high resistance = low temperature)
static const float vdo200_resistance[] PROGMEM = {
    4906.17, 3846.86, 3039.65, 2414.2, 1931.11, 1555.23, 1260.48, 1026.45, 841.37,
    698, 580.98, 478.97, 397.5, 333.56, 281.83, 240.92, 205.99, 174.44,
    148.81, 128.32, 111.37, 97.57, 85.47, 74.31, 64.99, 57.38, 50.84,
    45.2, 40.29, 35.97, 32.19, 28.76, 25.76, 23.34, 21.2, 19.2,
    17.43, 15.78, 14.29, 13.11, 12.05, 11.04, 10.12, 9.3, 8.55,
    7.88, 7.27, 6.72, 6.21
};
static const float vdo200_temperature[] PROGMEM = {
    10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65,
    70, 75, 80, 85, 90, 95, 100, 105, 110, 115, 120, 125,
    130, 135, 140, 145, 150, 155, 160, 165, 170, 175, 180, 185,
    190, 195, 200, 205, 210, 215, 220, 225, 230, 235, 240, 245,
    250
};

static const PROGMEM ThermistorLookupCalibration vdo200_lookup_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo200_resistance,
    .temperature_table = vdo200_temperature,
    .table_size = 49
};

// ===== OTHER VDO TEMPERATURE SENDERS =====
// Source: VDO temperature sender catalogue, characteristic curve tables. VDO's
// curves 4 (within 1C of curve 2), 9 and 13 (within 2C of curve 1) have no
// entry of their own: those senders use VDO 150C and VDO 120C.
// Every 5 degrees; the tables below share one temperature column.
static const float vdo_0_150_temperature[] PROGMEM = {
    0, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55,
    60, 65, 70, 75, 80, 85, 90, 95, 100, 105, 110, 115,
    120, 125, 130, 135, 140, 145, 150
};

// Curve table 6 (thermistor 92-027-064, sender 323-804-015-005), 0 to 150C.
static const float vdo_curve6_resistance[] PROGMEM = {
    2356.24, 1877.62, 1506.02, 1215.79, 987.12, 806.99, 662.36, 545.98, 452.25,
    376.46, 314.24, 263.14, 222.01, 188.57, 160.68, 137.51, 118.19, 102.06,
    88.56, 77.2, 67.71, 59.63, 52.71, 46.77, 41.64, 37.2, 33.39,
    30.05, 27.08, 24.44, 22.14
};
static const PROGMEM ThermistorLookupCalibration vdo_curve6_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo_curve6_resistance,
    .temperature_table = vdo_0_150_temperature,
    .table_size = 31
};

// Curve table 11 (thermistor 92-027-122, sender 323-805-039-001), 5 to 130C.
// Below about 4C it passes 50 times the bias, which reads as an open circuit.
static const float vdo_curve11_resistance[] PROGMEM = {
    115392.59, 88744.99, 68922.74, 53933.66, 42643, 33955.49, 27115.1, 21792.92, 17657.32,
    14388.38, 11770.42, 9682.07, 8002.82, 6645.76, 5547.35, 4649.77, 3922.24, 3323.4,
    2823.34, 2407.19, 2062.38, 1773.65, 1529.06, 1322.37, 1147.54, 998.82
};
static const PROGMEM ThermistorLookupCalibration vdo_curve11_cal = {
    .bias_resistor = SENSOR_BIAS_HIGH_Z,
    .resistance_table = vdo_curve11_resistance,
    .temperature_table = vdo_0_150_temperature + 1,
    .table_size = 26
};

// Curve table 15 (thermistor 92-027-126, sender 323-805-042-001), 0 to 140C.
static const float vdo_curve15_resistance[] PROGMEM = {
    3815.65, 2886.81, 2202.95, 1696.02, 1317.86, 1036.32, 822.74, 659.37, 533.28,
    435.01, 357.67, 296.22, 246.93, 207.06, 174.57, 147.9, 125.88, 107.58,
    92.31, 79.52, 68.75, 59.64, 51.92, 45.35, 39.73, 34.92, 30.79,
    27.22, 24.14
};
static const PROGMEM ThermistorLookupCalibration vdo_curve15_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo_curve15_resistance,
    .temperature_table = vdo_0_150_temperature,
    .table_size = 29
};

// Curve table 18 (thermistor 92-027-121, sender 323-805-034-002), 0 to 150C.
static const float vdo_curve18_resistance[] PROGMEM = {
    2321.57, 2237.74, 2142.11, 2034.45, 1916.98, 1791.62, 1660.49, 1526.2, 1392.31,
    1260.61, 1134.37, 1014.7, 903.63, 801.29, 708.6, 625.05, 550.68, 484.48,
    426.21, 374.99, 330.17, 291.07, 256.99, 226.85, 200.63, 177.44, 157.24,
    139.62, 124.25, 110.8, 99.01
};
static const PROGMEM ThermistorLookupCalibration vdo_curve18_cal = {
    .bias_resistor = SENSOR_BIAS_HIGH_Z,
    .resistance_table = vdo_curve18_resistance,
    .temperature_table = vdo_0_150_temperature,
    .table_size = 31
};

// Curve table 19 (thermistor 92-027-010, senders 325-801-... and 325-805-... for two gauges), 0 to 150C.
static const float vdo_curve19_resistance[] PROGMEM = {
    1036.68, 790.38, 607.53, 470.63, 367.31, 289.19, 229.32, 183.2, 147.46,
    119.63, 97.83, 80.64, 67.01, 56.1, 47.32, 40.18, 34.42, 29.68,
    25.59, 22.13, 19.25, 16.83, 14.76, 12.99, 11.46, 10.15, 9.01,
    8.02, 7.15, 6.4, 5.73
};
static const PROGMEM ThermistorLookupCalibration vdo_curve19_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo_curve19_resistance,
    .temperature_table = vdo_0_150_temperature,
    .table_size = 31
};

// ===== VDO 10-BAR PRESSURE (360 series) TABLE DATA =====
// Source: VDO SingleViu manual curve 3.2
// Valid range: 0-10 bar, 10-184Ω
// Resistance in ASCENDING order
static const float vdo10bar_resistance[] PROGMEM = {
    10.0, 31.0, 52.0, 71.0, 90.0, 107.0, 124.0, 140.0, 156.0, 170.0, 184.0
};
static const float vdo10bar_pressure[] PROGMEM = {
    0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0
};

static const PROGMEM PressureTableCalibration vdo10bar_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo10bar_resistance,
    .pressure_table = vdo10bar_pressure,
    .table_size = 11
};

// VDO 10-bar polynomial calibration
// Source: least-squares fit of R = A*P² + B*P + C to SingleViu curve 3.2 data
// Polynomial: R = -0.412587*P² + 21.489510*P + 10.174825
// Accuracy: ±0.50Ω across 0-10 bar
static const PROGMEM PolynomialCalibration vdo10bar_polynomial_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .poly_a = -0.412587,
    .poly_b = 21.489510,
    .poly_c = 10.174825
};

// ===== VDO 25-BAR GEAR OIL PRESSURE TABLE DATA =====
// Source: VDO SingleViu manual curve 3.5; the 28 and 30 bar points are from the
// pressure sender data sheets, TU00-0774-7104620, 02/2012. VDO's 28 bar senders
// use this same curve.
// Valid range: 0-30 bar, 10-211Ω
// Resistance in ASCENDING order
static const float vdo25bar_resistance[] PROGMEM = {
    10.0, 32.0, 53.0, 73.0, 91.0, 109.0, 125.0, 141.0, 156.0, 170.0, 184.0, 201.0, 211.0
};
static const float vdo25bar_pressure[] PROGMEM = {
    0.0, 2.5, 5.0, 7.5, 10.0, 12.5, 15.0, 17.5, 20.0, 22.5, 25.0, 28.0, 30.0
};

static const PROGMEM PressureTableCalibration vdo25bar_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo25bar_resistance,
    .pressure_table = vdo25bar_pressure,
    .table_size = 13
};

// ===== OTHER VDO PRESSURE SENDERS =====
// Source: VDO pressure sender data sheets, TU00-0774-7104620, 02/2012

// 3 bar, senders 360-081-029-087 and 360-081-052-003
static const float vdo3bar_resistance[] PROGMEM = {
    10, 39, 69, 99, 129, 157, 184
};
static const float vdo3bar_pressure[] PROGMEM = {
    0, 0.5, 1, 1.5, 2, 2.5, 3
};
static const PROGMEM PressureTableCalibration vdo3bar_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo3bar_resistance,
    .pressure_table = vdo3bar_pressure,
    .table_size = 7
};

// 16 bar, senders 360-081-037-006, -007 and -019, and 360-081-038-014
static const float vdo16bar_resistance[] PROGMEM = {
    10, 24, 37, 49, 62, 74, 85, 97, 108, 119, 129,
    139, 148, 184
};
static const float vdo16bar_pressure[] PROGMEM = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
    11, 12, 16
};
static const PROGMEM PressureTableCalibration vdo16bar_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo16bar_resistance,
    .pressure_table = vdo16bar_pressure,
    .table_size = 14
};

// Dual-station senders (362-081-...) feed two gauges. VDO gives them half the
// resistance of the ordinary curve.
// 5 bar, dual-station
static const float vdo5bar_dual_resistance[] PROGMEM = {
    5, 24, 41, 58, 92
};
static const PROGMEM PressureTableCalibration vdo5bar_dual_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo5bar_dual_resistance,
    .pressure_table = vdo5bar_pressure,
    .table_size = 5
};

// 10 bar, dual-station
static const float vdo10bar_dual_resistance[] PROGMEM = {
    5, 15.5, 26, 35.5, 45, 53.5, 62, 70, 78, 85, 92
};
static const PROGMEM PressureTableCalibration vdo10bar_dual_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo10bar_dual_resistance,
    .pressure_table = vdo10bar_pressure,
    .table_size = 11
};

// 25 bar, dual-station (28 bar senders too)
static const float vdo25bar_dual_resistance[] PROGMEM = {
    5, 16, 26.5, 36.5, 45.5, 54.5, 62.5, 70.5, 78, 85, 92,
    100.5, 105.5
};
static const PROGMEM PressureTableCalibration vdo25bar_dual_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo25bar_dual_resistance,
    .pressure_table = vdo25bar_pressure,
    .table_size = 13
};

// ===== VDO 80 PSI OIL PRESSURE (US MARKET) TABLE DATA =====
// Source: VDO SingleViu manual curve 3.12
// Valid range: 0-80 PSI, 240-34Ω (DESCENDING resistance)
// Stored in DESCENDING resistance order (high R = low pressure)
// Pressure values stored as bar (1 PSI = 0.0689476 bar)
static const float vdo80psi_resistance[] PROGMEM = {
    240.0, 198.0, 177.0, 148.0, 120.0, 104.0, 82.0, 63.0, 34.0
};
static const float vdo80psi_pressure[] PROGMEM = {
    0.0, 0.6895, 1.3790, 1.7237, 2.0684, 2.4132, 2.7579, 4.1369, 5.5158
};

static const PROGMEM PressureTableCalibration vdo80psi_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo80psi_resistance,
    .pressure_table = vdo80psi_pressure,
    .table_size = 9
};

// ===== VDO FUEL LEVEL SENSOR TABLE DATA =====
// Source: VDO SingleViu manual curves 2.1 to 2.4
// Level values: 0.0 = Empty, 100.0 = Full

// Curve 2.1: 3-180Ω ascending (European standard)
static const float vdo_fuel180_resistance[] PROGMEM = {
    3.0, 21.0, 45.0, 65.0, 85.0, 112.0, 138.0, 159.0, 180.0
};
static const float vdo_fuel180_level[] PROGMEM = {
    0.0, 12.5, 25.0, 37.5, 50.0, 62.5, 75.0, 87.5, 100.0
};

static const PROGMEM LevelTableCalibration vdo_fuel180_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo_fuel180_resistance,
    .level_table = vdo_fuel180_level,
    .table_size = 9,
    .ascending = true
};

// Curve 2.2: 240-34Ω descending (European standard, reverse direction)
// Stored descending so interpolate() (descending) can be used directly
static const float vdo_fuel240_resistance[] PROGMEM = {
    240.0, 197.0, 153.0, 128.0, 103.0, 85.0, 68.0, 51.0, 34.0
};
static const float vdo_fuel240_level[] PROGMEM = {
    0.0, 12.5, 25.0, 37.5, 50.0, 62.5, 75.0, 87.5, 100.0
};

static const PROGMEM LevelTableCalibration vdo_fuel240_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo_fuel240_resistance,
    .level_table = vdo_fuel240_level,
    .table_size = 9,
    .ascending = false
};

// Curve 2.3: 75-3Ω descending (tubular sensor)
// Stored descending so interpolate() (descending) can be used directly
static const float vdo_fuel75_resistance[] PROGMEM = {
    75.0, 66.0, 57.0, 48.0, 39.0, 30.0, 21.0, 12.0, 3.0
};
static const float vdo_fuel75_level[] PROGMEM = {
    0.0, 12.5, 25.0, 37.5, 50.0, 62.5, 75.0, 87.5, 100.0
};

static const PROGMEM LevelTableCalibration vdo_fuel75_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo_fuel75_resistance,
    .level_table = vdo_fuel75_level,
    .table_size = 9,
    .ascending = false
};

// Curve 2.4: 0-90Ω ascending (US standard)
static const float vdo_fuel90_resistance[] PROGMEM = {
    0.0, 11.0, 23.0, 34.0, 45.0, 56.0, 68.0, 79.0, 90.0
};
static const float vdo_fuel90_level[] PROGMEM = {
    0.0, 12.5, 25.0, 37.5, 50.0, 62.5, 75.0, 87.5, 100.0
};

static const PROGMEM LevelTableCalibration vdo_fuel90_table_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = vdo_fuel90_resistance,
    .level_table = vdo_fuel90_level,
    .table_size = 9,
    .ascending = true
};

#endif // VDO_CALIBRATIONS_H
