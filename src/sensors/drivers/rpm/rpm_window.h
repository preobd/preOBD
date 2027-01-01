/*
 * rpm_window.h - engine speed averaged over two crank turns (#733)
 *
 * Pure helper, no Arduino dependencies, so the native test env can include it.
 *
 * An engine speeds up on every firing stroke and slows down between them, and
 * no two cylinders fire quite alike. The time between two pulses therefore
 * depends on where in the cycle it falls, and a read every 50 ms picks a new
 * place each time: the idle reading jumps although the engine doesn't. The
 * whole pattern repeats every two turns on a 4-stroke, whatever the number of
 * cylinders, so speed is measured over the last two whole turns.
 *
 * The ISR counts pulses in blocks and keeps the time of each. Two turns are two
 * one-turn blocks, or one two-turn block for ignition sparks when one turn
 * isn't a whole number of them (3 or 5 cylinders). Until the first block is
 * complete the reading uses the pulses so far, so it appears at the second
 * pulse, as the engine cranks.
 *
 * A pulse gap over three times the average means the engine is stopping (or
 * the signal is): the old turns are dropped and the reading falls with the gap
 * instead of standing still until the timeout. One missed pulse only doubles
 * the gap. While the gap grows the reading stops at min_rpm; the timeout is
 * what says 0.
 *
 * Holdoff (#816): an ignition coil's terminal rings after each spark, so pulses
 * within about a third of the current spark gap (5/16) are ignored, never less
 * than half the shortest gap max_rpm allows. The gap is the longer of the last
 * two, so if ringing does get counted once, the rest of that gap still sets a
 * long enough holdoff for the next spark. RPM_HOLD_MAX_US caps it, or a gap
 * left by a stall would swallow the first sparks of a restart. Ringing longer
 * than the holdoff is counted. W-phase pulses don't ring: a fixed debounce.
 */

#ifndef RPM_WINDOW_H
#define RPM_WINDOW_H

#include <math.h>
#include <stdint.h>

// Debounce: ignore pulses closer than this to the last accepted one.
#define RPM_DEBOUNCE_US 100UL
#define RPM_NO_GAP_LIMIT 0xFFFFFFFFUL
#define RPM_HOLD_MAX_US 10000UL

// What a calibration asks of the window; a change of it starts a new one.
struct RpmShape {
    uint16_t pulses;        // pulses in a block
    uint8_t blocks;         // blocks in two crank turns: 1 or 2
    uint32_t holdMin;       // ignore pulses this close to the last (µs)
    uint32_t holdMax;       // over holdMin: follows the pulse gap, up to this
};

struct RpmWindow {
    uint32_t lastEdge;      // micros() of the last accepted pulse
    uint32_t blockStart;    // pulse that began the block being counted
    uint32_t blockUs[2];    // the last whole blocks, newest first
    uint32_t gapLimit;      // a longer gap drops the old blocks
    uint32_t holdoff;       // ignore pulses this close to lastEdge
    uint32_t lastGap;       // the last accepted gap, 0 after a reset
    RpmShape shape;
    uint16_t count;         // pulses since blockStart
    uint8_t held;           // whole blocks held: 0 to shape.blocks
    bool running;           // lastEdge is a pulse, not the last reset
};

// No pulse yet: the timeout counts from `now`, and until it runs out the
// reading stays what it was (unknown at boot, not 0: failsafe relays wait for
// a first real reading).
static inline void rpmWindowReset(RpmWindow& w, const RpmShape& shape, uint32_t now) {
    w.lastEdge = w.blockStart = now;
    w.blockUs[0] = w.blockUs[1] = 0;
    w.gapLimit = RPM_NO_GAP_LIMIT;
    w.count = 0;
    w.shape = shape;
    w.holdoff = shape.holdMax;  // the speed is unknown: assume a slow engine
    w.lastGap = 0;
    w.held = 0;
    w.running = false;
}

static inline void rpmWindowStart(RpmWindow& w, uint32_t now) {
    w.lastEdge = w.blockStart = now;
    w.gapLimit = RPM_NO_GAP_LIMIT;
    w.count = 0;
    w.held = 0;
    w.running = true;
}

// Called from the ISR on every rising edge: integer work only.
static inline void rpmWindowEdge(RpmWindow& w, uint32_t now) {
    if (!w.running) {
        rpmWindowStart(w, now);
        return;
    }
    uint32_t interval = now - w.lastEdge;
    if (interval <= w.holdoff) return;
    if (w.shape.holdMax > w.shape.holdMin) {
        uint32_t gap = interval > w.lastGap ? interval : w.lastGap;
        uint32_t hold = (gap >> 2) + (gap >> 4);
        w.holdoff = hold < w.shape.holdMin   ? w.shape.holdMin
                    : hold > w.shape.holdMax ? w.shape.holdMax
                                             : hold;
        w.lastGap = interval;
    }
    if (interval > w.gapLimit) {
        rpmWindowStart(w, now);
        return;
    }
    w.lastEdge = now;
    if (++w.count >= w.shape.pulses) {
        w.blockUs[1] = w.blockUs[0];
        w.blockUs[0] = now - w.blockStart;
        w.blockStart = now;
        w.count = 0;
        if (w.held < w.shape.blocks) w.held++;
    }
}

// Whole pulses in one crank turn, for a calibration of `factor` pulses.
static inline uint16_t rpmPulsesPerTurn(float factor) {
    if (!(factor >= 1.0f)) return 1;  // also a NaN or unset calibration
    if (factor >= 65535.0f) return 65535;
    return (uint16_t)(factor + 0.5f);
}

// W-phase: two one-turn blocks.
static inline RpmShape rpmTurnShape(float factor) {
    return {rpmPulsesPerTurn(factor), 2, RPM_DEBOUNCE_US, RPM_DEBOUNCE_US};
}

// Ignition: `sparks` in two crank turns (the cylinder count, for one coil).
static inline RpmShape rpmSparkShape(uint8_t sparks, uint16_t maxRpm) {
    const uint8_t blocks = (sparks & 1) || sparks == 0 ? 1 : 2;
    uint32_t hold = 60000000UL / ((uint32_t)(sparks ? sparks : 1) * (maxRpm ? maxRpm : 1));
    if (hold < RPM_DEBOUNCE_US) hold = RPM_DEBOUNCE_US;
    if (hold > RPM_HOLD_MAX_US) hold = RPM_HOLD_MAX_US;
    return {(uint16_t)(sparks ? sparks / blocks : 1), blocks, hold, RPM_HOLD_MAX_US};
}

static inline bool rpmShapeEqual(const RpmShape& a, const RpmShape& b) {
    return a.pulses == b.pulses && a.blocks == b.blocks && a.holdMin == b.holdMin &&
           a.holdMax == b.holdMax;
}

// Average time between pulses in µs; 0 when there is nothing to measure yet.
static inline float rpmWindowInterval(const RpmWindow& w) {
    if (w.held == 2) {
        return ((float)w.blockUs[0] + (float)w.blockUs[1]) / (2.0f * w.shape.pulses);
    }
    if (w.held == w.shape.blocks) return (float)w.blockUs[0] / (float)w.shape.pulses;
    uint32_t pulses = (uint32_t)w.count + (w.held ? w.shape.pulses : 0);
    if (pulses == 0) return 0.0f;
    uint32_t elapsed = (w.lastEdge - w.blockStart) + (w.held ? w.blockUs[0] : 0);
    return (float)elapsed / (float)pulses;
}

// The gap that drops the old blocks, for an average interval.
static inline uint32_t rpmGapLimit(float interval) {
    float limit = interval * 3.0f;
    if (!(limit > 0.0f) || limit >= 4294967000.0f) return RPM_NO_GAP_LIMIT;
    return (uint32_t)limit;
}

/*
 * The reading, from a snapshot of the window no older than `gapUs` (the time
 * since its last pulse, already checked against the timeout).
 *   usRpm    interval in µs x rpm: 60e6 / pulses per turn x multiplier
 *   previous the last reading, kept while a fresh window has a single pulse
 * NAN when out of range.
 */
static inline float rpmWindowRead(const RpmWindow& w, uint32_t gapUs, float usRpm,
                                  float minRpm, float maxRpm, float previous) {
    float interval = rpmWindowInterval(w);
    float rpm = previous;
    if (interval > 0.0f) {
        rpm = usRpm / interval;
        if (!(rpm >= minRpm && rpm <= maxRpm)) return NAN;
        if (gapUs <= rpmGapLimit(interval)) return rpm;
    }
    // Stopping, or one pulse into a fresh window: no faster than the gap allows.
    float ceiling = usRpm / (float)(gapUs ? gapUs : 1);
    if (ceiling < minRpm) ceiling = minRpm;
    return rpm > ceiling ? ceiling : rpm;
}

#endif // RPM_WINDOW_H
