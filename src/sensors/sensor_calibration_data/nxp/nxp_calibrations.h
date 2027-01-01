/*
 * nxp_calibrations.h - NXP/Freescale Sensor Calibration Data
 *
 * Contains calibrations for NXP (formerly Freescale) sensors.
 * Includes MPX series integrated pressure sensors with signal conditioning.
 */

#ifndef NXP_CALIBRATIONS_H
#define NXP_CALIBRATIONS_H

#include <Arduino.h>
#include "../../calibration_types.h"
#include "../../../config.h"

// ===== NXP/FREESCALE MPX SERIES PRESSURE SENSORS =====

// Freescale (NXP) MPX4250AP (20-250 kPa absolute, 0.2V-4.8V at a 5V supply)
// Source: Freescale MPX4250A datasheet, Rev 6, 12/2006
//   VOUT = VS * (0.004 * P - 0.04), P in kPa
// Integrated pressure sensor with signal conditioning
// Output: 0.2V @ 20kPa, 4.8V @ 250kPa
// WARNING: Designed for 5V systems. For 3.3V systems, use voltage divider
static const PROGMEM LinearCalibration mpx4250ap_linear_cal = {
    .voltage_min = 0.2,
    .voltage_max = 4.8,
    .output_min = 0.2,    // 20 kPa = 0.2 bar
    .output_max = 2.5,    // 250 kPa = 2.5 bar
    .enable_pullup = true
};

// Freescale (NXP) MPX5700AP (15-700 kPa absolute, 0.3V-4.7V at a 5V supply)
// Source: Freescale MPX5700 datasheet, Rev 10, 10/2012
//   VOUT = VS * (0.0012858 * P + 0.04), P in kPa
// Integrated pressure sensor with signal conditioning
// Output: 0.296V @ 15kPa, 4.7V @ 700kPa. The line below starts at 0 kPa (0.2V),
// where the formula does; the sensor itself is rated from 15 kPa.
// WARNING: Designed for 5V systems. For 3.3V systems, use voltage divider
static const PROGMEM LinearCalibration mpx5700ap_linear_cal = {
    .voltage_min = 0.2,
    .voltage_max = 4.7,
    .output_min = 0.0,    // 0 kPa, at 0.2V
    .output_max = 7.0,    // 700 kPa = 7.0 bar
    .enable_pullup = true
};

#endif // NXP_CALIBRATIONS_H
