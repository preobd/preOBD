/*
 * diag_classify.cpp - see diag_classify.h (#746).
 */
#include "diag_classify.h"
#include "../core/platform.h"
#include "../sensors/sensor_library.h"

#ifndef FLASHMEM   // Teensy-only attribute: cold code in flash, not RAM1
#define FLASHMEM
#endif

static PinTypeRequirement diagPinKind(const SensorInfo* s) {
    return s ? (PinTypeRequirement)pgm_read_byte(&s->pinTypeRequirement) : PIN_ANALOG;
}

FLASHMEM DiagClass diagClassifySensor(uint8_t sensorIndex, CalibrationType cal, MeasurementType m) {
    const SensorInfo* s = getSensorByIndex(sensorIndex);
    // An I2C sensor reads over the bus whatever its calibration: classify by
    // that first, so a BME280 temperature is never taken for a thermocouple.
    if (diagPinKind(s) == PIN_I2C) return DC_I2C;
    switch (cal) {
        case CAL_THERMISTOR_STEINHART:
        case CAL_THERMISTOR_BETA:
        case CAL_THERMISTOR_TABLE:
        case CAL_PRESSURE_POLYNOMIAL:
        case CAL_PRESSURE_TABLE:
        case CAL_LEVEL_TABLE:      return DC_RESISTIVE;
        case CAL_VOLTAGE_DIVIDER:
        case CAL_LINEAR:           return DC_VOLTAGE;
        case CAL_RPM:
        case CAL_COIL:
        case CAL_SPEED:            return DC_FREQUENCY;
        case CAL_CAN_IMPORT:       return DC_CAN;
        case CAL_NONE:
        default:
            // A thermocouple amplifier (MAX6675/31855): no calibration, a
            // temperature, read through its chip-select pin.
            if (m == MEASURE_TEMPERATURE && diagPinKind(s) == PIN_DIGITAL) return DC_THERMOCOUPLE;
            return DC_OTHER;
    }
}

FLASHMEM bool diagSensorIsBme280(uint8_t sensorIndex) {
    const SensorInfo* s = getSensorByIndex(sensorIndex);
    return s != nullptr &&
           (void (*)(Input*))pgm_read_ptr(&s->initFunction) == initBME280;
}
