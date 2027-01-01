/*
 * calibration_types.h - Calibration structs and measurement type definitions
 */

#ifndef CALIBRATION_TYPES_H
#define CALIBRATION_TYPES_H

#include <Arduino.h>

// Measurement type enumeration
// Defines the physical quantity being measured (what, not how)
// This determines which conversion functions to use for display and OBD output
enum MeasurementType {
    MEASURE_TEMPERATURE,  // Celsius -> F/C
    MEASURE_PRESSURE,     // Bar -> PSI/kPa/inHg/bar
    MEASURE_VOLTAGE,      // Volts
    MEASURE_RPM,          // RPM
    MEASURE_HUMIDITY,     // Percent
    MEASURE_ELEVATION,    // Meters -> feet/meters
    MEASURE_DIGITAL,      // Digital on/off (float switch)
    MEASURE_SPEED,        // Vehicle speed in km/h
    MEASURE_PERCENT,      // Normalized 0-100% (TPS, fuel level, engine load, etc.)
    // Imported OBD-II PIDs (#509). Append only: the value is stored per input.
    MEASURE_DISTANCE,     // Kilometers -> km/mi (odometer, distance with MIL on)
    MEASURE_TIME,         // Seconds -> s/min/h (run time, time since codes cleared)
    MEASURE_MASS_FLOW,    // Grams per second -> g/s, lb/min (MAF)
    MEASURE_FUEL_RATE     // Liters per hour -> L/h, gal/h (engine fuel rate)
};

// Typical 10 kΩ NTC (25 °C, β = 3950 K) — what the Steinhart/Beta readers
// assume with neither a preset nor a custom calibration (the generic NTC
// sensors), and what CAL BIAS seeds from on such a sensor so overriding only
// the bias can't leave zeroed coefficients behind (#465). One definition so
// the readers and the seed can't drift apart.
static const float NTC_DEFAULT_BIAS_OHMS   = 10000.0f;
static const float NTC_DEFAULT_STEINHART_A = 1.129241e-3f;
static const float NTC_DEFAULT_STEINHART_B = 2.341077e-4f;
static const float NTC_DEFAULT_STEINHART_C = 8.775468e-8f;
static const float NTC_DEFAULT_BETA        = 3950.0f;
static const float NTC_DEFAULT_R0_OHMS     = 10000.0f;
static const float NTC_DEFAULT_T0_C        = 25.0f;

// Calibration type enumeration (for type safety)
enum CalibrationType {
    CAL_NONE,
    CAL_THERMISTOR_STEINHART,
    CAL_THERMISTOR_TABLE,    // Was CAL_THERMISTOR_LOOKUP
    CAL_THERMISTOR_BETA,
    CAL_PRESSURE_POLYNOMIAL,
    CAL_PRESSURE_TABLE,      // Pressure sensor using lookup table
    CAL_LINEAR,              // Linear sensor (temperature, pressure, etc.)
    CAL_VOLTAGE_DIVIDER,
    CAL_RPM,
    CAL_SPEED,               // Speed sensor calibration
    CAL_CAN_IMPORT,          // CAN bus imported sensor
    CAL_LEVEL_TABLE,         // Fluid level sensor using lookup table
    CAL_COIL,                // RPM from ignition pulses (#816)

    NUM_CALIBRATION_TYPES    // Sentinel -- keep LAST. Total count of CalibrationType
                              // values; a switch over CalibrationType that must stay
                              // exhaustive (json_config.cpp's getCalibrationType() /
                              // exportCalibration()) static_asserts against this so a
                              // new value added above fails the build instead of
                              // silently emitting an unimportable record (#382).
};

// ===== CALIBRATION STRUCTURES =====

// Thermistor calibration using Steinhart-Hart equation
// 1/T = A + B*ln(R) + C*(ln(R))^3
typedef struct {
    float bias_resistor;    // Pull-down resistor in ohms
    float steinhart_a;      // Steinhart-Hart A coefficient
    float steinhart_b;      // Steinhart-Hart B coefficient
    float steinhart_c;      // Steinhart-Hart C coefficient
} ThermistorSteinhartCalibration;

// Thermistor calibration using Beta parameter equation
// T(K) = 1 / (1/T0(K) + (1/β) * ln(R/R0))
typedef struct {
    float bias_resistor;    // Pull-down resistor in ohms
    float beta;             // Beta coefficient in Kelvin (typically 3000-5000K)
    float r0;               // Reference resistance in ohms (typically at 25°C)
    float t0;               // Reference temperature in Celsius (user input, converted to K for calc)
} BetaCalibration;

// Thermistor calibration using lookup table interpolation
typedef struct {
    float bias_resistor;           // Pull-down resistor in ohms
    const float* resistance_table; // Pointer to resistance array (ohms)
    const float* temperature_table;// Pointer to temperature array (°C)
    byte table_size;              // Number of entries in tables
} ThermistorLookupCalibration;

// Linear sensor calibration (works for temperature, pressure, voltage, etc.)
// Y = (V - V_min) / (V_max - V_min) * (Y_max - Y_min) + Y_min
typedef struct {
    float voltage_min;      // Minimum sensor voltage (V)
    float voltage_max;      // Maximum sensor voltage (V)
    float output_min;       // Output value at V_min (units depend on measurementType)
    float output_max;       // Output value at V_max (units depend on measurementType)
    // Enable internal pin pull-up for disconnect detection. Only safe for low
    // output-impedance sensors with integrated signal conditioning (MPX series,
    // AEM, etc.). Pull-up will skew readings on high-Z signals like raw pot TPS.
    bool enable_pullup;
} LinearCalibration;

// Pressure sensor calibration - Polynomial (VDO sensors)
// Uses quadratic formula to solve VDO's pressure-to-resistance polynomial
typedef struct {
    float bias_resistor;   // Pull-down resistor in ohms
    float poly_a;          // Polynomial coefficient A
    float poly_b;          // Polynomial coefficient B
    float poly_c;          // Polynomial coefficient C
} PressurePolynomialCalibration;
typedef PressurePolynomialCalibration PolynomialCalibration;

// Pressure sensor calibration using lookup table interpolation
// For VDO resistive pressure senders with non-linear R/P curves
typedef struct {
    float bias_resistor;           // Pull-down resistor in ohms
    const float* resistance_table; // Pointer to resistance array (ohms) - ASCENDING order
    const float* pressure_table;   // Pointer to pressure array (bar)
    byte table_size;               // Number of entries in tables
} PressureTableCalibration;

// Fluid level sensor calibration using lookup table interpolation
// Resistance→percentage tables for VDO fuel level senders
// For ascending sensors (3-180Ω, 0-90Ω): store resistance ascending, level 0→100
// For descending sensors (240-33Ω, 75-3Ω): store resistance descending, level 0→100
typedef struct {
    float bias_resistor;           // Pull-down resistor in ohms
    const float* resistance_table; // Pointer to resistance array (ohms)
    const float* level_table;      // Pointer to level array (%, 0-100)
    byte table_size;               // Number of entries in tables
    bool ascending;                // true = resistance increases with level (use interpolateAscending)
} LevelTableCalibration;

// Voltage divider calibration
typedef struct {
    float r1;              // High-side resistor (ohms)
    float r2;              // Low-side resistor (ohms)
    float correction;      // Correction factor (multiplier, typically 1.0)
    float offset;          // Voltage offset (typically 0.0)
} VoltageDividerCalibration;

// ===== RPM CALIBRATION STRUCTURES =====
typedef struct {
    byte poles;              // Number of alternator poles (8, 10, 12, 14, 16)
    float pulley_ratio;      // Alternator/Engine pulley ratio (e.g., 3.0 for 3:1)
    float calibration_mult;  // Fine-tuning multiplier (default 1.0, adjust empirically)
    uint16_t timeout_ms;     // Timeout for zero RPM (ms, default 2000)
    uint16_t min_rpm;        // Minimum valid RPM (default 100)
    uint16_t max_rpm;        // Maximum valid RPM (default 10000)
} RPMCalibration;

// Ignition pulses: a tach output or coil negative (#816)
typedef struct {
    uint8_t sparks;          // Sparks in two crank turns: the cylinder count, for one coil
    uint16_t timeout_ms;     // Timeout for zero RPM (ms)
    uint16_t min_rpm;        // Minimum valid RPM
    uint16_t max_rpm;        // Maximum valid RPM; also bounds the holdoff after a spark
} CoilCalibration;

// ===== SPEED CALIBRATION STRUCTURE =====
typedef struct {
    uint8_t pulses_per_rev;      // Number of pulses per wheel/shaft revolution (gear teeth)
    uint16_t tire_circumference_mm; // Tire rolling circumference in millimeters
    float final_drive_ratio;     // Differential/transmission ratio (e.g., 3.73 for 3.73:1)
    float calibration_mult;      // Fine-tuning multiplier (default 1.0)
    uint16_t timeout_ms;         // Timeout for zero speed (ms, default 2000)
    uint16_t max_speed_kph;      // Maximum valid speed in km/h (safety check, default 300)
} SpeedCalibration;

// ===== CAN SENSOR CALIBRATION STRUCTURE =====
// For sensors imported from CAN bus (OBD-II, J1939, custom protocols)
#define CAN_DEFAULT_TIMEOUT_MS 2000  // ms before cached CAN data is considered stale
// Value bytes the frame cache keeps per (ID, PID): a single frame's 8, or a
// reassembled multi-frame Mode 01 reply's data (0x7F run time: support byte
// + 3 x 4 bytes, the longest in the PID table) (#527)
#define CAN_FRAME_DATA_MAX     13
typedef struct {
    uint16_t source_can_id;      // CAN ID to listen for (0x7E8 for OBD-II, 0x400+ for J1939)
    uint8_t source_pid;          // PID or identifier byte within CAN frame
    uint8_t data_offset;         // Byte offset within CAN frame data (offset + length <= CAN_FRAME_DATA_MAX)
    uint8_t data_length;         // Number of bytes to extract (1-4)
    bool is_big_endian;          // Byte order: true for big-endian (OBD-II), false for little-endian
    float scale_factor;          // Conversion multiplier (e.g., 0.25 for RPM)
    float offset;                // Conversion offset (e.g., -40 for temperature)
    uint16_t timeout_ms;         // Stale-data timeout (ms); 0 treated as CAN_DEFAULT_TIMEOUT_MS
} CANSensorCalibration;

#endif
