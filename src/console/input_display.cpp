/*
 * input_display.cpp - CLI presentation for the Input model.
 *
 * Moved verbatim from inputs/input_manager.cpp (#402 step 1). Zero
 * behaviour change intended.
 */

#include <math.h>  // isnan
#include <string.h>

#include "input_display.h"
#include "../outputs/table/output_base.h"   // printOutputLabel (#612)
#include "../outputs/table/output_table.h"
#include "../inputs/input_manager.h"
#include "../buses/pinctrl/board_pins.h"
#include "../buses/pinctrl/pin_label.h"
#include "../core/message_api.h"
#include "../sensors/units_registry.h"
#include "../sensors/application_presets.h"
#include "../sensors/sensor_library.h"
#include "../config/system_config.h"
#if INCLUDE_CAN
#include "../sensors/can/readers/can_frame_cache.h"
#endif

// These are COLD paths: they run only when a CLI command asks for them, never
// in the sensor loop. On Teensy 4.x every function lands in ITCM (RAM1) by
// default, and ITCM is allocated in 32 KB blocks -- crossing a block boundary
// costs 32 KB of RAM1 that local variables can no longer use, not the few
// hundred bytes the code actually occupies. FLASHMEM keeps this module in
// flash where it belongs. Same macro json_config.cpp / json_registry.cpp /
// pin_label.cpp already use; a no-op off Teensy.
#ifndef FLASHMEM
#define FLASHMEM
#endif

// The registry name getters return PROGMEM pointers. Printed as a plain
// const char* they only work where flash is memory-mapped: on AVR, print()
// read RAM at that address and INFO showed hundreds of bytes of garbage (#523).
FLASHMEM static void printFlashName(const char* name) {
    if (name != nullptr) msg.control.println(reinterpret_cast<const __FlashStringHelper*>(name));
    else msg.control.println(FTXT("?"));
}

// Helper to print pin name (A0, 1, I2C:0, CAN:0, etc)
FLASHMEM static void printPin(uint8_t pin) {
    char label[8];
    formatPinLabel(pin, label, sizeof(label));
    msg.control.print(label);
}

FLASHMEM void printInputInfo(uint8_t pin) {
    Input* input = getInputByPin(pin);
    if (!input) {
        msg.control.print(FTXT("ERROR: Input for pin "));
        printPin(pin);
        msg.control.println(FTXT(" not found"));
        return;
    }

    msg.control.println();
    msg.control.print(FTXT("===== Input Info ["));
    printPin(pin);
    msg.control.print(FTXT("] ====="));
    msg.control.println();

    msg.control.print(FTXT("  Enabled: "));
    msg.control.println(input->flags.isEnabled ? F("YES") : F("NO"));

    msg.control.print(FTXT("  Application: "));
    printFlashName(getApplicationNameByIndex(input->applicationIndex));

    msg.control.print(FTXT("  Sensor: "));
    printFlashName(getSensorNameByIndex(input->sensorIndex));

    msg.control.print(FTXT("  Display Name: '"));
    msg.control.print(input->displayName);
    msg.control.println(FTXT("'"));

    msg.control.print(FTXT("  Short Name: '"));
    msg.control.print(input->abbrName);
    msg.control.println(FTXT("'"));

    msg.control.print(FTXT("  Units: "));
    printFlashName(getUnitLabelByIndex(input->unitsIndex));

    msg.control.println(FTXT("  Alarms: managed by Rules — see RULE LIST"));

    msg.control.print(FTXT("  Routes: 0x"));
    const uint8_t routes = (uint8_t)(input->routeMask & outputsExistingMask());
    if (routes < 0x10) msg.control.print('0');
    msg.control.println(routes, HEX);

    msg.control.print(FTXT("  Current Value: "));
    if (!input->flags.hasReading) {
        // Never read: no sensor, a sensor this build doesn't have, or not
        // yet; its value isn't a reading (#732). The LCD shows "---" too.
        if (input->readFunction) msg.control.print(FTXT("--- (not read yet)"));
        else if (!sensorFitsPin(input->sensorIndex, input->pin))
            msg.control.print(FTXT("--- (not read: its sensor can't use this pin)"));   // #740, #744
        else                     msg.control.print(FTXT("--- (no sensor)"));
    } else if (isnan(input->value)) {
        msg.control.print(FTXT("ERROR"));
    } else {
        msg.control.print(convertFromBaseUnits(input->value, input->unitsIndex), 2);
        // A STATE input has an empty symbol (#729): no unit, no trailing space.
        const char* sym = getUnitStringByIndex(input->unitsIndex);
        if (pgm_read_byte(sym) != '\0') {
            msg.control.print(FTXT(" "));
            printFlashName(sym);
        }
    }

    msg.control.println();
    msg.control.println(FTXT("To see alarm config:  INFO <pin> ALARM"));
    msg.control.println(FTXT("To see calibration:   INFO <pin> CALIBRATION"));
    msg.control.println(FTXT("To see its routes:     INFO <pin> ROUTE"));
    msg.control.println();
}

FLASHMEM void printInputRouteInfo(uint8_t pin) {
    Input* input = getInputByPin(pin);
    if (!input) {
        msg.control.print(FTXT("ERROR: Input for pin "));
        printPin(pin);
        msg.control.println(FTXT(" not found"));
        return;
    }

    msg.control.println();
    msg.control.print(FTXT("===== Routes ["));
    printPin(pin);
    msg.control.println(FTXT("] ====="));
    uint8_t n = 0;
    for (uint8_t id = 0; id < MAX_OUTPUTS; id++) {
        if (!outputExists(id)) continue;
        msg.control.print(FTXT("  "));
        msg.control.print(id);
        msg.control.print(FTXT(": "));
        printOutputLabel(id);
        msg.control.print(FTXT(" - "));
        msg.control.println((input->routeMask & (1u << id)) ? F("routed") : F("not routed"));
        n++;
    }
    if (n == 0) msg.control.println(FTXT("  (no outputs - OUTPUT ADD <format> <transport>)"));
    msg.control.println(FTXT("  Built-in outputs (display, app link, alarm) take no routes"));
    msg.control.println();
}

FLASHMEM void printInputCalibration(uint8_t pin) {
    Input* input = getInputByPin(pin);
    if (!input) {
        msg.control.print(FTXT("ERROR: Input for pin "));
        printPin(pin);
        msg.control.println(FTXT(" not found"));
        return;
    }

    msg.control.println();
    msg.control.print(FTXT("===== Calibration ["));
    printPin(pin);
    msg.control.print(FTXT("] ====="));
    msg.control.println();
    msg.control.print(FTXT("  Type: "));
    if (!input->flags.useCustomCalibration) {
        msg.control.println(FTXT("Preset (PROGMEM)"));
    } else if (input->calibrationType == CAL_THERMISTOR_STEINHART) {
        msg.control.println(FTXT("Steinhart-Hart Custom"));
        msg.control.print(FTXT("  Bias Resistor: "));
        msg.control.print(input->customCalibration.steinhart.bias_resistor, 1);
        msg.control.println(FTXT(" Ω"));
        msg.control.print(FTXT("  A: "));
        msg.control.println(input->customCalibration.steinhart.steinhart_a, 10);
        msg.control.print(FTXT("  B: "));
        msg.control.println(input->customCalibration.steinhart.steinhart_b, 10);
        msg.control.print(FTXT("  C: "));
        msg.control.println(input->customCalibration.steinhart.steinhart_c, 10);
    } else if (input->calibrationType == CAL_THERMISTOR_BETA) {
        msg.control.println(FTXT("Beta Custom"));
        msg.control.print(FTXT("  Bias Resistor: "));
        msg.control.print(input->customCalibration.beta.bias_resistor, 1);
        msg.control.println(FTXT(" Ω"));
        msg.control.print(FTXT("  Beta: "));
        msg.control.println(input->customCalibration.beta.beta, 1);
        msg.control.print(FTXT("  R0: "));
        msg.control.print(input->customCalibration.beta.r0, 1);
        msg.control.println(FTXT(" Ω"));
        msg.control.print(FTXT("  T0: "));
        msg.control.print(input->customCalibration.beta.t0, 2);
        msg.control.println(FTXT(" °C"));
    } else if (input->calibrationType == CAL_LINEAR) {
        msg.control.println(FTXT("Linear Custom"));
        msg.control.print(FTXT("  Voltage Range: "));
        msg.control.print(input->customCalibration.pressureLinear.voltage_min, 2);
        msg.control.print(FTXT("-"));
        msg.control.print(input->customCalibration.pressureLinear.voltage_max, 2);
        msg.control.println(FTXT(" V"));
        msg.control.print(FTXT("  Output Range: "));
        msg.control.print(input->customCalibration.pressureLinear.output_min, 2);
        msg.control.print(FTXT("-"));
        msg.control.print(input->customCalibration.pressureLinear.output_max, 2);
        msg.control.println();
    } else if (input->calibrationType == CAL_PRESSURE_POLYNOMIAL) {
        msg.control.println(FTXT("Polynomial Custom (VDO)"));
        msg.control.print(FTXT("  Bias Resistor: "));
        msg.control.print(input->customCalibration.pressurePolynomial.bias_resistor, 1);
        msg.control.println(FTXT(" Ω"));
        msg.control.print(FTXT("  A: "));
        msg.control.println(input->customCalibration.pressurePolynomial.poly_a, 10);
        msg.control.print(FTXT("  B: "));
        msg.control.println(input->customCalibration.pressurePolynomial.poly_b, 10);
        msg.control.print(FTXT("  C: "));
        msg.control.println(input->customCalibration.pressurePolynomial.poly_c, 10);
    } else if (input->calibrationType == CAL_RPM) {
        msg.control.println(FTXT("RPM Custom"));
        msg.control.print(FTXT("  Poles: "));
        msg.control.println(input->customCalibration.rpm.poles);
        msg.control.print(FTXT("  Pulley Ratio: "));
        msg.control.println(input->customCalibration.rpm.pulley_ratio, 2);
        msg.control.print(FTXT("  Calibration Mult: "));
        msg.control.println(input->customCalibration.rpm.calibration_mult, 4);
        msg.control.print(FTXT("  Timeout: "));
        msg.control.print(input->customCalibration.rpm.timeout_ms);
        msg.control.println(FTXT(" ms"));
        msg.control.print(FTXT("  RPM Range: "));
        msg.control.print(input->customCalibration.rpm.min_rpm);
        msg.control.print(FTXT("-"));
        msg.control.println(input->customCalibration.rpm.max_rpm);
    } else if (input->calibrationType == CAL_COIL) {
        msg.control.println(FTXT("Coil Custom"));
        msg.control.print(FTXT("  Sparks per 2 turns: "));
        msg.control.println(input->customCalibration.coil.sparks);
        msg.control.print(FTXT("  Timeout: "));
        msg.control.print(input->customCalibration.coil.timeout_ms);
        msg.control.println(FTXT(" ms"));
        msg.control.print(FTXT("  RPM Range: "));
        msg.control.print(input->customCalibration.coil.min_rpm);
        msg.control.print(FTXT("-"));
        msg.control.println(input->customCalibration.coil.max_rpm);
    } else if (input->calibrationType == CAL_SPEED) {
        msg.control.println(FTXT("Speed Custom"));
        msg.control.print(FTXT("  Pulses/Rev: "));
        msg.control.println(input->customCalibration.speed.pulses_per_rev);
        msg.control.print(FTXT("  Tire Circumference: "));
        msg.control.print(input->customCalibration.speed.tire_circumference_mm);
        msg.control.println(FTXT(" mm"));
        msg.control.print(FTXT("  Drive Ratio: "));
        msg.control.println(input->customCalibration.speed.final_drive_ratio, 2);
        msg.control.print(FTXT("  Calibration Mult: "));
        msg.control.println(input->customCalibration.speed.calibration_mult, 4);
        msg.control.print(FTXT("  Timeout: "));
        msg.control.print(input->customCalibration.speed.timeout_ms);
        msg.control.println(FTXT(" ms"));
        msg.control.print(FTXT("  Max Speed: "));
        msg.control.print(input->customCalibration.speed.max_speed_kph);
        msg.control.println(FTXT(" km/h"));
    } else if (input->calibrationType == CAL_VOLTAGE_DIVIDER) {
        msg.control.println(FTXT("Voltage Divider Custom"));
        msg.control.print(FTXT("  R1: "));
        msg.control.print(input->customCalibration.voltageDivider.r1, 1);
        msg.control.print(FTXT(" Ω  R2: "));
        msg.control.print(input->customCalibration.voltageDivider.r2, 1);
        msg.control.println(FTXT(" Ω"));
        msg.control.print(FTXT("  Correction: "));
        msg.control.print(input->customCalibration.voltageDivider.correction, 3);
        msg.control.print(FTXT("  Offset: "));
        msg.control.print(input->customCalibration.voltageDivider.offset, 3);
        msg.control.println(FTXT(" V"));
    } else if (input->calibrationType == CAL_CAN_IMPORT) {
        CANSensorCalibration cal;
        if (input->flags.useCustomCalibration) {
            memcpy(&cal, &input->customCalibration.can, sizeof(cal));
        } else {
            memcpy_P(&cal, input->presetCalibration, sizeof(cal));
        }
        uint16_t resolved_timeout = cal.timeout_ms;
        if (resolved_timeout < 100 || resolved_timeout > 30000) resolved_timeout = CAN_DEFAULT_TIMEOUT_MS;

        msg.control.println(input->flags.useCustomCalibration ? F("CAN Import Custom") : F("CAN Import Preset"));
        msg.control.print(FTXT("  CAN ID: 0x"));
        msg.control.println(cal.source_can_id, HEX);
        msg.control.print(FTXT("  PID: 0x"));
        if (cal.source_pid < 0x10) msg.control.print('0');
        msg.control.println(cal.source_pid, HEX);
        msg.control.print(FTXT("  Offset/Length: "));
        msg.control.print(cal.data_offset);
        msg.control.print(FTXT("/"));
        msg.control.print(cal.data_length);
        msg.control.println(cal.is_big_endian ? F(" bytes (big-endian)") : F(" bytes (little-endian)"));
        msg.control.print(FTXT("  Scale: "));
        msg.control.println(cal.scale_factor, 4);
        msg.control.print(FTXT("  Offset: "));
        msg.control.println(cal.offset, 4);
        msg.control.print(FTXT("  Timeout: "));
        msg.control.print(resolved_timeout);
        msg.control.println(FTXT(" ms"));
#if INCLUDE_CAN
        // Why a CAN input reads NaN is usually "nothing answered" (#476)
        msg.control.print(FTXT("  Last frame: "));
        CANFrameEntry* entry = getCANCacheEntry(cal.source_can_id, cal.source_pid);
        if (entry && entry->valid) {
            msg.control.print((unsigned long)(millis() - entry->timestamp_ms));
            msg.control.println(FTXT(" ms ago"));
        } else {
            msg.control.println(FTXT("never"));
        }
#endif
    }
    msg.control.println();
}

FLASHMEM void listAllInputs() {
    msg.control.println(FTXT("Active Inputs:"));
    bool found = false;

    for (uint8_t i = 0; i < MAX_INPUTS; i++) {
        if (inputs[i].pin != 0xFF && inputs[i].flags.isEnabled) {
            found = true;
            char pinLabel[8];
            formatPinLabel(inputs[i].pin, pinLabel, sizeof(pinLabel));
            msg.control.print(FTXT("  "));
            msg.control.print(pinLabel);
            msg.control.print(FTXT(": "));
            msg.control.print(inputs[i].abbrName);
            msg.control.print(FTXT(" ("));
            msg.control.print(inputs[i].displayName);
            msg.control.print(FTXT(") = "));
            if (!inputs[i].flags.hasReading) {
                msg.control.print(FTXT("---"));             // never read: no reading to show (#732)
            } else if (isnan(inputs[i].value)) {
                msg.control.print(FTXT("ERROR"));
            } else {
                msg.control.print(convertFromBaseUnits(inputs[i].value, inputs[i].unitsIndex));
            }
            if (inputs[i].flags.hasReading) {
                const char* sym = getUnitStringByIndex(inputs[i].unitsIndex);
                if (pgm_read_byte(sym) != '\0') {   // STATE has none (#729)
                    msg.control.print(FTXT(" "));
                    msg.control.print((__FlashStringHelper*)sym);
                }
            }
            if (inputs[i].obd2pid != 0) {
                msg.control.print(FTXT(" [OBD PID 0x"));
                if (inputs[i].obd2pid < 0x10) msg.control.print('0');
                msg.control.print(inputs[i].obd2pid, HEX);
                msg.control.print(FTXT(" len "));
                msg.control.print(inputs[i].obd2length);
                msg.control.print(FTXT("]"));
            }
            msg.control.println();
        }
    }

    if (!found) {
        msg.control.println(FTXT("  (none)"));
    }
}
