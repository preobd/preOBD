/*
 * can_status_json.h - Machine-readable CAN scan and bus status (#510)
 *
 * The contract the webapp and mobile app build their CAN UIs on:
 *   SCAN STATUS JSON   small, polled ~1 Hz during a scan
 *   SCAN RESULTS JSON  SCAN CAN's findings, fetched when `found` changes
 *   SCAN SUPPORTED JSON  SCAN PIDS's findings: supported PIDs per ECU (#511)
 *   BUS CAN JSON       live input/output/poll state + per-import age
 * Key names follow SYSTEM DUMP JSON (numeric bus index, 255 = none;
 * `baudrate`; `pin` + `pinLabel`; `sourceCanId`/`sourcePid`); config choices
 * are the UPPERCASE CLI tokens, machine states lowercase. PID names are not
 * repeated here: LIST PIDS JSON is the catalog.
 *
 * Pure: plain snapshot structs in, JsonObject/JsonArray out. No HAL, no
 * messaging, no globals, so the native tests include the .cpp directly. The
 * CLI glue (command_table.cpp / cmd_bus.cpp) gathers the snapshots.
 */

#ifndef CAN_STATUS_JSON_H
#define CAN_STATUS_JSON_H

#include <stdint.h>
#include <ArduinoJson.h>

// ---- SCAN STATUS JSON ------------------------------------------------------
enum CanScanJsonState : uint8_t {
    CAN_SCAN_JSON_IDLE, CAN_SCAN_JSON_LISTENING, CAN_SCAN_JSON_DONE,
    CAN_SCAN_JSON_QUERYING   // SCAN PIDS asking the ECUs (#511)
};

struct CanScanSnapshot {
    CanScanJsonState state;
    uint8_t  scanId;        // increments per SCAN CAN / SCAN PIDS start (0 = never scanned)
    uint16_t durationMs;    // 0 for SCAN PIDS: it ends when the ECUs have answered
    uint32_t remainingMs;   // 0 unless listening
    uint16_t found;         // SCAN CAN: results; SCAN PIDS: supported PIDs, all ECUs
    bool     passive;       // false for SCAN PIDS, which transmits
    uint8_t  ecus;          // SCAN PIDS: ECUs that answered (ignored when passive)
};

void canScanStatusToJson(const CanScanSnapshot& s, JsonObject out);

// ---- SCAN RESULTS JSON (one element) ----------------------------------------
struct CanScanEntrySnapshot {
    uint16_t canId;
    uint8_t  pid;           // OBD PID, or first data byte for other frames
    uint8_t  dataLength;
    uint32_t frames;
    uint32_t ageMs;
    const uint8_t* data;    // dataLength bytes
};

void canScanEntryToJson(const CanScanEntrySnapshot& e, JsonObject out);

// ---- SCAN SUPPORTED JSON (one element per answering ECU) -------------------
// `bits`: bit (0x80 >> (pid & 7)) of byte pid >> 3 (can_discovery.h layout).
// The bitmap PIDs 0x00/0x20/.../0xE0 are left out: they are not sensors.
void canScanSupportedToJson(uint16_t canId, const uint8_t bits[32], JsonObject out);

// ---- BUS CAN JSON ----------------------------------------------------------
// One entry per bus (#612 phase 2a): its settings, its state, who is attached
struct CanBusEntrySnapshot {
    uint8_t  mode;              // CanBusMode: 0 OFF, 1 NORMAL, 2 LISTEN
    uint32_t baudrate;
    uint8_t  state;             // CanBusState: 0 off, 1 idle, 2 up, 3 waiting, 4 pinsTaken
    bool     input;             // CAN input attached
    bool     obd;               // the OBD output attached
    bool     pinsFree;          // its pins are free to bring it up (BUS CAN <bus> ENABLE would not refuse)
    bool     layout;            // a layout output (PREOBD, HALTECH) attached; emitted with INCLUDE_CAN_LAYOUTS
};

#define CAN_JSON_MAX_FORMATS 8
struct CanBusSnapshot {
    // caps
    uint8_t  buses;
    uint8_t  maxScanResults;
    const char* formats[CAN_JSON_MAX_FORMATS];   // the output formats a CAN bus can carry in this image; nullptr ends it
    CanBusEntrySnapshot bus[3];
    // input
    uint8_t  inBus;             // 255 = none
    uint16_t pollMs;            // BUS CAN POLL: least time between polling rounds
    bool     inRunning;
    uint32_t framesRx;
    bool     haveFrame;         // false: lastFrameAgeMs is null
    uint32_t lastFrameAgeMs;
    bool     pollActive;
    bool     pollBackoff;
    uint8_t  missStreak;
    uint32_t requests;
    uint32_t answers;
    uint32_t txFail;
};

struct CanImportSnapshot {
    uint8_t  pin;
    const char* pinLabel;
    uint16_t sourceCanId;
    uint8_t  sourcePid;
    uint8_t  dataOffset;        // which value of a multi-sensor PID (#535)
    bool     polled;
    bool     haveFrame;         // false: ageMs is null
    uint32_t ageMs;
};

// Writes caps/buses/input; the caller appends one object per import to the
// returned "imports" array with canImportToJson().
JsonArray canBusStatusToJson(const CanBusSnapshot& s, JsonObject out);
void canImportToJson(const CanImportSnapshot& i, JsonObject out);

#endif // CAN_STATUS_JSON_H
