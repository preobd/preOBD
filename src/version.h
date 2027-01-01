/*
 * version.h - Firmware version constants
 * Single source of truth for all version-related constants
 *
 * Three-layer versioning model:
 *   1. API/Feature Version (FW_MAJOR.FW_MINOR.FW_PATCH) - user-visible, changes rarely
 *   2. Build Number (FW_BUILD_NUMBER) - monotonic integer for OTA comparison
 *   3. Commit ID (FW_GIT_HASH) - for debugging
 */

#ifndef VERSION_H
#define VERSION_H

#include <stdint.h>

// =============================================================================
// API / Feature Version (user-visible, changes rarely)
// =============================================================================
#define FW_MAJOR  0
#define FW_MINOR  20
#define FW_PATCH  0

// Prerelease tag: "alpha", "beta", "rc1", or "" for release
#define FW_PRERELEASE "beta"

// =============================================================================
// Build Number (monotonic integer for OTA comparison)
// Injected at build time by version_inject.py; defaults to 0 for fallback
// =============================================================================
#ifndef FW_BUILD_NUMBER
#define FW_BUILD_NUMBER 0
#endif

// =============================================================================
// Git Commit Hash (for debugging)
// Injected at build time by version_inject.py; defaults to "unknown"
// =============================================================================
#ifndef FW_GIT_HASH
#define FW_GIT_HASH "unknown"
#endif

// =============================================================================
// PlatformIO environment name (e.g. "teensy41", "feather_f405_ota")
// Injected at build time by version_inject.py; defaults to "unknown". Shared by
// the status frame's deviceName (cut to 15 characters) and SYSTEM DUMP JSON's
// firmware.env (in full).
// =============================================================================
#ifndef FW_BUILD_ENV
#ifdef PIO_BUILD_ENV
#define FW_BUILD_ENV PIO_BUILD_ENV
#else
#define FW_BUILD_ENV "unknown"
#endif
#endif

// =============================================================================
// EEPROM configuration version
// Increment when Input struct layout changes (forces reconfiguration)
// Version 2: Changed from storing enum indices to storing name hashes (Phase 5)
// Version 3: Added per-input output routing mask (outputMask)
// Version 4: Added per-input divider_ratio for hardware voltage dividers
// Version 5: CalibrationOverride uses typedefs directly; AVR union size corrected 18→16 bytes
// Version 6: consolidated unreleased-dev break (public is on v5, so all breaks
//            since collapse onto public+1 rather than ratcheting per change):
//            - shared config-store arena packs inputs + Rule/Action tables in
//              one front-growing region; Rule/Action moved OUT of SystemConfig (#296)
//            - Action record gained a char name[16] operator label (§11.8)
//            - RuleSeverity reordered to insert INFO=1 below WARNING (#308)
//            Clean reset from v5.
// =============================================================================
// v7: Rule grows warnLo/warnHi (#425)
// v8: input routes are by output id only; the phase 1 upgrade of older
//     records is gone (#612 phase 2a). Clean reset from v7.
#define EEPROM_VERSION 8

// =============================================================================
// Helper functions (defined in version.cpp)
// =============================================================================

// Returns the build number for OTA version comparison
uint32_t firmwareVersion();

// Returns human-readable version string, e.g., "0.6.3-beta (b147 @a1b2c3d)"
const char* firmwareVersionString();

#endif
