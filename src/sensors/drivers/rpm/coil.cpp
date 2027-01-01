/*
 * coil.cpp - engine RPM from ignition pulses (#816)
 *
 * One pulse per spark, from a 12 V tach output or an ignition coil's negative
 * terminal. The setting is the number of sparks in two crank turns: the cylinder
 * count of a 4-stroke with one coil, 2 on one coil of a wasted-spark pair, 1 on
 * a coil of its own. The pin, ISR and window are w_phase.cpp's, and the holdoff
 * that ignores the ringing after a spark is in rpm_window.h.
 *
 * Never connect a coil's negative terminal without a high-voltage input stage:
 * it spikes to a few hundred volts.
 */

// Included by sensor_read.cpp after w_phase.cpp, for readRpmPulses().

void readCoilRPM(Input* ptr) {
    CoilCalibration cal;
    if (ptr->flags.useCustomCalibration) {
        cal = ptr->customCalibration.coil;
    } else if (ptr->presetCalibration != nullptr) {
        memcpy_P(&cal, ptr->presetCalibration, sizeof(cal));
    } else {
        ptr->value = NAN;
        return;
    }
    if (cal.sparks == 0) {  // never stored by applyCalCoil()
        ptr->value = NAN;
        return;
    }
    readRpmPulses(ptr, rpmSparkShape(cal.sparks, cal.max_rpm), 120000000.0f / cal.sparks,
                  cal.timeout_ms, cal.min_rpm, cal.max_rpm);
}
