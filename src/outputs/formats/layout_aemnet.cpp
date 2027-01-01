/*
 * layout_aemnet.cpp - The AEMNET layout: the frames an AEM ECU broadcasts, for
 * gauges and dashes that listen to one (#822; docs/can/AEMNET.md)
 *
 * Source: AEM's "AEMnet" document, AEMNet_170116_Public.pdf (2017-01-16), the
 * Infinity EMS frames. 500 kbit/s, 29-bit IDs (CAN_LAYOUT_EXT_ID), BIG-endian.
 * Only the channels preOBD has an application for are filled; there is none
 * for EGT, which no AEM ECU frame carries.
 *
 *   temperatures   1 degC in one byte: air and coolant signed, oil and
 *                  transmission unsigned from -50 degC
 *   pressures      MAP 0.1 kPa and baro 0.25 kPa from 50 kPa, absolute;
 *                  oil and fuel 0.04 bar, brake 0.1 psi (0.006895 bar), gauge
 *   RPM            25600 / 65536 rpm;  throttle 100 / 65536 %
 *   speed          0.00390625 mph;  battery 0.0002455 V (16.09 V at most)
 *
 * AEM gives oil, fuel and brake pressure as gauge pressure (bar(g), PSIg).
 *
 * No data is 0 and a frame none of whose signals maps to an input is not sent
 * (CAN_LAYOUT_ZERO_NO_DATA), as in HALTECH: the protocol has no "not
 * available" value. A raw 0 reads as -50 degC in the fields that start there,
 * and as 50 kPa in baro. The frame index is the position in AEMNET_FRAME_IDS.
 */

#include "../../config.h"

#if INCLUDE_CAN_LAYOUTS

#include <Arduino.h>
#include "can_layout.h"
#include "can_layout_ids.h"
#include "../../sensors/calibration_types.h"
#include "../../sensors/generated/registry_enums.h"

#define U_KPA 4    // UNITS_REGISTRY index of KPA (asserted in test_can_layout)
#define N     LAYOUT_UNITS_NONE
#define SGN   LAYOUT_SIGNED

const PROGMEM CanLayoutSignal AEMNET_SIGNALS[] = {
    // frame app             inst byte len flags  measurement     units  scale         offset  min     max
    // 0x01F0A000 (frame 0): RPM, load, throttle, air, coolant
    { 0, APP_ENGINE_RPM,          1, 0, 2, 0,   MEASURE_RPM,         N,     0.390625f,    0.0f,   0.0f,   25599.0f },
    { 0, APP_THROTTLE_POSITION,   1, 4, 2, 0,   MEASURE_PERCENT,     N,     0.00152587890625f, 0.0f, 0.0f, 99.99f },
    { 0, APP_INTAKE_AIR_TEMP,     1, 6, 1, SGN, MEASURE_TEMPERATURE, N,     1.0f,         0.0f,   -50.0f, 127.0f },
    { 0, APP_COOLANT_TEMP,        1, 7, 1, SGN, MEASURE_TEMPERATURE, N,     1.0f,         0.0f,   -50.0f, 127.0f },
    // 0x01F0A003 (frame 1): lambda 1 and 2, speed, gear, ignition timing, battery
    { 1, APP_VEHICLE_SPEED,       1, 2, 2, 0,   MEASURE_SPEED,       N,     0.0062865f,   0.0f,   0.0f,   411.9f },
    { 1, APP_PRIMARY_BATTERY,     1, 6, 2, 0,   MEASURE_VOLTAGE,     N,     0.0002455f,   0.0f,   0.0f,   16.08f },
    // 0x01F0A004 (frame 2): MAP, VE, fuel pressure, oil pressure, lambda target, flags
    { 2, APP_MAP_PRESSURE,        1, 0, 2, 0,   MEASURE_PRESSURE,    U_KPA, 0.1f,         0.0f,   0.0f,   6553.0f },
    { 2, APP_FUEL_PRESSURE,       1, 3, 1, 0,   MEASURE_PRESSURE,    N,     0.04f,        0.0f,   0.0f,   10.2f },
    { 2, APP_OIL_PRESSURE,        1, 4, 1, 0,   MEASURE_PRESSURE,    N,     0.04f,        0.0f,   0.0f,   10.2f },
    // 0x01F0A007 (frame 3): ..., baro, ..., oil temperature, flags
    { 3, APP_BAROMETRIC_PRESSURE, 1, 3, 1, 0,   MEASURE_PRESSURE,    U_KPA, 0.25f,        50.0f,  50.0f,  113.75f },
    { 3, APP_OIL_TEMP,            1, 6, 1, 0,   MEASURE_TEMPERATURE, N,     1.0f,         -50.0f, -50.0f, 205.0f },
    // 0x01F0A008 (frame 4): transmission temperature, ..., error flags
    { 4, APP_TRANS_TEMP,          1, 0, 1, 0,   MEASURE_TEMPERATURE, N,     1.0f,         -50.0f, -50.0f, 205.0f },
    // 0x01F0A009 (frame 5): brake pressure, steering angle, launch boost target
    { 5, APP_BRAKE_PRESSURE,      1, 0, 2, 0,   MEASURE_PRESSURE,    N,     0.006895f,    0.0f,   0.0f,   451.8f },
};

const CanLayout AEMNET_LAYOUT = {
    AEMNET_SIGNALS,
    (uint8_t)(sizeof(AEMNET_SIGNALS) / sizeof(AEMNET_SIGNALS[0])),
    AEMNET_FRAMES,
    0,
    AEMNET_FRAME_IDS,
    CAN_LAYOUT_ZERO_NO_DATA | CAN_LAYOUT_EXT_ID,
};

static_assert(sizeof(AEMNET_SIGNALS) / sizeof(AEMNET_SIGNALS[0]) <= CAN_LAYOUT_MAX_SIGNALS,
              "CAN_LAYOUT_MAX_SIGNALS bounds the per-output map");
static_assert(AEMNET_FRAMES <= LAYOUT_MAX_FRAMES, "a pass holds every frame");

#endif  // INCLUDE_CAN_LAYOUTS
