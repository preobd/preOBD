/*
 * layout_maxxecu.cpp - The MAXXECU layout: MaxxECU's default CAN output, for
 * gauges and dashes that listen to a MaxxECU (#822; docs/can/MAXXECU.md)
 *
 * Source: "MaxxECU default CAN output protocol", version 1.3 (2020-09-29), the
 * web help page and MaxxECU's own DBC file. 500 kbit/s, 11-bit IDs,
 * LITTLE-endian, 16-bit signed except fuel pressure. Only the channels preOBD
 * has an application for are filled.
 *
 *   temperatures   0.1 degC;  EGT 1 degC
 *   pressures      0.1 kPa: MAP and baro absolute, oil and fuel gauge
 *   speed          0.1 km/h;  battery 0.01 V;  TPS 0.1 %
 *
 * MaxxECU's documents don't say whether oil and fuel pressure are gauge or
 * absolute. preOBD sends gauge pressure, what a sender on an oil gallery reads
 * (ARCHITECTURE.md §14.8: a value stays in its application's reference unless
 * the format is known to carry another).
 *
 * No data is 0 and a frame none of whose signals maps to an input is not sent
 * (CAN_LAYOUT_ZERO_NO_DATA), as in HALTECH: the protocol has no "not
 * available" value. The frame index is the position in MAXXECU_FRAME_IDS.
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
#define LE    LAYOUT_LITTLE_ENDIAN
#define SLE   (LAYOUT_SIGNED | LAYOUT_LITTLE_ENDIAN)

//             frame  app    inst  byte len flags measurement         units  scale  offset    min      max
#define CTEMP(f, app, b)     { f, app, 1,       b, 2, SLE, MEASURE_TEMPERATURE, N,     0.1f, 0.0f, -50.0f, 3276.0f }
#define EGTC(f, inst, b)     { f, APP_EGT, inst, b, 2, SLE, MEASURE_TEMPERATURE, N,    1.0f, 0.0f, -50.0f, 3000.0f }
#define KPA16(f, app, b, fl) { f, app, 1,       b, 2, fl,  MEASURE_PRESSURE,    U_KPA, 0.1f, 0.0f, 0.0f,   3276.0f }

const PROGMEM CanLayoutSignal MAXXECU_SIGNALS[] = {
    // 0x520 (frame 0): RPM, TPS, MAP, lambda
    { 0, APP_ENGINE_RPM,        1, 0, 2, SLE, MEASURE_RPM,     N, 1.0f,  0.0f, 0.0f, 20000.0f },
    { 0, APP_THROTTLE_POSITION, 1, 2, 2, SLE, MEASURE_PERCENT, N, 0.1f,  0.0f, 0.0f, 100.0f },
    KPA16(0, APP_MAP_PRESSURE, 4, SLE),
    // 0x522 (frame 1): ..., vehicle speed
    { 1, APP_VEHICLE_SPEED,     1, 6, 2, SLE, MEASURE_SPEED,   N, 0.1f,  0.0f, 0.0f, 655.0f },
    // 0x530 (frame 2): battery, baro, intake air, coolant
    { 2, APP_PRIMARY_BATTERY,   1, 0, 2, SLE, MEASURE_VOLTAGE, N, 0.01f, 0.0f, 0.0f, 30.0f },
    KPA16(2, APP_BAROMETRIC_PRESSURE, 2, SLE),
    CTEMP(2, APP_INTAKE_AIR_TEMP, 4),
    CTEMP(2, APP_COOLANT_TEMP, 6),
    // 0x531 (frame 3): ..., EGT 1; 0x532 (frame 4): EGT 2-5; 0x533 (frame 5): EGT 6-8, EGT highest
    EGTC(3, 1, 6),
    EGTC(4, 2, 0),
    EGTC(4, 3, 2),
    EGTC(4, 4, 4),
    EGTC(4, 5, 6),
    EGTC(5, 6, 0),
    EGTC(5, 7, 2),
    EGTC(5, 8, 4),
    // 0x536 (frame 6): gear, boost duty, oil pressure, oil temperature (the last two since v1.3)
    KPA16(6, APP_OIL_PRESSURE, 4, SLE),
    CTEMP(6, APP_OIL_TEMP, 6),
    // 0x537 (frame 7): fuel pressure 1 (the one unsigned field), wastegate, coolant pressure, boost target
    KPA16(7, APP_FUEL_PRESSURE, 0, LE),
    // 0x540 (frame 8): ..., transmission, differential temperature
    CTEMP(8, APP_TRANS_TEMP, 4),
    CTEMP(8, APP_DIFF_TEMP, 6),
};

const CanLayout MAXXECU_LAYOUT = {
    MAXXECU_SIGNALS,
    (uint8_t)(sizeof(MAXXECU_SIGNALS) / sizeof(MAXXECU_SIGNALS[0])),
    MAXXECU_FRAMES,
    0,
    MAXXECU_FRAME_IDS,
    CAN_LAYOUT_ZERO_NO_DATA,
};

static_assert(sizeof(MAXXECU_SIGNALS) / sizeof(MAXXECU_SIGNALS[0]) <= CAN_LAYOUT_MAX_SIGNALS,
              "CAN_LAYOUT_MAX_SIGNALS bounds the per-output map");
static_assert(MAXXECU_FRAMES <= LAYOUT_MAX_FRAMES, "a pass holds every frame");

#endif  // INCLUDE_CAN_LAYOUTS
