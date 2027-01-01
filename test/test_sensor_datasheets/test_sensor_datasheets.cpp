// Native unit test: sensor presets against their makers' formulas (#839).
//
// Each case computes the voltage the datasheet gives for a pressure, feeds it
// to the real driver, and expects that pressure back. The formula is written
// out here on its own, so a wrong preset can't agree with itself.
#include <unity.h>
#include <Arduino.h>
#include <math.h>
#include <string.h>

#include "../../src/sensors/drivers/linear/linear_sensor.cpp"
#include "../../src/sensors/sensor_calibration_data/nxp/nxp_calibrations.h"

static int nextAdc = 0;
int readAnalogPin(int, bool* isValid) { *isValid = true; return nextAdc; }

void setUp(void) {}
void tearDown(void) {}

static const float VS = 5.0f;        // the sensor's supply; both parts are ratiometric
static const float DIVIDER = 0.6f;   // keeps the sensor's 4.8 V inside any board's ADC range

// The preset's reading, in kPa, for a sensor output in volts
static float readKpa(const LinearCalibration* cal, float volts) {
    Input in;
    memset(&in, 0, sizeof(in));
    in.pin = 14;
    in.calibrationType = CAL_LINEAR;
    in.presetCalibration = cal;
    in.divider_ratio = DIVIDER;
    nextAdc = (int)(volts * DIVIDER / AREF_VOLTAGE * ADC_MAX_VALUE + 0.5f);
    readLinearSensor(&in);
    return in.value * 100.0f;
}

// Freescale MPX4250A, Rev 6, 12/2006: VOUT = VS x (0.004 x P - 0.04), 20 to 250 kPa
static void test_mpx4250ap(void) {
    static const float kpa[] = {20, 50, 101.3f, 150, 200, 250};
    for (float p : kpa)
        TEST_ASSERT_FLOAT_WITHIN(0.5f, p, readKpa(&mpx4250ap_linear_cal, VS * (0.004f * p - 0.04f)));
}

// Freescale MPX5700, Rev 10, 10/2012: VOUT = VS x (0.0012858 x P + 0.04), 15 to 700 kPa
static void test_mpx5700ap(void) {
    static const float kpa[] = {15, 50, 101.3f, 200, 400, 700};
    for (float p : kpa)
        TEST_ASSERT_FLOAT_WITHIN(1.0f, p, readKpa(&mpx5700ap_linear_cal, VS * (0.0012858f * p + 0.04f)));
}

// A dead sensor (0 V) is still a fault on both
static void test_no_signal_is_nan(void) {
    TEST_ASSERT_TRUE(isnan(readKpa(&mpx4250ap_linear_cal, 0.0f)));
    TEST_ASSERT_TRUE(isnan(readKpa(&mpx5700ap_linear_cal, 0.0f)));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_mpx4250ap);
    RUN_TEST(test_mpx5700ap);
    RUN_TEST(test_no_signal_is_nan);
    return UNITY_END();
}
