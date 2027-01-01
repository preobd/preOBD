/*
 * can_layout_ids.cpp - see can_layout_ids.h. Pure.
 */

#include "../../config.h"

#if INCLUDE_CAN_LAYOUTS

#include <Arduino.h>
#include "can_layout_ids.h"
#include "../table/output_table.h"   // the layout formats

// Haltech's IDs for the channels preOBD has an application for. The rates are
// Haltech's (50/20/10/5 Hz); preOBD sends them all every interval (owner,
// #612 phase 4 decision 1).
const uint32_t HALTECH_FRAME_IDS[HALTECH_FRAMES] PROGMEM = {
    0x360,   // 0  RPM, MAP, TPS                       50 Hz
    0x361,   // 1  fuel pressure, oil pressure         50 Hz
    0x36B,   // 2  brake pressure front                20 Hz
    0x370,   // 3  vehicle speed                       20 Hz
    0x372,   // 4  battery voltage, barometric         10 Hz
    0x373,   // 5  EGT 1-4                             10 Hz
    0x374,   // 6  EGT 5-8                             10 Hz
    0x376,   // 7  ambient air temperature, humidity   10 Hz
    0x3E0,   // 8  coolant, air, oil temperature        5 Hz
    0x3E1,   // 9  gearbox oil, diff oil temperature    5 Hz
    0x6F8,   // 10 fuel level percentage                5 Hz
};

// MegaSquirt's default base IDs: 1512 for the simplified dash broadcast, 1520
// + group for the advanced one (#822)
const uint32_t MEGASQUIRT_FRAME_IDS[MEGASQUIRT_FRAMES] PROGMEM = {
    0x5E8,   // 0  MAP, RPM, coolant, TPS              simplified
    0x5E9,   // 1  air temperature
    0x5EA,   // 2  EGT 1
    0x5EB,   // 3  battery, sensors 1-2
    0x5EC,   // 4  speed
    0x5F0,   // 5  RPM                                 advanced group 0
    0x5F2,   // 6  baro, MAP, air, coolant             group 2
    0x5F3,   // 7  TPS, battery                        group 3
    0x5FD,   // 8  sensors 1-4                         group 13
    0x606,   // 9  EGT 1-4                             group 22
    0x607,   // 10 EGT 5-8                             group 23
    0x61A,   // 11 speed                               group 42
};

// MaxxECU's default IDs (#822)
const uint32_t MAXXECU_FRAME_IDS[MAXXECU_FRAMES] PROGMEM = {
    0x520,   // 0  RPM, TPS, MAP
    0x522,   // 1  speed
    0x530,   // 2  battery, baro, air, coolant
    0x531,   // 3  EGT 1
    0x532,   // 4  EGT 2-5
    0x533,   // 5  EGT 6-8
    0x536,   // 6  oil pressure, oil temperature
    0x537,   // 7  fuel pressure
    0x540,   // 8  transmission, differential temperature
};

// AEM's ECU IDs, 29-bit (#822)
const uint32_t AEMNET_FRAME_IDS[AEMNET_FRAMES] PROGMEM = {
    0x01F0A000,   // 0  RPM, throttle, air, coolant    50 Hz
    0x01F0A003,   // 1  speed, battery                 50 Hz
    0x01F0A004,   // 2  MAP, fuel and oil pressure     50 Hz
    0x01F0A007,   // 3  baro, oil temperature          25 Hz
    0x01F0A008,   // 4  transmission temperature        5 Hz
    0x01F0A009,   // 5  brake pressure                 25 Hz
};

uint8_t layoutFormatFrames(uint8_t format) {
    if (format == FMT_PREOBD) return PREOBD_FRAMES;
    if (format == FMT_HALTECH) return HALTECH_FRAMES;
    if (format == FMT_MEGASQUIRT) return MEGASQUIRT_FRAMES;
    if (format == FMT_MAXXECU) return MAXXECU_FRAMES;
    if (format == FMT_AEMNET) return AEMNET_FRAMES;
    return 0;
}

uint32_t layoutFormatFrameId(uint8_t format, uint8_t f) {
    if (format == FMT_HALTECH) return f < HALTECH_FRAMES ? (uint32_t)pgm_read_dword(&HALTECH_FRAME_IDS[f]) : 0xFFFFFFFFUL;
    if (format == FMT_MEGASQUIRT) return f < MEGASQUIRT_FRAMES ? (uint32_t)pgm_read_dword(&MEGASQUIRT_FRAME_IDS[f]) : 0xFFFFFFFFUL;
    if (format == FMT_MAXXECU) return f < MAXXECU_FRAMES ? (uint32_t)pgm_read_dword(&MAXXECU_FRAME_IDS[f]) : 0xFFFFFFFFUL;
    if (format == FMT_AEMNET) return f < AEMNET_FRAMES ? (uint32_t)pgm_read_dword(&AEMNET_FRAME_IDS[f]) : 0xFFFFFFFFUL;
    return (uint32_t)PREOBD_BASE_ID + f;
}

bool layoutFormatOwnsCanId(uint8_t format, uint32_t id) {
    const uint8_t n = layoutFormatFrames(format);
    for (uint8_t f = 0; f < n; f++) {
        if (layoutFormatFrameId(format, f) == id) return true;
    }
    return false;
}

#endif  // INCLUDE_CAN_LAYOUTS
