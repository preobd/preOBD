// Native unit test: sensor presets against their makers' documents (#839).
//
// VDO: each resistance printed in the SingleViu manual goes through the real
// driver and must give the value printed with it.
//
// MPX: each case computes the voltage the datasheet gives for a pressure, feeds it
// to the real driver, and expects that pressure back. The formula is written
// out here on its own, so a wrong preset can't agree with itself.
#include <unity.h>
#include <Arduino.h>
#include <math.h>
#include <string.h>
#include <initializer_list>

#include "../../src/sensors/drivers/linear/linear_sensor.cpp"
#include "../../src/sensors/drivers/thermistors/table.cpp"
#include "../../src/sensors/drivers/thermistors/steinhart.cpp"
#include "../../src/sensors/drivers/thermistors/beta.cpp"
#include "../../src/sensors/drivers/pressure/table.cpp"
#include "../../src/sensors/drivers/pressure/polynomial.cpp"
#include "../../src/sensors/drivers/level/table.cpp"
#include "../../src/sensors/sensor_calibration_data/nxp/nxp_calibrations.h"
#include "../../src/sensors/sensor_calibration_data/vdo/vdo_calibrations.h"
#include "../../src/sensors/sensor_calibration_data/jeep/jeep_calibrations.h"
#include "../../src/sensors/sensor_calibration_data/smiths/smiths_calibrations.h"
#include "../../src/sensors/sensor_calibration_data/stewart_warner/sw_calibrations.h"

static int nextAdc = 0;
int readAnalogPin(int, bool* isValid) { *isValid = true; return nextAdc; }

// The resistance the next read finds: exact, so no ADC rounding in the way
static float nextOhms = 0;
float calculateResistance(int, float) { return nextOhms; }

// The real interpolate(); its pin and resistance helpers are faked above
#define readAnalogPin realReadAnalogPin
#define calculateResistance realCalculateResistance
#include "../../src/sensors/drivers/sensor_utils.cpp"
#undef readAnalogPin
#undef calculateResistance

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

// ---- VDO: SingleViu manual 28-0190-0113.1, rev 3.0, 14/06/2023, Appendix B ----

#include "vdo_curve_tables.h"

template <size_t N>
static void checkCurve(const char* name, void (*read)(Input*), CalibrationType type,
                       const void* cal, const Pt (&pts)[N], float tol, float scale = 1.0f) {
    for (const Pt& p : pts) {
        Input in;
        memset(&in, 0, sizeof(in));
        in.pin = 14;
        in.calibrationType = type;
        in.presetCalibration = cal;
        nextOhms = p.ohms;
        read(&in);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(tol, p.value * scale, in.value, name);
    }
}

// The manual rounds to whole ohms, about 1 degree at the hot end
static void test_vdo_temperature(void) {
    static const Pt curve5_3[] = {{40,291},{50,197},{60,134},{70,97},{80,70},{90,51},{100,38},{110,29},{120,22}};
    static const Pt curve5_5[] = {{50,322},{60,221},{75,131},{90,83},{100,62},{110,47},{125,32},{140,23},{150,19}};
    checkCurve("VDO 120C", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &vdo120_steinhart_cal, curve5_3, 1.5f);
    checkCurve("VDO 150C", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &vdo150_steinhart_cal, curve5_5, 1.5f);
}

// The catalogue's tables, every 5 degrees. The formulas are within 0.6 degrees;
// VDO's own tolerance is 2 degrees or more.
static void test_vdo_catalogue_tables(void) {
    checkCurve("table 1", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &vdo120_steinhart_cal, VDO_TABLE_1, 0.6f);
    checkCurve("table 2", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &vdo150_steinhart_cal, VDO_TABLE_2, 0.6f);
    checkCurve("table 12", readThermistorLookup, CAL_THERMISTOR_TABLE, &vdo200_lookup_cal, VDO_TABLE_12, 0.01f);
}

static void test_vdo_other_temperature_senders(void) {
    checkCurve("table 6", readThermistorLookup, CAL_THERMISTOR_TABLE, &vdo_curve6_cal, VDO_TABLE_6, 0.01f);
    checkCurve("table 11", readThermistorLookup, CAL_THERMISTOR_TABLE, &vdo_curve11_cal, VDO_TABLE_11, 0.01f);
    checkCurve("table 15", readThermistorLookup, CAL_THERMISTOR_TABLE, &vdo_curve15_cal, VDO_TABLE_15, 0.01f);
    checkCurve("table 18", readThermistorLookup, CAL_THERMISTOR_TABLE, &vdo_curve18_cal, VDO_TABLE_18, 0.01f);
    checkCurve("table 19", readThermistorLookup, CAL_THERMISTOR_TABLE, &vdo_curve19_cal, VDO_TABLE_19, 0.01f);
    // Curves with no entry of their own, on the sensors the guide sends them to
    checkCurve("table 4", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &vdo150_steinhart_cal, VDO_TABLE_4, 1.0f);
    checkCurve("table 9", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &vdo120_steinhart_cal, VDO_TABLE_9, 2.0f);
    checkCurve("table 13", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &vdo120_steinhart_cal, VDO_TABLE_13, 2.0f);
}

// VDO pressure sender data sheets, TU00-0774-7104620, 02/2012; and the ends of
// Stewart-Warner's 240-33.5 ohm senders with the middle of the line between them
static void test_other_pressure_senders(void) {
    static const Pt bar3[] = {{0,10},{0.5f,39},{1,69},{1.5f,99},{2,129},{2.5f,157},{3,184}};
    static const Pt bar16[] = {{0,10},{4,62},{8,108},{12,148},{16,184}};
    static const Pt bar28[] = {{0,10},{5,53},{10,91},{15,125},{25,184},{28,201},{30,211}};
    static const Pt dual5[] = {{0,5},{2,41},{5,92}};
    static const Pt dual10[] = {{0,5},{5,53.5f},{10,92}};
    static const Pt dual28[] = {{0,5},{25,92},{28,100.5f}};
    static const Pt sw15[] = {{0,240},{7.5f,136.75f},{15,33.5f}};
    static const Pt sw100[] = {{0,240},{50,136.75f},{100,33.5f}};
    static const Pt sw150[] = {{0,240},{75,136.75f},{150,33.5f}};
    checkCurve("3 bar", readPressureTable, CAL_PRESSURE_TABLE, &vdo3bar_table_cal, bar3, 0.001f);
    checkCurve("16 bar", readPressureTable, CAL_PRESSURE_TABLE, &vdo16bar_table_cal, bar16, 0.001f);
    checkCurve("28 bar", readPressureTable, CAL_PRESSURE_TABLE, &vdo25bar_table_cal, bar28, 0.001f);
    checkCurve("5 bar dual", readPressureTable, CAL_PRESSURE_TABLE, &vdo5bar_dual_table_cal, dual5, 0.001f);
    checkCurve("10 bar dual", readPressureTable, CAL_PRESSURE_TABLE, &vdo10bar_dual_table_cal, dual10, 0.001f);
    checkCurve("28 bar dual", readPressureTable, CAL_PRESSURE_TABLE, &vdo25bar_dual_table_cal, dual28, 0.001f);
    checkCurve("SW 15", readPressureTable, CAL_PRESSURE_TABLE, &sw_15psi_cal, sw15, 0.001f, 0.0689476f);
    checkCurve("SW 100", readPressureTable, CAL_PRESSURE_TABLE, &sw_100psi_cal, sw100, 0.001f, 0.0689476f);
    checkCurve("SW 150", readPressureTable, CAL_PRESSURE_TABLE, &sw_150psi_cal, sw150, 0.001f, 0.0689476f);
}

static void test_vdo_pressure(void) {
    static const Pt curve3_14[] = {{0,10},{0.25f,33},{0.5f,56},{0.75f,78},{1,100},{1.25f,122},{1.5f,143},{1.75f,164},{2,184}};
    static const Pt curve3_11[] = {{0,11},{0.5f,29},{1,47},{1.5f,65},{2,82},{2.5f,100},{3,117},{3.5f,134},{4,151},{4.5f,167},{5,184}};
    static const Pt curve3_2[] = {{0,10},{1,31},{2,52},{3,71},{4,90},{5,107},{6,124},{7,140},{8,156},{9,170},{10,184}};
    static const Pt curve3_5[] = {{0,10},{2.5f,32},{5,53},{7.5f,73},{10,91},{12.5f,109},{15,125},{17.5f,141},{20,156},{22.5f,170},{25,184}};
    static const Pt curve3_12psi[] = {{0,240},{10,198},{20,177},{25,148},{30,120},{35,104},{40,82},{60,63},{80,34}};
    checkCurve("2 bar formula", readPressurePolynomial, CAL_PRESSURE_POLYNOMIAL, &vdo2bar_polynomial_cal, curve3_14, 0.02f);
    checkCurve("5 bar formula", readPressurePolynomial, CAL_PRESSURE_POLYNOMIAL, &vdo5bar_polynomial_cal, curve3_11, 0.05f);
    checkCurve("10 bar formula", readPressurePolynomial, CAL_PRESSURE_POLYNOMIAL, &vdo10bar_polynomial_cal, curve3_2, 0.05f);
    checkCurve("25 bar table", readPressureTable, CAL_PRESSURE_TABLE, &vdo25bar_table_cal, curve3_5, 0.001f);
    checkCurve("80 PSI table", readPressureTableDescending, CAL_PRESSURE_TABLE, &vdo80psi_table_cal, curve3_12psi, 0.001f, 0.0689476f);
}

// A custom PRESSURE_POLY works for a sender that falls with pressure, and for a
// straight line (a = 0), as well as for VDO's rising curve (#841)
static void test_custom_polynomial_shapes(void) {
    static const PolynomialCalibration falling = {100.0f, 1.5f, -45.0f, 240.0f};
    static const PolynomialCalibration risingUp = {100.0f, 1.5f, 30.0f, 10.0f};
    static const PolynomialCalibration line = {100.0f, 0.0f, 35.0f, 10.0f};
    for (const PolynomialCalibration* cal : {&falling, &risingUp, &line}) {
        Pt pts[6];
        for (int i = 0; i < 6; i++) {
            float p = (float)i;
            pts[i] = {p, cal->poly_a * p * p + cal->poly_b * p + cal->poly_c};
        }
        checkCurve("custom", readPressurePolynomial, CAL_PRESSURE_POLYNOMIAL, cal, pts, 0.001f);
    }
}

static void test_vdo_fuel_level(void) {
    static const Pt curve2_1[] = {{0,3},{12.5f,21},{25,45},{37.5f,65},{50,85},{62.5f,112},{75,138},{87.5f,159},{100,180}};
    static const Pt curve2_2[] = {{0,240},{12.5f,197},{25,153},{37.5f,128},{50,103},{62.5f,85},{75,68},{87.5f,51},{100,34}};
    static const Pt curve2_3[] = {{0,75},{12.5f,66},{25,57},{37.5f,48},{50,39},{62.5f,30},{75,21},{87.5f,12},{100,3}};
    static const Pt curve2_4[] = {{0,0},{12.5f,11},{25,23},{37.5f,34},{50,45},{62.5f,56},{75,68},{87.5f,79},{100,90}};
    checkCurve("3-180", readLevelTable, CAL_LEVEL_TABLE, &vdo_fuel180_table_cal, curve2_1, 0.01f);
    checkCurve("240-34", readLevelTable, CAL_LEVEL_TABLE, &vdo_fuel240_table_cal, curve2_2, 0.01f);
    checkCurve("75-3", readLevelTable, CAL_LEVEL_TABLE, &vdo_fuel75_table_cal, curve2_3, 0.01f);
    checkCurve("0-90", readLevelTable, CAL_LEVEL_TABLE, &vdo_fuel90_table_cal, curve2_4, 0.01f);
}

// ---- Jeep service manuals, and the PSI senders (#844) ----

static const float PSI = 0.0689476f;   // the drivers read in bar

// 1993 Cherokee, instrument panel: the oil sender rises with pressure
static void test_jeep_40(void) {
    static const Pt oil[] = {{0,1},{20,23.5f},{40,46},{60,66.5f},{80,87}};
    static const Pt temp[] = {{37.8f,1365},{104.4f,93.5f},{126.7f,55.1f}};
    checkCurve("4.0L oil", readPressureTable, CAL_PRESSURE_TABLE, &jeep40_oil_gauge_cal, oil, 0.001f, PSI);
    checkCurve("4.0L gauge", readThermistorLookup, CAL_THERMISTOR_TABLE, &jeep40_temp_gauge_cal, temp, 0.1f);
}

// Renix manual, in F there
static void test_jeep_renix(void) {
    static const Pt pts[] = {{-40,100700},{-17.8f,25000},{-6.7f,13500},{4.4f,7500},{21.1f,3400},{37.8f,1600},{71.1f,450},{100,185}};
    checkCurve("Renix", readThermistorSteinhart, CAL_THERMISTOR_STEINHART, &renix_cts_cal, pts, 0.8f);
}

// Smiths' own points, and a seller's figures for the GTR101, the same sender
static void test_smiths_tt6811(void) {
    static const Pt smiths[] = {{70,128},{80,92},{90,70},{100,50},{110,38},{120,30}};
    static const Pt gtr101[] = {{2.5f,2090},{52,234},{65,149},{75.5f,108},{82.3f,86},{84.3f,81},{99,52}};
    checkCurve("TT6811", readThermistorLookup, CAL_THERMISTOR_TABLE, &smiths_tt6811_temp_cal, smiths, 0.01f);
    checkCurve("GTR101", readThermistorLookup, CAL_THERMISTOR_TABLE, &smiths_tt6811_temp_cal, gtr101, 0.8f);
}

static void test_psi_senders_read_bar(void) {
    static const Pt thin[] = {{80,9},{60,14},{40,23},{20,33},{0,70}};
    static const Pt deep[] = {{80,33.5f},{60,67},{40,103},{20,153},{0,240}};
    static const Pt smiths[] = {{80,20},{40,130},{0,240}};
    static const Pt sw[] = {{80,33.5f},{40,136.8f},{0,240}};
    checkCurve("CJ thin", readPressureTable, CAL_PRESSURE_TABLE, &jeep_cj_oil_thin_cal, thin, 0.001f, PSI);
    checkCurve("CJ deep", readPressureTable, CAL_PRESSURE_TABLE, &jeep_cj_oil_deep_cal, deep, 0.001f, PSI);
    checkCurve("Smiths", readPressureTable, CAL_PRESSURE_TABLE, &smiths_oil_bp_cal, smiths, 0.001f, PSI);
    checkCurve("Stewart-Warner", readPressureTable, CAL_PRESSURE_TABLE, &sw_oil_pressure_cal, sw, 0.001f, PSI);
}

// The generic NTC reads with the method its calibration uses (#824). The two
// calibrations here give clearly different temperatures at 2000 ohms.
static void test_generic_ntc_uses_the_chosen_method(void) {
    Input in;
    memset(&in, 0, sizeof(in));
    in.pin = 14;
    in.flags.useCustomCalibration = true;
    nextOhms = 2000.0f;

    in.calibrationType = CAL_THERMISTOR_BETA;
    in.customCalibration.beta = {2490.0f, 3500.0f, 2000.0f, 40.0f};   // 2000 ohms at 40 C
    readThermistorNtc(&in);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 40.0f, in.value);

    in.calibrationType = CAL_THERMISTOR_STEINHART;
    in.customCalibration.steinhart = {2490.0f, 1.129241e-3f, 2.341077e-4f, 8.775468e-8f};
    readThermistorNtc(&in);
    const float viaSteinhart = in.value;
    readThermistorSteinhart(&in);
    TEST_ASSERT_EQUAL_FLOAT(in.value, viaSteinhart);
    TEST_ASSERT_TRUE(viaSteinhart > 60.0f && viaSteinhart < 70.0f);

    // Nothing entered: the typical 10k sensor, 25 C at 10k
    memset(&in, 0, sizeof(in));
    in.pin = 14;
    in.calibrationType = CAL_THERMISTOR_BETA;
    nextOhms = 10000.0f;
    readThermistorNtc(&in);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 25.0f, in.value);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_vdo_temperature);
    RUN_TEST(test_vdo_catalogue_tables);
    RUN_TEST(test_vdo_other_temperature_senders);
    RUN_TEST(test_other_pressure_senders);
    RUN_TEST(test_vdo_pressure);
    RUN_TEST(test_custom_polynomial_shapes);
    RUN_TEST(test_vdo_fuel_level);
    RUN_TEST(test_jeep_40);
    RUN_TEST(test_jeep_renix);
    RUN_TEST(test_smiths_tt6811);
    RUN_TEST(test_psi_senders_read_bar);
    RUN_TEST(test_mpx4250ap);
    RUN_TEST(test_mpx5700ap);
    RUN_TEST(test_no_signal_is_nan);
    RUN_TEST(test_generic_ntc_uses_the_chosen_method);
    return UNITY_END();
}
