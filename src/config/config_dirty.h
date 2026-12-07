/*
 * config_dirty.h - "a reboot would lose changes" (#703)
 *
 * The status extension's CONFIG_DIRTY flag (ARCHITECTURE.md §4.3) and the
 * "Unsaved changes" line of SYSTEM STATUS. Dirty means the RAM config differs
 * from what the next boot would load: a CRC32 of the persisted form (the
 * SystemConfig block and the config-store records, exactly what SAVE writes)
 * against a baseline taken from RAM
 *   - at the end of setup(), after the boot load and its repairs,
 *   - after a SAVE whose write succeeded,
 *   - after a LOAD that applied both blocks.
 * Taking the baseline from RAM, not reading EEPROM back, is deliberate: the
 * load repairs what it reads (units, calibration types, dangling links), and a
 * reboot repairs it the same way, so those repairs must read clean. It also
 * keeps a failed STM32 flash write dirty (the baseline doesn't move) and costs
 * no EEPROM reads (slow on Teensy 4).
 *
 * Known limits, documented in §4.3: records are fingerprinted in slot order,
 * so CLEAR then re-SET an input, or deleting and re-adding a rule, can read
 * dirty with the config unchanged in substance; records beyond the store's
 * capacity (SAVE truncates and warns) aren't covered.
 *
 * Recomputed at most once per configGeneration (src/core/config_generation.h),
 * which every config mutation bumps BEFORE its handler runs. So configDirty()
 * must never be called from inside a mutating handler, only from the loop
 * (the status broadcaster) or a read-only command (SYSTEM STATUS, SYSTEM DUMP
 * JSON): a call between the bump and the mutation would cache the old answer.
 *
 * Off without the framed transport (nothing to report it to; mega2560 costs
 * nothing) and on ESP32 until #704: SAVE doesn't persist there, so the bit
 * would read clean after a save that wrote nothing.
 */

#ifndef CONFIG_DIRTY_H
#define CONFIG_DIRTY_H

#include <stdint.h>
#include <stddef.h>

#ifndef INCLUDE_CONFIG_DIRTY
#if INCLUDE_FRAMED_TRANSPORT && !defined(ESP32)
#define INCLUDE_CONFIG_DIRTY 1
#else
#define INCLUDE_CONFIG_DIRTY 0
#endif
#endif

// CRC32 (IEEE, reflected) continued over `n` bytes. Start from 0xFFFFFFFF;
// the caller finishes with ~crc.
uint32_t configCrc32(uint32_t crc, const void* data, size_t n);

// The two halves of the fingerprint, each over exactly what its save writes.
uint32_t systemConfigFingerprint(uint32_t crc);   // system_config.cpp
uint32_t inputStoreFingerprint(uint32_t crc);     // input_store.cpp

#if INCLUDE_CONFIG_DIRTY
void configDirtyAdoptBaseline();   // RAM now equals what the next boot loads
bool configDirty();                // a reboot would lose changes
#else
inline void configDirtyAdoptBaseline() {}
inline bool configDirty() { return false; }
#endif

#endif // CONFIG_DIRTY_H
