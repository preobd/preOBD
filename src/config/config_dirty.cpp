/*
 * config_dirty.cpp - see config_dirty.h
 */

#include "config_dirty.h"
#include "../core/config_generation.h"
#include <Arduino.h>

#ifndef FLASHMEM   // Teensy-only attribute: cold code in flash, not RAM1
#define FLASHMEM
#endif

// Bitwise, no table: it runs once per config change over a few KB, and a
// 1 KB table would cost RAM1 on Teensy 4 and the near PROGMEM on mega2560.
FLASHMEM uint32_t configCrc32(uint32_t crc, const void* data, size_t n) {
    const uint8_t* p = (const uint8_t*)data;
    while (n--) {
        crc ^= *p++;
        for (uint8_t k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

#if INCLUDE_CONFIG_DIRTY

static uint32_t s_baseline     = 0;
static bool     s_haveBaseline = false;
static bool     s_cacheValid   = false;   // generation 0 is a real value at boot
static uint16_t s_cacheGen     = 0;
static bool     s_cacheDirty   = false;

static FLASHMEM uint32_t fingerprint() {
    uint32_t crc = 0xFFFFFFFFu;
    crc = systemConfigFingerprint(crc);
    crc = inputStoreFingerprint(crc);
    return ~crc;
}

FLASHMEM void configDirtyAdoptBaseline() {
    s_baseline     = fingerprint();
    s_haveBaseline = true;
    s_cacheGen     = configGeneration();
    s_cacheValid   = true;
    s_cacheDirty   = false;
}

bool configDirty() {
    if (!s_haveBaseline) return false;   // before the end of setup()
    const uint16_t gen = configGeneration();
    if (!s_cacheValid || gen != s_cacheGen) {
        s_cacheDirty = fingerprint() != s_baseline;
        s_cacheGen   = gen;
        s_cacheValid = true;
    }
    return s_cacheDirty;
}

#endif // INCLUDE_CONFIG_DIRTY
