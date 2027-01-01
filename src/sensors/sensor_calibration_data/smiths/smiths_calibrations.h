/*
 * smiths_calibrations.h - Smiths Instrument Sensor Calibration Data
 *
 * Calibration data for Smiths temperature and pressure senders used on
 * British classic cars: MG, Triumph, Jaguar, Austin-Healey, Mini, Morgan.
 *
 * Data source: Published resistance specifications, community bench measurements,
 * and cross-reference to aftermarket equivalent part numbers. These curves are
 * consistent across multiple sources for TT6811/TT4201; GTR104 is 3-point only.
 *
 * All Smiths senders are low-impedance (10–700Ω) — use SENSOR_BIAS_LOW_Z (100Ω position).
 */

#ifndef SMITHS_CALIBRATIONS_H
#define SMITHS_CALIBRATIONS_H

#include <Arduino.h>
#include "../../calibration_types.h"
#include "../../sensor_calibration_data.h"

// ===== SMITHS TT6811 COOLANT TEMP SENDER =====
// Smiths TT6811: gauge sender for MG, Triumph TR4/TR6, Austin-Healey, Mini
// Electrical: single-wire NTC, body-grounded, drives Smiths temperature gauge
// Resistance decreases with temperature (NTC characteristic)
// Valid range: 2.5–120°C
// Source, 70–120°C: Published Smiths specification sheet; confirmed across multiple sources
// Source, below 70°C: a parts seller's figures for the Unipart GTR101, the same
//   sender: 2090Ω at 2.5°C, 234 at 52, 149 at 65 (classiccarpartsaustralia.com.au).
//   Its figures from 75 to 99°C agree with the Smiths ones to 0.7°C. The points in
//   between follow the usual NTC law; nothing was published from 2.5 to 52°C.
// Bias: SENSOR_BIAS_LOW_Z (100Ω) — sender range 30–2090Ω
static const float smiths_tt6811_resistance[] PROGMEM = {
    2090.0, 1836.6, 1427.9, 1119.9,  885.6,  705.9,  566.9,
     458.5,  373.4,  306.0,  252.3,  234.0,  210.2,  176.5,
     149.0,  128.0,   92.0,   70.0,   50.0,   38.0,   30.0
};
static const float smiths_tt6811_temperature[] PROGMEM = {
       2.5,    5.0,   10.0,   15.0,   20.0,   25.0,   30.0,
      35.0,   40.0,   45.0,   50.0,   52.0,   55.0,   60.0,
      65.0,   70.0,   80.0,   90.0,  100.0,  110.0,  120.0
};

static const PROGMEM ThermistorLookupCalibration smiths_tt6811_temp_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = smiths_tt6811_resistance,
    .temperature_table = smiths_tt6811_temperature,
    .table_size = 21
};

// ===== SMITHS TT4201 COOLANT TEMP SENDER (JAGUAR E-TYPE) =====
// Smiths TT4201: gauge sender for Jaguar E-Type and related XK-engine cars
// Electrical: single-wire NTC, body-grounded, drives Smiths temperature gauge
// Resistance decreases with temperature (NTC characteristic)
// Valid range: 30–110°C (6 points)
// Source: Published Smiths specification sheet; consistent with E-Type FSM specs
// Bias: SENSOR_BIAS_LOW_Z (100Ω) — sender range 10–180Ω
static const float smiths_tt4201_resistance[] PROGMEM = {
    180.0, 156.0,  84.0,  49.4,  31.0,  10.0
};
static const float smiths_tt4201_temperature[] PROGMEM = {
     30.0,  40.0,  60.0,  80.0, 100.0, 110.0
};

static const PROGMEM ThermistorLookupCalibration smiths_tt4201_temp_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = smiths_tt4201_resistance,
    .temperature_table = smiths_tt4201_temperature,
    .table_size = 6
};

// ===== SMITHS GTR104 COOLANT TEMP SENDER (GENERIC BRITISH GAUGE) =====
// Smiths GTR104: generic gauge sender used across many British classics
// Electrical: single-wire NTC, body-grounded, drives Smiths/Jaeger temperature gauge
// Valid range: 20–100°C
// Source: Community bench measurements — 3 data points (675Ω@20°C, 165Ω@60°C, 47.5Ω@100°C)
// Calibration type: CAL_THERMISTOR_STEINHART — Steinhart-Hart coefficients derived
//   to pass exactly through all 3 measured points (3 parameters, 3 anchors = exact fit).
//   Pair-wise β across the 3 points varies 3440–3870K, so no single β can fit them
//   — Steinhart-Hart's 3-parameter cubic-log form is the appropriate model.
// Accuracy: exact at 20/60/100°C anchors. Between-anchor interpolation error
//   estimated ±2–3°C, limited mostly by the sparseness of source data itself.
//   Extrapolation below 20°C or above 100°C is not recommended.
// WARNING: Limited source data — only 3 community-measured points. For precision
//   applications use TT6811 or TT4201 if those match your gauge. A full bench-
//   verified R-vs-T table would improve accuracy further (see issue #141).
// Bias: SENSOR_BIAS_LOW_Z (100Ω) — sender range 47.5–675Ω (cold end readable on 100Ω:
//   V = 5 × 100/775 = 0.65V → ~530 counts on 10-bit ADC, adequate resolution)
// Coefficients: solved from the 3x3 system
//   [1, ln(R_i), ln(R_i)^3] · [A,B,C]^T = 1/T_i(K) for i ∈ {20°C, 60°C, 100°C}
static const PROGMEM ThermistorSteinhartCalibration smiths_gtr104_temp_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .steinhart_a = 1.821363e-03f,
    .steinhart_b = 2.106448e-04f,
    .steinhart_c = 7.868854e-07f
};

// ===== SMITHS BP/ACP OIL PRESSURE SENDER =====
// Smiths oil pressure sender for BP and ACP gauges (MG, Triumph, many others)
// Electrical: variable-resistance sender, 240Ω @ 0 psi, decreasing to 20Ω @ 80 psi
// Full-scale pressure varies by application: 60–100 PSI depending on gauge
// Source: Published Smiths endpoint specifications (2 points confirmed)
// WARNING: Only endpoints are from the Smiths spec. Intermediate points below
//   are true linear R-vs-P interpolation — Smiths oil senders are typically
//   approximately linear but this is not guaranteed. Accuracy estimated ±10%
//   full scale between endpoints. Bench-verified points welcome (issue #141).
// Resistance stored ASCENDING (20→240Ω) with pressure DESCENDING (80→0 psi)
// to satisfy readPressureTable()'s interpolateAscending() requirement.
// Bias: SENSOR_BIAS_LOW_Z (100Ω) — sender range 20–240Ω
static const float smiths_oil_bp_resistance[] PROGMEM = {
     20.0,  56.6,  93.4, 130.0, 166.6, 203.4, 240.0
};
static const float smiths_oil_bp_pressure[] PROGMEM = {
    PSI_TO_BAR(80), PSI_TO_BAR(66.7), PSI_TO_BAR(53.3), PSI_TO_BAR(40),
    PSI_TO_BAR(26.7), PSI_TO_BAR(13.3), PSI_TO_BAR(0)
};

static const PROGMEM PressureTableCalibration smiths_oil_bp_cal = {
    .bias_resistor = SENSOR_BIAS_LOW_Z,
    .resistance_table = smiths_oil_bp_resistance,
    .pressure_table = smiths_oil_bp_pressure,
    .table_size = 7
};

#endif // SMITHS_CALIBRATIONS_H
