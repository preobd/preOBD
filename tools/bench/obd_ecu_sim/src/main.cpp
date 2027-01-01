/*
 * obd_ecu_sim - OBD-II Mode 01 ECU simulator on an MCP2515 (bench tool, #476)
 *
 * Answers Mode 01 requests on 0x7DF (functional) and 0x7E0 (physical) from
 * 0x7E8, like an engine ECU, with knobs for the cases preOBD's poller has to
 * survive: a slow ECU, an unsupported PID, a negative response, and an ECU
 * that goes silent. It counts every request it sees, so the request rate
 * (and "zero requests in LISTEN") is measured here, not inferred from
 * preOBD's side.
 *
 * Supported PIDs (values drift so updates are visible):
 *   0x0C RPM       800-3000 rpm   ((A*256+B)/4)
 *   0x05 Coolant   80-95 C        (A-40)
 *   0x0D Speed     0-100 km/h     (A)
 *   0x0F Intake    30 C           (A-40)   <- default "unsupported" PID
 *   0x0B MAP       101 kPa        (A)      <- fixed, checks kPa -> bar -> psi
 * #509 units (fixed values, J1979 formulas):
 *   0x10 MAF 12.34 g/s   0x1F run time = uptime s   0x21 dist MIL 42 km
 *   0x31 dist since clear 1500 km   0x4D time MIL 90 min   0x5E fuel 5.5 L/h
 *   0x66 MAF sensor A 20 g/s, B 25 g/s (A = support byte 03)
 *   0x67 ECT sensor 1 90 C, 2 95 C (A = support byte 03)   0xA6 odometer 123456.7 km
 * Multi-frame (#527): a First Frame, then the Consecutive Frames once the
 * tester's Flow Control (30 <BS> <STmin>) arrives on 0x7E0, STmin honoured.
 * No Flow Control within 75 ms (N_Bs) drops the answer, like a strict ECU;
 * stats show the worst Flow Control latency and how many were late:
 *   0x70 boost A 150 kPa abs (commanded 160), B 120 (commanded 130)
 *   0x78 EGT bank 1 sensors 1-4 650/660/670/680 C   0x79 bank 2 600/610/620 C,
 *   sensor 4 not fitted (support 07) but 630 C in its place: preOBD must not read it
 *   0x7F run time total 360000 s (100 h), idle 3600 s, PTO 1800 s
 * Every sensor of a multi-sensor PID differs, so SET CAN <pid> SENSOR <n>
 * reading the wrong offset shows up as a wrong value (#535).
 *   0x00/0x20/... supported-PID bitmaps of the above, minus the unsupported
 *   PID (#511); a bitmap block with nothing above it is treated like the
 *   unsupported PID (silence, or NRC with `n`).
 * Anything else is ignored, like a real ECU.
 *
 * With `e`, a second ECU (transmission, 0x7E9, physical 0x7E1) also answers:
 *   0x00 bitmap: 0x05 + continuation   0x20 bitmap: 0x21
 *   0x05 Trans temp 70 C, 0x21 distance 1234 km
 * It exercises SCAN PIDS's multi-ECU collection and block walk.
 *
 * Serial commands (115200, end with Enter):
 *   h            help
 *   d <ms>       answer delay (0 = immediate)
 *   u <hex>      PID to treat as unsupported (00 = none), e.g. "u 0F"
 *   n            toggle unsupported PID: silence <-> NRC 7F 01 31
 *   s            toggle silent (ECU off: no answers, still counts requests)
 *   l            toggle listen-only: the MCP2515 stops ACKing, like an
 *                unpowered ECU, and counts every retransmission of preOBD's
 *                unACKed request (#506). Also silent while on.
 *   e            toggle the second ECU (0x7E9)
 *   x            toggle a bad sequence number on multi-frame answers (the
 *                first Consecutive Frame goes out as 22, not 21): preOBD
 *                must drop the reply, not store a half-filled one (#527)
 *   r            print stats now
 *   z            zero counters
 *   q <hex>      act as a TESTER: send 02 01 <pid> to 0x7DF and print any
 *                0x7E8 answer for 200 ms (tests preOBD's own OBD responder).
 *                `q <mode> <pid>` sends another mode (`q 09 02`, `q 03 00`).
 *   p ...        the same, physically addressed to 0x7E0 (#528: preOBD sends
 *                negative responses only there; 0x7DF gets silence)
 *   b <mode>     a one-byte request (`01 <mode>`) to 0x7DF, as an ELM327
 *                sends for a bare `03`, or `01` with no PID (#528)
 *   m            toggle the frame monitor: every other frame prints as
 *                `<ID> <B0> .. <B7>` (hex, the ELM327 ATMA form; a 29-bit
 *                ID as 8 digits, so
 *                tools/bench/haltech_decode.py reads a capture as it is).
 *                115200 baud carries ~350 such lines/s: slow the sender down
 *                (OUTPUT <id> INTERVAL 200) while it is on, or lines drop
 *   k            print, then zero, the count of every other frame by ID
 *                since the last `k` and over how long (a sender's rate;
 *                the MCP2515's two receive buffers can drop frames of a fast
 *                burst while the loop is busy, so a count is a floor)
 * Build at 1 Mbit/s for a HALTECH output (#612 phase 4):
 *   PLATFORMIO_BUILD_FLAGS='-D CAN_BITRATE_KBPS=1000' pio run -t upload
 *                A multi-frame answer (First Frame 1x) gets Flow Control
 *                30 00 00 on 0x7E0, and its Consecutive Frames print too (#516).
 * Stats print every 5 s: requests per PID, overall rate, min/avg gap.
 */

#include <Arduino.h>
#include <SPI.h>
#include <mcp2515.h>

#ifndef MCP_CS_PIN
#define MCP_CS_PIN 10
#endif
#ifndef MCP_CRYSTAL_MHZ
#define MCP_CRYSTAL_MHZ 16
#endif
#ifndef CAN_BITRATE_KBPS
#define CAN_BITRATE_KBPS 500
#endif

static MCP2515 mcp(MCP_CS_PIN);

// ---- behaviour knobs ----
static uint16_t answerDelayMs = 0;
static uint8_t  unsupportedPid = 0x0F;
static bool     unsupportedSendsNrc = false;
static bool     silent = false;
static bool     listenOnly = false;
static bool     secondEcu = false;
static bool     badSequence = false;

// ---- one queued answer per ECU (delay is non-blocking) ----
static bool      replyQueued = false;
static uint32_t  replyDueMs;
static can_frame replyFrame;
static bool      reply2Queued = false;
static uint32_t  reply2DueMs;
static can_frame reply2Frame;

// ---- multi-frame answer (#527): the First Frame goes out as replyFrame,
// the rest after the tester's Flow Control ----
static uint8_t  mfMsg[16];        // 41 <pid> <data...>
static uint8_t  mfLen = 0;
static uint8_t  mfPos = 0;
static uint8_t  mfSeq = 1;
static uint8_t  mfStMinMs = 0;
static bool     mfFirstQueued = false;   // replyFrame is a First Frame
static bool     mfAwaitFc = false;
static bool     mfSending = false;
static uint32_t mfFcDeadlineMs = 0;
static uint32_t mfFirstSentMs = 0;
static uint16_t mfFcMaxMs = 0;    // worst First Frame -> Flow Control latency
static uint16_t mfFcLate = 0;     // answers dropped: no Flow Control within N_Bs
#define MF_N_BS_MS 75             // ISO 15765-4: tester's Flow Control within 75 ms
static uint32_t mfNextMs = 0;

// ---- stats ----
static const uint8_t TRACKED = 8;
static uint8_t  trackedPid[TRACKED];
static uint16_t trackedCount[TRACKED];
static uint8_t  trackedUsed = 0;
static uint16_t otherCount = 0;
static uint32_t totalRequests = 0;
static uint32_t answersSent = 0;
static uint32_t txErrors = 0;
static uint32_t windowStartMs = 0;
static uint32_t lastRequestMs = 0;
static uint32_t minGapMs = 0xFFFFFFFF;
static uint32_t gapSumMs = 0;
static uint32_t gapCount = 0;

// ---- tester mode (q <pid>) ----
static uint32_t queryUntilMs = 0;
static uint8_t  queryPid = 0;

static void zeroStats() {
    trackedUsed = 0;
    otherCount = 0;
    totalRequests = answersSent = txErrors = 0;
    minGapMs = 0xFFFFFFFF;
    gapSumMs = gapCount = 0;
    lastRequestMs = 0;
    mfFcMaxMs = 0;
    mfFcLate = 0;
    windowStartMs = millis();
}

static void countRequest(uint8_t pid, uint32_t now) {
    totalRequests++;
    if (lastRequestMs != 0) {
        uint32_t gap = now - lastRequestMs;
        if (gap < minGapMs) minGapMs = gap;
        gapSumMs += gap;
        gapCount++;
    }
    lastRequestMs = now;

    for (uint8_t i = 0; i < trackedUsed; i++) {
        if (trackedPid[i] == pid) { trackedCount[i]++; return; }
    }
    if (trackedUsed < TRACKED) {
        trackedPid[trackedUsed] = pid;
        trackedCount[trackedUsed] = 1;
        trackedUsed++;
    } else {
        otherCount++;
    }
}

// The frame monitor and per-ID counts (m, k): frames that aren't OBD traffic
static bool monitorOn = false;
#define FRAME_IDS 24
static uint32_t frameId[FRAME_IDS];   // CAN_EFF_FLAG kept: 29-bit
static uint32_t frameCount[FRAME_IDS];
static uint8_t  frameIdsN = 0;
static uint32_t frameSinceMs = 0;
static void countFrame(uint32_t id) {
    for (uint8_t i = 0; i < frameIdsN; i++) if (frameId[i] == id) { frameCount[i]++; return; }
    if (frameIdsN < FRAME_IDS) { frameId[frameIdsN] = id; frameCount[frameIdsN++] = 1; }
}
// 11-bit: as few digits as it needs (the ATMA form); 29-bit: 8 digits
static void printFrameId(uint32_t id) {
    const uint32_t v = id & CAN_EFF_MASK;
    if (id & CAN_EFF_FLAG) for (uint32_t t = 0x10000000UL; t > 1 && v < t; t >>= 4) Serial.print('0');
    Serial.print(v, HEX);
}
static void printFrameCounts() {
    const uint32_t ms = millis() - frameSinceMs;
    Serial.print(F("[count] "));
    Serial.print(ms);
    Serial.print(F(" ms:"));
    for (uint8_t i = 0; i < frameIdsN; i++) {
        Serial.print(' ');
        printFrameId(frameId[i]);
        Serial.print('=');
        Serial.print(frameCount[i]);
    }
    Serial.println();
    frameIdsN = 0;
    frameSinceMs = millis();
}

static void printHex2(uint8_t v) {
    if (v < 0x10) Serial.print('0');
    Serial.print(v, HEX);
}

static void printStats() {
    uint32_t elapsed = millis() - windowStartMs;
    Serial.print(F("[stats] "));
    Serial.print(elapsed / 1000.0, 1);
    Serial.print(F(" s  req="));
    Serial.print(totalRequests);
    Serial.print(F(" ("));
    Serial.print(elapsed ? totalRequests * 1000.0 / elapsed : 0.0, 1);
    Serial.print(F("/s)  ans="));
    Serial.print(answersSent);
    Serial.print(F("  txErr="));
    Serial.print(txErrors);
    Serial.print(F("  gap min/avg="));
    if (gapCount) {
        Serial.print(minGapMs);
        Serial.print('/');
        Serial.print(gapSumMs / gapCount);
        Serial.print(F(" ms"));
    } else {
        Serial.print(F("-"));
    }
    Serial.print(F("  per PID:"));
    for (uint8_t i = 0; i < trackedUsed; i++) {
        Serial.print(F(" 0x"));
        printHex2(trackedPid[i]);
        Serial.print('=');
        Serial.print(trackedCount[i]);
    }
    if (otherCount) {
        Serial.print(F(" other="));
        Serial.print(otherCount);
    }
    Serial.print(F("  FC max="));
    Serial.print(mfFcMaxMs);
    Serial.print(F(" ms late="));
    Serial.print(mfFcLate);
    Serial.println();
}

static void printSettings() {
    Serial.print(F("[cfg] delay="));
    Serial.print(answerDelayMs);
    Serial.print(F(" ms  unsupported=0x"));
    printHex2(unsupportedPid);
    Serial.print(unsupportedSendsNrc ? F(" (NRC)") : F(" (silent)"));
    Serial.print(F("  ecu="));
    Serial.print(listenOnly ? F("LISTEN-ONLY (no ACK)") : silent ? F("SILENT") : F("answering"));
    Serial.print(secondEcu ? F("  ecu2=0x7E9 on") : F("  ecu2=off"));
    Serial.println(badSequence ? F("  multi-frame=BAD SEQUENCE") : F(""));
}

static void printHelp() {
    Serial.println(F("h help | d <ms> answer delay | u <hex> unsupported PID (00=none)"));
    Serial.println(F("n toggle unsupported: silence/NRC | s toggle ECU silent | e toggle 2nd ECU 0x7E9"));
    Serial.println(F("l toggle listen-only (no ACK: unpowered ECU) | x toggle bad multi-frame sequence | r stats | z zero"));
    Serial.println(F("q [<mode>] <pid> tester request to 0x7DF, print 0x7E8 answers | p ... same to 0x7E0"));
    Serial.println(F("m toggle frame monitor (other IDs, ATMA form) | k print+zero per-ID counts of other frames"));
    printSettings();
}

// A Mode 01 answer longer than one frame (#527): fill mfMsg and put its
// First Frame in `f`. One at a time, like a busy ECU.
static bool buildMultiFrameAnswer(uint8_t pid, can_frame& f) {
    if (mfFirstQueued || mfAwaitFc || mfSending) return false;
    memset(mfMsg, 0, sizeof(mfMsg));
    mfMsg[0] = 0x41;
    mfMsg[1] = pid;
    switch (pid) {
        case 0x70: {            // A = support; commanded/actual A at B-C/D-E, B at F-G/H-I, (256x+y)/32 kPa abs
            const uint16_t kpa[4] = {160, 150, 130, 120};
            mfMsg[2] = 0x0F;
            for (uint8_t i = 0; i < 4; i++) {
                uint16_t raw = kpa[i] * 32;
                mfMsg[3 + 2 * i] = raw >> 8; mfMsg[4 + 2 * i] = raw & 0xFF;
            }
            mfLen = 12;         // A..J
            break;
        }
        case 0x78:              // A = support (sensors 1-4), B-C ... H-I (256x+y)/10-40
        case 0x79: {
            mfMsg[2] = pid == 0x78 ? 0x0F : 0x07;
            for (uint8_t i = 0; i < 4; i++) {
                uint16_t raw = (uint16_t)(((pid == 0x78 ? 650 : 600) + 10 * i + 40) * 10);
                mfMsg[3 + 2 * i] = raw >> 8; mfMsg[4 + 2 * i] = raw & 0xFF;
            }
            mfLen = 11;         // A..I
            break;
        }
        case 0x7F: {            // A = support (total, idle, PTO), B-E total s, F-I idle s, J-M PTO s
            const uint32_t t[3] = {360000, 3600, 1800};
            mfMsg[2] = 0x07;
            for (uint8_t i = 0; i < 3; i++) {
                mfMsg[3 + 4 * i] = t[i] >> 24; mfMsg[4 + 4 * i] = t[i] >> 16;
                mfMsg[5 + 4 * i] = t[i] >> 8;  mfMsg[6 + 4 * i] = t[i];
            }
            mfLen = 15;         // A..M
            break;
        }
        default:
            return false;
    }
    f.data[0] = 0x10;           // First Frame, length < 256
    f.data[1] = mfLen;
    memcpy(&f.data[2], mfMsg, 6);
    mfPos = 6;
    mfSeq = 1;
    mfFirstQueued = true;
    return true;
}

// Fill `f` with the Mode 01 answer for `pid`; false if this ECU ignores it.
static bool buildAnswer(uint8_t pid, can_frame& f, uint32_t now) {
    memset(&f, 0, sizeof(f));
    f.can_id = 0x7E8;
    f.can_dlc = 8;

    if (pid == unsupportedPid && pid != 0x00) {
        if (!unsupportedSendsNrc) return false;
        f.data[0] = 0x03;       // NRC: 7F <service> <code>
        f.data[1] = 0x7F;
        f.data[2] = 0x01;
        f.data[3] = 0x31;       // requestOutOfRange
        return true;
    }

    static const uint8_t answered[] = {0x05, 0x0B, 0x0C, 0x0D, 0x0F, 0x10, 0x1F, 0x21,
                                       0x31, 0x4D, 0x5E, 0x66, 0x67, 0x70, 0x78, 0x79,
                                       0x7F, 0xA6};
    if ((pid & 0x1F) == 0) {    // supported-PID bitmap for (pid, pid+0x20]
        bool any = false, more = false;
        uint8_t bits[4] = {0, 0, 0, 0};
        for (uint8_t p : answered) {
            if (p == unsupportedPid || p <= pid) continue;
            any = true;
            if (p > pid + 0x20) { more = true; continue; }
            uint8_t i = p - pid - 1;
            bits[i / 8] |= (uint8_t)(0x80 >> (i % 8));
        }
        if (!any) {             // nothing above this block: as unsupported
            if (!unsupportedSendsNrc) return false;
            f.data[0] = 0x03;
            f.data[1] = 0x7F;
            f.data[2] = 0x01;
            f.data[3] = 0x31;
            return true;
        }
        if (more) bits[3] |= 0x01;   // PID pid+0x20 is the next bitmap
        f.data[0] = 0x06;
        f.data[1] = 0x41;
        f.data[2] = pid;
        memcpy(&f.data[3], bits, 4);
        return true;
    }

    // Slow triangle wave, 0..1000 over 20 s, so values visibly move
    uint32_t phase = (now / 20) % 2000;
    uint16_t tri = phase < 1000 ? phase : 2000 - phase;

    f.data[1] = 0x41;
    f.data[2] = pid;
    switch (pid) {
        case 0x0C: {            // RPM 800..3000
            uint16_t raw = (uint16_t)((800 + tri * 22 / 10) * 4);
            f.data[0] = 0x04;
            f.data[3] = raw >> 8;
            f.data[4] = raw & 0xFF;
            return true;
        }
        case 0x05:              // Coolant 80..95 C
            f.data[0] = 0x03;
            f.data[3] = (uint8_t)(80 + tri * 15 / 1000 + 40);
            return true;
        case 0x0D:              // Speed 0..100 km/h
            f.data[0] = 0x03;
            f.data[3] = (uint8_t)(tri / 10);
            return true;
        case 0x0B:              // MAP 101 kPa (14.65 psi)
            f.data[0] = 0x03;
            f.data[3] = 101;
            return true;
        case 0x0F:              // Intake 30 C
            f.data[0] = 0x03;
            f.data[3] = 30 + 40;
            return true;
        case 0x10:              // MAF 12.34 g/s: (256A+B)/100
            f.data[0] = 0x04; f.data[3] = 1234 >> 8; f.data[4] = 1234 & 0xFF;
            return true;
        case 0x1F: {            // run time since start: uptime, s
            uint16_t t = (uint16_t)(now / 1000);
            f.data[0] = 0x04; f.data[3] = t >> 8; f.data[4] = t & 0xFF;
            return true;
        }
        case 0x21:              // distance with MIL on: 42 km
            f.data[0] = 0x04; f.data[4] = 42;
            return true;
        case 0x31:              // distance since codes cleared: 1500 km
            f.data[0] = 0x04; f.data[3] = 1500 >> 8; f.data[4] = 1500 & 0xFF;
            return true;
        case 0x4D:              // time run with MIL on: 90 min
            f.data[0] = 0x04; f.data[4] = 90;
            return true;
        case 0x5E:              // fuel rate 5.5 L/h: (256A+B)/20
            f.data[0] = 0x04; f.data[4] = 110;
            return true;
        case 0x66:              // MAF: A = support (A, B), sensor A 20 g/s = 640/32, B 25 g/s = 800/32
            f.data[0] = 0x07; f.data[3] = 0x03; f.data[4] = 640 >> 8; f.data[5] = 640 & 0xFF;
            f.data[6] = 800 >> 8; f.data[7] = 800 & 0xFF;
            return true;
        case 0x67:              // ECT: A = support (1, 2), B = 90 + 40, C = 95 + 40
            f.data[0] = 0x05; f.data[3] = 0x03; f.data[4] = 130; f.data[5] = 135;
            return true;
        case 0xA6: {            // odometer 123456.7 km: 32-bit / 10
            uint32_t o = 1234567;
            f.data[0] = 0x06; f.data[3] = o >> 24; f.data[4] = o >> 16; f.data[5] = o >> 8; f.data[6] = o;
            return true;
        }
        default:
            return buildMultiFrameAnswer(pid, f);
    }
}

// The second ECU's answer (0x7E9); false if it ignores `pid`.
static bool buildAnswer2(uint8_t pid, can_frame& f) {
    memset(&f, 0, sizeof(f));
    f.can_id = 0x7E9;
    f.can_dlc = 8;
    f.data[1] = 0x41;
    f.data[2] = pid;
    switch (pid) {
        case 0x00:              // 0x05 + continuation (0x20)
            f.data[0] = 0x06;
            f.data[3] = 0x08;
            f.data[6] = 0x01;
            return true;
        case 0x20:              // 0x21
            f.data[0] = 0x06;
            f.data[3] = 0x80;
            return true;
        case 0x05:              // Trans temp 70 C
            f.data[0] = 0x03;
            f.data[3] = 70 + 40;
            return true;
        case 0x21:              // Distance with MIL on: 1234 km
            f.data[0] = 0x04;
            f.data[3] = 1234 >> 8;
            f.data[4] = 1234 & 0xFF;
            return true;
        default:
            return false;
    }
}

static void handleSerial() {
    static char line[24];
    static uint8_t len = 0;
    while (Serial.available()) {
        char c = Serial.read();
        if (c != '\n' && c != '\r') {
            if (len < sizeof(line) - 1) line[len++] = c;
            continue;
        }
        if (len == 0) continue;
        line[len] = '\0';
        len = 0;

        const char* arg = line + 1;
        while (*arg == ' ') arg++;
        switch (line[0]) {
            case 'h': printHelp(); break;
            case 'm': monitorOn = !monitorOn; Serial.println(monitorOn ? F("[monitor] on") : F("[monitor] off")); break;
            case 'k': printFrameCounts(); break;
            case 'd': answerDelayMs = (uint16_t)atoi(arg); printSettings(); break;
            case 'u': unsupportedPid = (uint8_t)strtoul(arg, nullptr, 16); printSettings(); break;
            case 'n': unsupportedSendsNrc = !unsupportedSendsNrc; printSettings(); break;
            case 's': silent = !silent; replyQueued = false; reply2Queued = false;
                      mfFirstQueued = mfAwaitFc = mfSending = false; printSettings(); break;
            case 'l':
                listenOnly = !listenOnly;
                replyQueued = false; reply2Queued = false;
                if ((listenOnly ? mcp.setListenOnlyMode() : mcp.setNormalMode()) != MCP2515::ERROR_OK) {
                    Serial.println(F("[cfg] MODE CHANGE FAILED"));
                }
                printSettings();
                break;
            case 'e': secondEcu = !secondEcu; reply2Queued = false; printSettings(); break;
            case 'x': badSequence = !badSequence; printSettings(); break;
            case 'r': printStats(); break;
            case 'z': zeroStats(); Serial.println(F("[stats] zeroed")); break;
            case 'b': {
                can_frame q;
                memset(&q, 0, sizeof(q));
                q.can_id = 0x7DF;
                q.can_dlc = 8;
                q.data[0] = 0x01;
                q.data[1] = (uint8_t)strtoul(arg, nullptr, 16);
                queryPid = 0;
                bool ok = mcp.sendMessage(&q) == MCP2515::ERROR_OK;
                queryUntilMs = millis() + 200;
                Serial.print(F("[query] 0x7DF 01 "));
                printHex2(q.data[1]);
                Serial.println(ok ? F(" sent") : F(" SEND FAILED"));
                break;
            }
            case 'q':
            case 'p': {
                can_frame q;
                memset(&q, 0, sizeof(q));
                q.can_id = (line[0] == 'p') ? 0x7E0 : 0x7DF;
                q.can_dlc = 8;
                q.data[0] = 0x02;
                char* rest = nullptr;
                uint8_t a = (uint8_t)strtoul(arg, &rest, 16);
                char* rest2 = nullptr;
                uint8_t b = (uint8_t)strtoul(rest, &rest2, 16);
                bool twoArgs = rest2 != rest;           // `<mode> <pid>`
                q.data[1] = twoArgs ? a : 0x01;
                queryPid = twoArgs ? b : a;
                q.data[2] = queryPid;
                bool ok = mcp.sendMessage(&q) == MCP2515::ERROR_OK;
                queryUntilMs = millis() + 200;
                Serial.print(line[0] == 'p' ? F("[query] 0x7E0 02 ") : F("[query] 0x7DF 02 "));
                printHex2(q.data[1]);
                Serial.print(' ');
                printHex2(queryPid);
                Serial.println(ok ? F(" sent") : F(" SEND FAILED"));
                break;
            }
            default:  Serial.println(F("? (h for help)")); break;
        }
    }
}

void setup() {
    Serial.begin(115200);
    SPI.begin();

    CAN_SPEED speed = CAN_BITRATE_KBPS == 250 ? CAN_250KBPS
                    : CAN_BITRATE_KBPS == 125 ? CAN_125KBPS
                    : CAN_BITRATE_KBPS == 1000 ? CAN_1000KBPS
                    : CAN_500KBPS;
    CAN_CLOCK clock = MCP_CRYSTAL_MHZ == 8 ? MCP_8MHZ : MCP_16MHZ;

    mcp.reset();
    bool ok = mcp.setBitrate(speed, clock) == MCP2515::ERROR_OK &&
              mcp.setNormalMode() == MCP2515::ERROR_OK;

    Serial.println(F("obd_ecu_sim: OBD-II ECU on 0x7E8 (requests on 0x7DF/0x7E0)"));
    Serial.print(F("MCP2515 CS="));
    Serial.print(MCP_CS_PIN);
    Serial.print(F(" crystal="));
    Serial.print(MCP_CRYSTAL_MHZ);
    Serial.print(F(" MHz bitrate="));
    Serial.print(CAN_BITRATE_KBPS);
    Serial.println(ok ? F(" kbps: OK") : F(" kbps: INIT FAILED (check CS / crystal / wiring)"));
    printHelp();
    zeroStats();
}

void loop() {
    uint32_t now = millis();
    handleSerial();

    can_frame rx;
    while (mcp.readMessage(&rx) == MCP2515::ERROR_OK) {
        const bool ext = (rx.can_id & CAN_EFF_FLAG) != 0;   // never OBD traffic here: monitor and counts only
        uint32_t id = ext ? (rx.can_id & (CAN_EFF_MASK | CAN_EFF_FLAG)) : (rx.can_id & CAN_SFF_MASK);
        if (queryUntilMs && id >= 0x7E8 && id <= 0x7EF) {
            Serial.print(F("[query] answer 0x"));
            Serial.print(id, HEX);
            Serial.print(':');
            for (uint8_t i = 0; i < rx.can_dlc; i++) { Serial.print(' '); printHex2(rx.data[i]); }
            Serial.println();
            if ((rx.data[0] & 0xF0) == 0x10) {   // First Frame: allow the rest, no gap
                can_frame fc;
                memset(&fc, 0, sizeof(fc));
                fc.can_id = 0x7E0;
                fc.can_dlc = 8;
                fc.data[0] = 0x30;
                bool ok = mcp.sendMessage(&fc) == MCP2515::ERROR_OK;
                Serial.println(ok ? F("[query] flow control 30 00 00 sent") : F("[query] FLOW CONTROL SEND FAILED"));
            }
            continue;
        }
        if (id != 0x7DF && id != 0x7E0 && id != 0x7E1) {
            countFrame(id);
            if (monitorOn) {
                printFrameId(id);
                for (uint8_t i = 0; i < rx.can_dlc; i++) { Serial.print(' '); printHex2(rx.data[i]); }
                Serial.println();
            }
            continue;
        }
        // The tester's Flow Control for our First Frame (#527)
        if (id == 0x7E0 && mfAwaitFc && rx.can_dlc >= 3 && (rx.data[0] & 0xF0) == 0x30) {
            if (rx.data[0] != 0x30) {   // 31 wait / 32 overflow: give up
                mfAwaitFc = false;
                Serial.println(F("[mf] flow control wait/overflow: answer dropped"));
                continue;
            }
            mfAwaitFc = false;
            mfSending = true;
            if (now - mfFirstSentMs > mfFcMaxMs) mfFcMaxMs = (uint16_t)(now - mfFirstSentMs);
            mfStMinMs = rx.data[2] <= 0x7F ? rx.data[2] : 1;
            mfNextMs = now;
            Serial.print(F("[mf] flow control STmin "));
            Serial.print(rx.data[2]);
            Serial.println(F(": sending the rest"));
            continue;
        }
        // ISO-TP single frame: 02 01 <pid>
        if (rx.can_dlc < 3 || rx.data[0] != 0x02 || rx.data[1] != 0x01) continue;

        uint8_t pid = rx.data[2];
        countRequest(pid, now);
        if (silent || listenOnly) continue;

        // Engine: functional or 0x7E0. One answer in flight, like a busy ECU.
        if (id != 0x7E1 && !replyQueued && buildAnswer(pid, replyFrame, now)) {
            replyQueued = true;
            replyDueMs = now + answerDelayMs;
        }
        // Transmission: functional or 0x7E1, answering alongside the engine
        if (secondEcu && id != 0x7E0 && !reply2Queued && buildAnswer2(pid, reply2Frame)) {
            reply2Queued = true;
            reply2DueMs = now + answerDelayMs;
        }
    }

    if (replyQueued && (int32_t)(now - replyDueMs) >= 0) {
        replyQueued = false;
        bool ok = mcp.sendMessage(&replyFrame) == MCP2515::ERROR_OK;
        if (ok) answersSent++;
        else txErrors++;
        if (mfFirstQueued) {    // a First Frame: the rest waits for Flow Control
            mfFirstQueued = false;
            mfAwaitFc = ok;
            mfFirstSentMs = now;
            mfFcDeadlineMs = now + MF_N_BS_MS;
        }
    }
    if (mfAwaitFc && (int32_t)(now - mfFcDeadlineMs) >= 0) {
        mfAwaitFc = false;
        Serial.print(F("[mf] 0x"));
        printHex2(mfMsg[1]);
        Serial.println(F(": no flow control within 75 ms (N_Bs), answer dropped"));
        mfFcLate++;
    }
    if (mfSending && (int32_t)(now - mfNextMs) >= 0) {
        can_frame cf;
        memset(&cf, 0, sizeof(cf));
        cf.can_id = 0x7E8;
        cf.can_dlc = 8;
        uint8_t seq = (badSequence && mfSeq == 1) ? 2 : mfSeq;
        cf.data[0] = 0x20 | (seq & 0x0F);
        for (uint8_t i = 0; i < 7 && mfPos < mfLen; i++) cf.data[1 + i] = mfMsg[mfPos++];
        if (mcp.sendMessage(&cf) != MCP2515::ERROR_OK) txErrors++;
        mfSeq = (mfSeq + 1) & 0x0F;
        mfNextMs = now + mfStMinMs;
        if (mfPos >= mfLen) {
            mfSending = false;
            Serial.print(F("[mf] 0x"));
            printHex2(mfMsg[1]);
            Serial.println(badSequence ? F(" sent (bad sequence)") : F(" sent"));
        }
    }
    if (reply2Queued && (int32_t)(now - reply2DueMs) >= 0) {
        reply2Queued = false;
        if (mcp.sendMessage(&reply2Frame) == MCP2515::ERROR_OK) answersSent++;
        else txErrors++;
    }

    if (queryUntilMs && (int32_t)(now - queryUntilMs) >= 0) {
        queryUntilMs = 0;
        Serial.println(F("[query] window closed"));
    }

    static uint32_t lastStatsMs = 0;
    if (now - lastStatsMs >= 5000) {
        lastStatsMs = now;
        printStats();
    }
}
