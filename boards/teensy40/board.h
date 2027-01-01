/*
 * boards/teensy40/board.h — Board definition for Teensy 4.0
 *
 * Hardware description + feature selection. Discrete WIRING lives in the
 * gitignored boards/teensy40/wiring.ini overlay, not here. `-include`d before
 * boards/resolve.h, which derives the INCLUDE_* flags src/ tests. See boards/README.md.
 *
 * vs Teensy 4.1: no built-in SD slot (SD logging is off unless you wire an
 * external card and set SD_PIN in the overlay — it's capable, just not built-in).
 * RAM budget 512 KB. EEPROM is only 1080 B, so the persistence cap is ~10 inputs.
 */
#pragma once
#define PREOBD_BOARD_DEFINED 1

// ===== CAPABILITY (board facts) =====
#define PROFILE_HAS_NATIVE_CAN 1     // integrated FlexCAN
// No HAS_BUILTIN_SD: the 4.0 has no built-in slot. SD logging stays off unless
// an external card is wired (set SD_PIN in wiring.ini → resolve.h enables it).

// Free, but a poor choice: a client offers it last, with the reason (SYSTEM PINS JSON, #817)
#define BOARD_CAUTION_PINS     { 13, "On-board LED" }

// ===== FEATURE CAPABILITY (what this board CAN do) =====
// Declared by presence: a board that can't simply omits the line. Never 0.
// boards/resolve.h turns each of these into the INCLUDE_* flag src/ tests.
// To reclaim a feature's flash/RAM on this board, comment its line out here —
// measured per-feature costs are in docs/development/FEATURE_COSTS.md. (For a one-off local
// build, put `-D INCLUDE_<X>=0` in your gitignored wiring.ini instead.)
#define SUPPORTS_CAN              1
#define SUPPORTS_REALDASH         1
#define SUPPORTS_SERIAL_OUTPUT    1
#define SUPPORTS_FRAMED_TRANSPORT 1    // nRF52840 coprocessor framed link + broadcasters
#define SUPPORTS_LCD              1
#define SUPPORTS_ALARMS           1    // control engine (Rules/Actions/Annunciator) — NOT the buzzer
#define SUPPORTS_BME280           1
#define SUPPORTS_RELAY_OUTPUT     1    // deprecated shim (→ control-engine Actions)
#define SUPPORTS_ELM327           1
#define SUPPORTS_CAN_LAYOUTS      1    // PREOBD output: fixed CAN frame layouts for gauges (#612)
#define SUPPORTS_TEST_MODE        1    // CLI test injection (optional trigger pin lives in the overlay)

// ===== SIZING =====
#define MAX_INPUTS              40
#define MAX_OUTPUTS             8     // outputs you add (OUTPUT ADD), one route bit each (#612)
#define MAX_PID_ENTRIES         64
#define MAX_PIN_REGISTRY        64
#define MAX_RELAYS              2
#define CAN_CACHE_SIZE          16
#define MAX_SCAN_RESULTS        32
// Framed nRF link: a console reply queues here instead of stalling loop()
// (#635). A SYSTEM DUMP JSON is ~10 KB with 6 inputs and grows with each;
// a reply bigger than this waits as before. Omit the line to drop the queue.
#define MUX_TX_QUEUE_BYTES      65536   // RAM2 (main.cpp): costs no RAM1/stack

// ===== CLI SIZES =====
#define CLI_CMD_BUFFER_SIZE     128   // one line: 127 chars + NUL, per console source (#624)
#define CLI_MAX_ARGS            16    // words per command line

// ===== JSON CAPABILITY =====
#define SUPPORTS_JSON_CONFIG        1
#define SUPPORTS_JSON_IMPORT_STREAM SUPPORTS_JSON_CONFIG
#define SUPPORTS_JSON_EXPORT        SUPPORTS_JSON_CONFIG
#define JSON_IMPORT_MAX_BYTES       16384

// WIRED (set in wiring.ini, derived by boards/resolve.h):
//   RGB_PIN_R/G/B → INCLUDE_LED   BUZZER_PIN (buzzer)   external SD_PIN → INCLUDE_SD_LOGGING
//   USER_BUTTON_PIN → INCLUDE_USER_BUTTON   TEST_MODE_PIN (trigger)
//   HOST_NRF_CTS_PIN + HOST_NRF_RTS_PIN (nRF software flow control)
