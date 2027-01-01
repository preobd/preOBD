/*
 * layout_megasquirt.cpp - The MEGASQUIRT layout: MegaSquirt's CAN broadcast
 * for gauges and dashes that listen to an MS2/Extra or MS3 ECU (#822;
 * docs/can/MEGASQUIRT.md)
 *
 * Source: "Megasquirt-2 and Megasquirt-3 CAN realtime data broadcasting
 * format", 2016-02-17. 500 kbit/s, 11-bit IDs, big-endian. A MegaSquirt has two
 * broadcasts and a gauge may read either or both, so this sends both, at their
 * default IDs:
 *
 *   Simplified dash broadcasting    0x5E8-0x5EC (1512-1516)
 *   Advanced realtime data          0x5F0 + group (1520 + group), only the
 *                                   groups with a channel preOBD can fill
 *
 *   temperatures   0.1 degF, signed
 *   MAP, baro      0.1 kPa absolute, signed
 *   speed          0.1 m/s
 *   battery        0.1 V, signed;   TPS 0.1 %, signed
 *
 * MegaSquirt has no channel for oil pressure and the like: its users wire them
 * to generic sensor inputs, and tell the gauge which. The spec gives those no
 * unit (the ECU's owner scales them), so preOBD fixes the slots:
 *
 *   sensor 1  oil pressure      0.1 psi gauge
 *   sensor 2  fuel pressure     0.1 psi gauge
 *   sensor 3  oil temperature   0.1 degF
 *   sensor 4  gearbox oil temp  0.1 degF
 *
 * Sensors 1 and 2 are the two the simplified broadcast carries.
 *
 * No data is 0 and a frame none of whose signals maps to an input is not sent
 * (CAN_LAYOUT_ZERO_NO_DATA), as in HALTECH: the spec has no "not available"
 * value. The frame index is the position in MEGASQUIRT_FRAME_IDS.
 */

#include "../../config.h"

#if INCLUDE_CAN_LAYOUTS

#include <Arduino.h>
#include "can_layout.h"
#include "can_layout_ids.h"
#include "../../sensors/calibration_types.h"
#include "../../sensors/generated/registry_enums.h"

// UNITS_REGISTRY indices (asserted in test_can_layout)
#define U_F   1
#define U_PSI 3
#define U_KPA 4
#define N     LAYOUT_UNITS_NONE
#define S16   LAYOUT_SIGNED

//              frame  app    inst  byte len flags measurement         units  scale  offset    min      max
#define FTEMP(f, app, inst, b)  { f, app, inst, b, 2, S16, MEASURE_TEMPERATURE, U_F,   0.1f, 0.0f, -58.0f, 3276.0f }
#define PSIG(f, app, b)         { f, app, 1,    b, 2, S16, MEASURE_PRESSURE,    U_PSI, 0.1f, 0.0f, -14.7f, 3276.0f }
#define KPAA(f, app, b)         { f, app, 1,    b, 2, S16, MEASURE_PRESSURE,    U_KPA, 0.1f, 0.0f, 0.0f,   3276.0f }
#define RPM16(f, b)             { f, APP_ENGINE_RPM,        1, b, 2, 0,   MEASURE_RPM,     N, 1.0f,  0.0f, 0.0f, 20000.0f }
#define TPS16(f, b)             { f, APP_THROTTLE_POSITION, 1, b, 2, S16, MEASURE_PERCENT, N, 0.1f,  0.0f, 0.0f, 100.0f }
#define BATT16(f, b)            { f, APP_PRIMARY_BATTERY,   1, b, 2, S16, MEASURE_VOLTAGE, N, 0.1f,  0.0f, 0.0f, 30.0f }
#define VSS16(f, b)             { f, APP_VEHICLE_SPEED,     1, b, 2, 0,   MEASURE_SPEED,   N, 0.36f, 0.0f, 0.0f, 655.0f }   // 0.1 m/s = 0.36 km/h

const PROGMEM CanLayoutSignal MEGASQUIRT_SIGNALS[] = {
    // ---- Simplified ----
    // 0x5E8 (frame 0): map, rpm, clt, tps
    KPAA(0, APP_MAP_PRESSURE, 0),
    RPM16(0, 2),
    FTEMP(0, APP_COOLANT_TEMP, 1, 4),
    TPS16(0, 6),
    // 0x5E9 (frame 1): pw1, pw2, mat, adv_deg
    FTEMP(1, APP_INTAKE_AIR_TEMP, 1, 4),
    // 0x5EA (frame 2): afrtgt1, AFR1, EGOcor1, egt1, pwseq1
    FTEMP(2, APP_EGT, 1, 4),
    // 0x5EB (frame 3): batt, sensors1, sensors2, knk_rtd
    BATT16(3, 0),
    PSIG(3, APP_OIL_PRESSURE, 2),
    PSIG(3, APP_FUEL_PRESSURE, 4),
    // 0x5EC (frame 4): VSS1, tc_retard, launch_timing
    VSS16(4, 0),
    // ---- Advanced ----
    // group 0 (frame 5): seconds, pw1, pw2, rpm
    RPM16(5, 6),
    // group 2 (frame 6): baro, map, mat, clt
    KPAA(6, APP_BAROMETRIC_PRESSURE, 0),
    KPAA(6, APP_MAP_PRESSURE, 2),
    FTEMP(6, APP_INTAKE_AIR_TEMP, 1, 4),
    FTEMP(6, APP_COOLANT_TEMP, 1, 6),
    // group 3 (frame 7): tps, batt, afr1_old, afr2_old
    TPS16(7, 0),
    BATT16(7, 2),
    // group 13 (frame 8): sensors1-4
    PSIG(8, APP_OIL_PRESSURE, 0),
    PSIG(8, APP_FUEL_PRESSURE, 2),
    FTEMP(8, APP_OIL_TEMP, 1, 4),
    FTEMP(8, APP_TRANS_TEMP, 1, 6),
    // groups 22, 23 (frames 9, 10): egt1-8
    FTEMP(9, APP_EGT, 1, 0),
    FTEMP(9, APP_EGT, 2, 2),
    FTEMP(9, APP_EGT, 3, 4),
    FTEMP(9, APP_EGT, 4, 6),
    FTEMP(10, APP_EGT, 5, 0),
    FTEMP(10, APP_EGT, 6, 2),
    FTEMP(10, APP_EGT, 7, 4),
    FTEMP(10, APP_EGT, 8, 6),
    // group 42 (frame 11): VSS1-4
    VSS16(11, 0),
};

const CanLayout MEGASQUIRT_LAYOUT = {
    MEGASQUIRT_SIGNALS,
    (uint8_t)(sizeof(MEGASQUIRT_SIGNALS) / sizeof(MEGASQUIRT_SIGNALS[0])),
    MEGASQUIRT_FRAMES,
    0,
    MEGASQUIRT_FRAME_IDS,
    CAN_LAYOUT_ZERO_NO_DATA,
};

static_assert(sizeof(MEGASQUIRT_SIGNALS) / sizeof(MEGASQUIRT_SIGNALS[0]) <= CAN_LAYOUT_MAX_SIGNALS,
              "CAN_LAYOUT_MAX_SIGNALS bounds the per-output map");
static_assert(MEGASQUIRT_FRAMES <= LAYOUT_MAX_FRAMES, "a pass holds every frame");

#endif  // INCLUDE_CAN_LAYOUTS
