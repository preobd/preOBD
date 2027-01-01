/*
 * w_phase.cpp - W-Phase Alternator RPM Sensing
 *
 * Implements engine RPM measurement using the W-phase output from an alternator.
 * Uses interrupt-based pulse counting to calculate RPM based on alternator
 * characteristics (poles, pulley ratio). COIL_RPM (coil.cpp) shares the pin
 * setup, the ISR and the window, so a board has one pulse RPM input at a time.
 */

#include "../../../config.h"
#include "../../../core/platform.h"
#include "../../../inputs/input.h"
#include "../../calibration_types.h"
#include "../../sensor_library.h"
#include "../../../core/message_api.h"
#include "../../../core/log_tags.h"
#include "rpm_window.h"

// ===== PULSE WINDOW =====

// Shared by the ISR and readRpmPulses(), which takes it with interrupts off.
// Not volatile: only touched inside the ISR or between noInterrupts() and
// interrupts(), which are compiler barriers.
static RpmWindow rpmWindow = {0, 0, {0, 0}, RPM_NO_GAP_LIMIT, RPM_DEBOUNCE_US, 0,
                              {1, 2, RPM_DEBOUNCE_US, RPM_DEBOUNCE_US}, 0, 0, false};

// ===== INTERRUPT SERVICE ROUTINE =====

/**
 * RPM pulse interrupt service routine, on each rising edge of the
 * signal. Debounces, counts, and times whole blocks of pulses (rpm_window.h).
 */
void rpmPulseISR() {
    rpmWindowEdge(rpmWindow, micros());
}

// ===== INITIALIZATION =====

/**
 * Initialize pulse RPM sensing (W_PHASE_RPM and COIL_RPM)
 *
 * Sets up interrupt-based pulse counting on the specified pin.
 *
 * @param ptr  Pointer to Input structure containing pin configuration
 */
void initWPhaseRPM(Input* ptr) {
    pinMode(ptr->pin, INPUT);
    noInterrupts();
    rpmWindowReset(rpmWindow, rpmWindow.shape, micros());
    interrupts();
    attachInterrupt(digitalPinToInterrupt(ptr->pin), rpmPulseISR, RISING);
    msg.debug.info(TAG_SENSOR, "RPM sensing on pin %d for %s", ptr->pin, ptr->abbrName);
}

/**
 * Undo initWPhaseRPM(): detach the pin's interrupt (#652).
 *
 * Called through releaseSensorPin() while the input still holds the pin, before
 * its slot is wiped or its sensor changes. Without it the ISR stays attached
 * after CLEAR, and whatever drives the pin next (a relay) feeds the RPM counters.
 */
void releaseWPhaseRPM(Input* ptr) {
    detachInterrupt(digitalPinToInterrupt(ptr->pin));
}

// ===== READING =====

/**
 * The reading both sensors share: snapshot the window, handle the timeout and
 * turn the average pulse interval into RPM.
 *
 * @param shape  how the pulses make up two crank turns, and the holdoff
 * @param usRpm  interval in µs x RPM: 60e6 / pulses per crank turn x multiplier
 */
static void readRpmPulses(Input* ptr, const RpmShape& shape, float usRpm,
                          uint16_t timeout_ms, uint16_t min_rpm, uint16_t max_rpm) {
    // Snapshot the window. It has several fields, so every board needs the guard.
    noInterrupts();
    if (!rpmShapeEqual(rpmWindow.shape, shape)) {
        rpmWindowReset(rpmWindow, shape, micros());  // calibration changed
    }
    RpmWindow window = rpmWindow;
    interrupts();

    // micros() after the snapshot, so the gap can't underflow (#275).
    uint32_t gap = micros() - window.lastEdge;

    if (gap > (unsigned long)timeout_ms * 1000UL) {
        // Forget the stopped window: the next pulse starts a new one, and
        // lastEdge can't look recent again when micros() wraps (71 min).
        noInterrupts();
        if (rpmWindow.running && rpmWindow.lastEdge == window.lastEdge) {
            rpmWindowReset(rpmWindow, shape, micros());
        }
        interrupts();
        ptr->value = 0;
        return;
    }
    if (!window.running) return;  // no pulse yet: keep the reading until the timeout

    float interval = rpmWindowInterval(window);
    if (interval > 0) {
        noInterrupts();
        // Not on a window the ISR has just restarted: this limit is the old one's.
        if (rpmWindow.held >= window.held) rpmWindow.gapLimit = rpmGapLimit(interval);
        interrupts();
    }

    ptr->value = rpmWindowRead(window, gap, usRpm, min_rpm, max_rpm, ptr->value);
}

/**
 * Read W-Phase RPM
 *
 * Averages alternator W-phase pulses over the last two crank turns (#733).
 * Accounts for alternator poles and pulley ratio.
 *
 * @param ptr  Pointer to Input structure to store RPM reading
 *
 * Calibration sources (in priority order):
 * 1. Custom calibration (RAM) - poles, pulley ratio, calibration multiplier
 * 2. Preset calibration (PROGMEM) - from sensor library
 * 3. Default fallback - 12-pole alternator, 3:1 pulley ratio
 *
 * Formula: Engine_RPM = (60,000,000 / (average interval × pulses_per_rev × pulley_ratio)) × calibration_mult
 */
void readWPhaseRPM(Input *ptr) {
    // Get calibration parameters
    byte poles;
    float pulley_ratio;
    float calibration_mult;
    uint16_t timeout_ms;
    uint16_t min_rpm;
    uint16_t max_rpm;

    if (ptr->flags.useCustomCalibration) {
        // Use custom calibration from Input union
        poles = ptr->customCalibration.rpm.poles;
        pulley_ratio = ptr->customCalibration.rpm.pulley_ratio;
        calibration_mult = ptr->customCalibration.rpm.calibration_mult;
        timeout_ms = ptr->customCalibration.rpm.timeout_ms;
        min_rpm = ptr->customCalibration.rpm.min_rpm;
        max_rpm = ptr->customCalibration.rpm.max_rpm;
    } else {
        // Use preset calibration from sensor library
        const SensorInfo* sensorInfo = getSensorByIndex(ptr->sensorIndex);
        if (sensorInfo && sensorInfo->defaultCalibration) {
            const RPMCalibration* cal = (const RPMCalibration*)sensorInfo->defaultCalibration;
            poles = cal->poles;
            pulley_ratio = cal->pulley_ratio;
            calibration_mult = cal->calibration_mult;
            timeout_ms = cal->timeout_ms;
            min_rpm = cal->min_rpm;
            max_rpm = cal->max_rpm;
        } else {
            // Fallback defaults (12-pole, 3:1 ratio)
            poles = 12;             // Most common automotive alternator
            pulley_ratio = 3.0;     // Typical automotive ratio
            calibration_mult = 1.0; // No adjustment
            timeout_ms = 2000;
            min_rpm = 100;
            max_rpm = 10000;
        }
    }

    // Calculate pulses per alternator revolution from poles
    // A 12-pole alternator produces 6 pulses per revolution (poles/2)
    float pulses_per_rev = (float)poles / 2.0;

    // Calculate base calibration factor (pulses per engine revolution)
    // Accounts for both alternator pulses and pulley ratio
    float calibration_factor = pulses_per_rev * pulley_ratio;

    readRpmPulses(ptr, rpmTurnShape(calibration_factor),
                  60000000.0f / calibration_factor * calibration_mult,
                  timeout_ms, min_rpm, max_rpm);
}
