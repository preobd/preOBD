/*
 * can_layout_ids.h - The CAN IDs each layout format sends (#612 phases 3a, 4; #822)
 *
 * One source for the IDs: the layouts send on them (layout_*.cpp) and
 * admission refuses two enabled outputs on one bus that share one
 * (output_admission.cpp). Pure: no globals beyond the PROGMEM ID table.
 */

#ifndef CAN_LAYOUT_IDS_H
#define CAN_LAYOUT_IDS_H

#include <stdint.h>

// PREOBD owns CAN IDs [PREOBD_BASE_ID, PREOBD_BASE_ID + PREOBD_FRAMES): fixed, 11-bit
#define PREOBD_BASE_ID 0x500
#define PREOBD_FRAMES  9

// HALTECH (Haltech ECU Broadcast CAN Protocol v2.0): the frames preOBD can
// fill, in the order of HALTECH_FRAME_IDS (layout_haltech.cpp's frame index)
#define HALTECH_FRAMES 11
extern const uint32_t HALTECH_FRAME_IDS[HALTECH_FRAMES];   // PROGMEM

// MEGASQUIRT (CAN realtime data broadcasting format, 2016-02-17): the frames
// preOBD can fill, simplified then advanced (layout_megasquirt.cpp's frame index)
#define MEGASQUIRT_FRAMES 12
extern const uint32_t MEGASQUIRT_FRAME_IDS[MEGASQUIRT_FRAMES];   // PROGMEM

// MAXXECU (MaxxECU default CAN output protocol v1.3): the frames preOBD can
// fill (layout_maxxecu.cpp's frame index)
#define MAXXECU_FRAMES 9
extern const uint32_t MAXXECU_FRAME_IDS[MAXXECU_FRAMES];   // PROGMEM

// AEMNET (AEMnet, 2017-01-16): the ECU frames preOBD can fill. 29-bit IDs
// (CAN_LAYOUT_EXT_ID), all above 0x7FF, so none compares equal to an 11-bit one
#define AEMNET_FRAMES 6
extern const uint32_t AEMNET_FRAME_IDS[AEMNET_FRAMES];   // PROGMEM

// A layout format's frame count (0 for a format that isn't a layout) and frame f's ID
uint8_t  layoutFormatFrames(uint8_t format);
uint32_t layoutFormatFrameId(uint8_t format, uint8_t f);
// Does layout format `format` send on CAN ID `id`?
bool     layoutFormatOwnsCanId(uint8_t format, uint32_t id);

#endif // CAN_LAYOUT_IDS_H
