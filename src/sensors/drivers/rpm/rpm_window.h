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
 * The ISR counts pulses and keeps the time of each whole turn. Until the first
 * turn is complete the reading uses the pulses so far, so it appears at the
 * second pulse, as the engine cranks.
 *
 * A pulse gap over three times the average means the engine is stopping (or
 * the signal is): the old turns are dropped and the reading falls with the gap
 * instead of standing still until the timeout. One missed pulse only doubles
 * the gap. While the gap grows the reading stops at min_rpm; the timeout is
 * what says 0.
 */

#ifndef RPM_WINDOW_H
#define RPM_WINDOW_H

#include <math.h>
#include <stdint.h>

// Debounce: ignore pulses closer than this to the last accepted one.
#define RPM_DEBOUNCE_US 100UL
#define RPM_NO_GAP_LIMIT 0xFFFFFFFFUL

struct RpmWindow {
    uint32_t lastEdge;      // micros() of the last accepted pulse
    uint32_t turnStart;     // pulse that began the turn being counted
    uint32_t turnUs[2];     // the last whole turns, newest first
    uint32_t gapLimit;      // a longer gap drops the old turns
    uint16_t count;         // pulses since turnStart
    uint16_t pulsesPerTurn;
    uint8_t turns;          // whole turns held: 0, 1 or 2
    bool running;           // lastEdge is a pulse, not the last reset
};

// No pulse yet: the timeout counts from `now`, and until it runs out the
// reading stays what it was (unknown at boot, not 0: failsafe relays wait for
// a first real reading).
static inline void rpmWindowReset(RpmWindow& w, uint16_t pulsesPerTurn, uint32_t now) {
    w.lastEdge = w.turnStart = now;
    w.turnUs[0] = w.turnUs[1] = 0;
    w.gapLimit = RPM_NO_GAP_LIMIT;
    w.count = 0;
    w.pulsesPerTurn = pulsesPerTurn;
    w.turns = 0;
    w.running = false;
}

static inline void rpmWindowStart(RpmWindow& w, uint32_t now) {
    w.lastEdge = w.turnStart = now;
    w.gapLimit = RPM_NO_GAP_LIMIT;
    w.count = 0;
    w.turns = 0;
    w.running = true;
}

// Called from the ISR on every rising edge: integer work only.
static inline void rpmWindowEdge(RpmWindow& w, uint32_t now) {
    if (!w.running) {
        rpmWindowStart(w, now);
        return;
    }
    uint32_t interval = now - w.lastEdge;
    if (interval <= RPM_DEBOUNCE_US) return;
    if (interval > w.gapLimit) {
        rpmWindowStart(w, now);
        return;
    }
    w.lastEdge = now;
    if (++w.count >= w.pulsesPerTurn) {
        w.turnUs[1] = w.turnUs[0];
        w.turnUs[0] = now - w.turnStart;
        w.turnStart = now;
        w.count = 0;
        if (w.turns < 2) w.turns++;
    }
}

// Whole pulses in one crank turn, for a calibration of `factor` pulses.
static inline uint16_t rpmPulsesPerTurn(float factor) {
    if (!(factor >= 1.0f)) return 1;  // also a NaN or unset calibration
    if (factor >= 65535.0f) return 65535;
    return (uint16_t)(factor + 0.5f);
}

// Average time between pulses in µs; 0 when there is nothing to measure yet.
static inline float rpmWindowInterval(const RpmWindow& w) {
    if (w.turns == 2) {
        return ((float)w.turnUs[0] + (float)w.turnUs[1]) / (2.0f * w.pulsesPerTurn);
    }
    uint32_t pulses = (uint32_t)w.count + (w.turns ? w.pulsesPerTurn : 0);
    if (pulses == 0) return 0.0f;
    uint32_t elapsed = (w.lastEdge - w.turnStart) + (w.turns ? w.turnUs[0] : 0);
    return (float)elapsed / (float)pulses;
}

// The gap that drops the old turns, for an average interval.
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
