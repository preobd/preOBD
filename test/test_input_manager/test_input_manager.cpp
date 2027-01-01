// Native unit test: setInputApplication()'s admission contract
// (src/inputs/input_manager.cpp).
//
// The property under test is the one documented on the declaration in
// input_manager.h: a REFUSED setInputApplication() changes nothing at all.
// Three issues live here:
//   #361/#353 — a refused NEW input used to leave an enabled slot behind with a
//               null readFunction, which updateSensors() then dispatched into.
//   #364      — a refused EXISTING input used to keep the new application's
//               units/PID/names and, worse, was force-ENABLED by the refusal.
//   #363      — the JSON import path never even looked at the return value.
//
// input_manager.cpp compiles on the host essentially unchanged: the registries
// it reads (APPLICATION_PRESETS / SENSOR_LIBRARY, defined in their own .cpp
// per #400) are PROGMEM tables that the stub turns into plain RAM. What it
// needs from the rest of the
// firmware comes from test/stubs/firmware_stubs.h — a null msg sink
// (so every msg.control print is a no-op), a test-settable
// isPinAvailable(), and no-op bodies for the sensor read/init functions the
// library tables point at (referenced as data, so -dead_strip can't drop them).
//
// Calibration round-trip coverage for the same import path lives next door in
// test_json_calibration (#373).
#include <unity.h>
#include <Arduino.h>
#include <string.h>

// The CAN_IMPORT sensor is only in the registry with INCLUDE_CAN (#496 tests
// build CAN inputs). Its read function is never called here.
#define INCLUDE_CAN 1
struct Input;
void readCANSensor(Input*) {}

// SENSOR_LIBRARY / UNITS_REGISTRY / APPLICATION_PRESETS are now defined in
// their own .cpp (#400), not inline in the header — pull the data in.
// SENSOR_CATEGORIES too (missed by #400, fixed separately) — pull it in.
#include "../../src/sensors/sensor_library.cpp"
#include "../../src/sensors/sensor_library/sensor_categories.cpp"
#include "../../src/sensors/units_registry.cpp"
#include "../../src/sensors/application_presets.cpp"
#include "../../src/inputs/input_manager.cpp"
#include "../../src/config/input_store.cpp"   // EEPROM persistence, split out by #402 step 2
#include "../../src/outputs/table/output_table.cpp"   // the stored outputs (#612)
#include "../../src/inputs/calibration_apply.cpp"
#include "../../src/inputs/measurement_compat.cpp"
#include "../../src/sensors/can_sensor_library/standard_pids.cpp"  // PID table (#509)
#include "../../src/sensors/can_sensor_library/obd_output_pids.cpp"  // obdLengthFor (#516)
#include "../../src/outputs/formats/field_encode.cpp"
#include "../../src/outputs/formats/obd_encode.cpp"                       // obdInputAnswerable
#include "../../src/outputs/formats/obd_query.cpp"                        // PID table (#528)
// obd_query's sensor-answer path; these tests only reach the table and the
// fixed answers, so the real encoder (and its unit-conversion deps) stays out
uint8_t obdBuildAnswer(const Input&, uint8_t*) { return 0; }
// obdQuery_markStale() also marks the PREOBD input map stale (can_layout_output.cpp)
void canLayoutMarkStale() {}
#include "../../src/config/json_config.cpp"
#include "../../src/buses/pinctrl/pin_label.cpp"   // exportInputToJSON (#499 round trip)
#include "../../src/console/diag_classify.cpp"     // DIAG INPUTS classes (#746)

// Firmware symbols input_manager.cpp / json_config.cpp expect from other TUs
// (shared with test_json_calibration).
#include "../stubs/firmware_stubs.h"

// ---------------------------------------------------------------------------
// Fixture
// ---------------------------------------------------------------------------

void setUp(void) {
    memset(g_pinReserved, 0, sizeof(g_pinReserved));
    for (uint8_t i = 0; i < MAX_INPUTS; i++) {
        memset(&inputs[i], 0, sizeof(Input));
        inputs[i].pin = 0xFF;
    }
    numActiveInputs = 0;
    // This suite drives inputs[] directly rather than through
    // initInputManager(), so tell inputHoldsPin() (#385) inputs[] is the live
    // table — otherwise it would fall back to the (here, blank) EEPROM scan
    // and every input-vs-input conflict check below would go silently inert.
    inputsTableIsLive = true;
    // Factory SYSTEM UNITS (system_config.cpp) — some tests change them
    systemConfig.defaultTempUnits  = getUnitsIndexByName(DEFAULT_TEMPERATURE_UNITS);
    systemConfig.defaultPressUnits = getUnitsIndexByName(DEFAULT_PRESSURE_UNITS);
    systemConfig.defaultElevUnits  = getUnitsIndexByName(DEFAULT_ELEVATION_UNITS);
    systemConfig.defaultSpeedUnits = getUnitsIndexByName(DEFAULT_SPEED_UNITS);
    // Pins 0..99 read analog: an analog sensor fits any pin these tests use
    // (#740). A test that needs a pin with no ADC narrows this.
    g_stubAnalogFirst = 0;
    g_stubAnalogCount = 100;
    g_stubDigitalPinMax = 0xFF;   // every real pin does digital I/O (#744)
}
void tearDown(void) {}

static uint8_t appCHT()  { return getApplicationIndexByName("CHT"); }
static uint8_t appOIL_P(){ return getApplicationIndexByName("OIL_PRESSURE"); }

static uint8_t occupiedSlots() {
    uint8_t n = 0;
    for (uint8_t i = 0; i < MAX_INPUTS; i++) if (inputs[i].pin != 0xFF) n++;
    return n;
}

// ---------------------------------------------------------------------------
// Sanity: the registries really are reachable on the host.
// ---------------------------------------------------------------------------

static void test_registry_available(void) {
    TEST_ASSERT_NOT_EQUAL(0, appCHT());
    TEST_ASSERT_NOT_EQUAL(0, appOIL_P());
    TEST_ASSERT_NOT_EQUAL(appCHT(), appOIL_P());
}

static void test_accepts_a_valid_new_input(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    Input* in = getInputByPin(4);
    TEST_ASSERT_NOT_NULL(in);
    TEST_ASSERT_TRUE(in->flags.isEnabled);
    TEST_ASSERT_NOT_NULL(in->readFunction);
    TEST_ASSERT_EQUAL_UINT8(1, occupiedSlots());
    TEST_ASSERT_EQUAL_UINT8(1, numActiveInputs);
}

// ---------------------------------------------------------------------------
// #361/#353 — a refused NEW input must leave no slot behind at all.
// ---------------------------------------------------------------------------

static void test_refused_new_input_claims_no_slot(void) {
    g_pinReserved[7] = true;  // pin held by a bus
    TEST_ASSERT_FALSE(setInputApplication(7, appCHT()));
    TEST_ASSERT_NULL(getInputByPin(7));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    TEST_ASSERT_EQUAL_UINT8(0, numActiveInputs);
    // Nothing enabled, and nothing enabled without a readFunction (the #361
    // fault updateSensors() dispatched into).
    for (uint8_t i = 0; i < MAX_INPUTS; i++) {
        TEST_ASSERT_FALSE(inputs[i].flags.isEnabled);
    }
}

// ---------------------------------------------------------------------------
// #364 — a refused EXISTING input must be byte-for-byte unchanged.
// ---------------------------------------------------------------------------

static void test_refused_existing_input_is_byte_identical(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));

    // The operator has since customised the input; capture the whole slot.
    Input* in = getInputByPin(4);
    in->unitsIndex = 3;
    in->obd2pid = 0x5C;
    in->obd2length = 2;
    in->flags.useCustomCalibration = true;
    in->routeMask = 0x02;
    Input before = *in;

    // Now the pin gets reserved out from under it and a re-application is tried.
    g_pinReserved[4] = true;
    TEST_ASSERT_FALSE(setInputApplication(4, appOIL_P()));

    Input* after = getInputByPin(4);
    TEST_ASSERT_NOT_NULL(after);
    TEST_ASSERT_EQUAL_INT(0, memcmp(&before, after, sizeof(Input)));
    TEST_ASSERT_EQUAL_UINT8(1, numActiveInputs);
}

// The sharpest form of #364: the refusal used to *assign* isEnabled = true, so
// a rejected SET could start reads on a disabled input sitting on a bus pin.
static void test_refused_existing_input_stays_disabled(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    Input* in = getInputByPin(4);
    in->flags.isEnabled = false;

    g_pinReserved[4] = true;
    TEST_ASSERT_FALSE(setInputApplication(4, appOIL_P()));

    TEST_ASSERT_FALSE(getInputByPin(4)->flags.isEnabled);
}

// A refusal for the *conflict* reason (another enabled input already holds the
// pin) must be just as clean — different validator branch, same contract.
// The target of the re-application is the FIRST slot on the pin; a second,
// enabled slot squatting on the same pin is what the conflict scan trips over.
static void test_refused_on_pin_conflict_leaves_target_intact(void) {
    TEST_ASSERT_TRUE(setInputApplication(5, appCHT()));    // slot 0, pin 5
    TEST_ASSERT_TRUE(setInputApplication(6, appOIL_P()));  // slot 1, pin 6
    inputs[1].pin = 5;  // squatter: enabled, same pin, different slot

    Input before = inputs[0];
    TEST_ASSERT_FALSE(setInputApplication(5, appOIL_P()));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&before, &inputs[0], sizeof(Input)));
}

// An unknown application index is refused before anything is touched too.
static void test_refused_bad_application_claims_no_slot(void) {
    TEST_ASSERT_FALSE(setInputApplication(9, 250));
    TEST_ASSERT_NULL(getInputByPin(9));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    TEST_ASSERT_EQUAL_UINT8(0, numActiveInputs);
}

// A successful re-application still does its job (guards against "fix" by
// simply refusing to update existing inputs).
static void test_successful_reapplication_updates_existing_input(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    Input* in = getInputByPin(4);
    TEST_ASSERT_EQUAL_UINT8(appOIL_P(), in->applicationIndex);
    TEST_ASSERT_EQUAL_UINT8(1, occupiedSlots());
    TEST_ASSERT_EQUAL_UINT8(1, numActiveInputs);
}

// ---------------------------------------------------------------------------
// #383 — sensor/application measurement-type compatibility is enforced from
// setInputApplication()/setInputSensor()'s admission phase, so every writer
// that routes through them agrees: the CLI's combined syntax, its two-step
// form, and JSON import.
// ---------------------------------------------------------------------------

// The CLI's two-step form: SET <pin> APPLICATION <x> (ok) then
// SET <pin> SENSOR <y> where y measures something else. Before #383,
// set_application() ran no compatibility check at all and setInputSensor()
// only checked that the sensor index resolved -- this combination was
// silently accepted.
//
// MUTANT TARGET: removing the sensorMatchesApplication() call from
// setInputSensor()'s admission phase (input_manager.cpp) must fail this test.
static void test_two_step_refuses_measurement_type_mismatch(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));  // CHT -> MEASURE_TEMPERATURE
    Input* before = getInputByPin(4);
    Input snapshot = *before;

    uint8_t pressureSensor = getSensorIndexByName("MPX4250AP");  // MEASURE_PRESSURE
    TEST_ASSERT_NOT_EQUAL(0, pressureSensor);

    TEST_ASSERT_FALSE(setInputSensor(4, pressureSensor));

    // Refused: the input must be byte-identical to before the attempt (still
    // on the CHT preset's own sensor), not half-switched to the pressure part.
    Input* after = getInputByPin(4);
    TEST_ASSERT_NOT_NULL(after);
    TEST_ASSERT_EQUAL_INT(0, memcmp(&snapshot, after, sizeof(Input)));
}

// A matching sensor of the SAME measurement type is still accepted -- the
// gate must not become "no sensor override ever succeeds".
static void test_two_step_accepts_matching_measurement_type(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    uint8_t otherTempSensor = getSensorIndexByName("MAX31855");  // also MEASURE_TEMPERATURE
    TEST_ASSERT_NOT_EQUAL(0, otherTempSensor);
    TEST_ASSERT_TRUE(setInputSensor(4, otherTempSensor));
    TEST_ASSERT_EQUAL_UINT8(otherTempSensor, getInputByPin(4)->sensorIndex);
}

// ---------------------------------------------------------------------------
// #363 — importInputFromJSON() must honour the refusal.
//
// The import path used to claim the slot itself (`inputs[idx].pin = pin`),
// which hid the record from setInputApplication()'s new-input branch, and then
// dropped the return value so setInputSensor() finished building an input the
// validator had refused — leaving a live readFunction driving a bus pin.
// ---------------------------------------------------------------------------

// Minimal runtime-schema record, matching what SYSTEM DUMP JSON emits.
static void makeInputRecord(JsonObject& o, uint8_t idx, uint8_t pin) {
    o["idx"] = idx;
    o["pin"] = pin;
    o["app"] = "CHT";
    o["sensor"] = "MAX6675";
    o["units"] = "CELSIUS";
    o["enabled"] = true;
}

static void test_json_import_accepts_a_valid_record(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    makeInputRecord(o, 0, 4);

    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    Input* in = getInputByPin(4);
    TEST_ASSERT_NOT_NULL(in);
    TEST_ASSERT_TRUE(in->flags.isEnabled);
    TEST_ASSERT_NOT_NULL(in->readFunction);
}

// #383: JSON IMPORT calls setInputApplication()/setInputSensor() directly
// (json_config.cpp), so it used to pair a pressure sensor with a temperature
// application without complaint. Both functions now share
// sensorMatchesApplication(), so the record is refused -- and, per the
// all-or-nothing import contract, leaves nothing behind.
//
// MUTANT TARGET: removing the sensorMatchesApplication() call from either
// setInputApplication() or setInputSensor()'s admission phase must fail this.
static void test_json_import_refuses_measurement_type_mismatch(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["idx"] = 0;
    o["pin"] = 4;
    o["app"] = "CHT";          // MEASURE_TEMPERATURE
    o["sensor"] = "MPX4250AP"; // MEASURE_PRESSURE
    o["units"] = "CELSIUS";
    o["enabled"] = true;

    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(4));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    TEST_ASSERT_EQUAL_UINT8(0, numActiveInputs);
}

static void test_json_import_refuses_a_bus_reserved_pin(void) {
    g_pinReserved[4] = true;

    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    makeInputRecord(o, 0, 4);

    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    // No input on the reserved pin, and no half-built slot anywhere.
    TEST_ASSERT_NULL(getInputByPin(4));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    for (uint8_t i = 0; i < MAX_INPUTS; i++) {
        TEST_ASSERT_NULL(inputs[i].readFunction);
        TEST_ASSERT_FALSE(inputs[i].flags.isEnabled);
    }
}

// A refused record must not damage the inputs that imported cleanly before it.
// --- the predicate's own contract -------------------------------------------
// Everything above exercises sensorMatchesApplication() through a caller.
// These pin the predicate directly, because its DEFAULT ANSWER is the part a
// future caller inherits, and "compatible" is the wrong default for a
// validator. Note getApplicationExpectedMeasurementType() returns
// MEASURE_TEMPERATURE for an out-of-range index rather than erroring
// (application_presets.h), so a fail-open here would silently compare against
// temperature instead of refusing.

// MUTANT TARGET: change either out-of-range `return false` to `return true`.
static void test_out_of_range_indices_fail_closed(void) {
    TEST_ASSERT_FALSE(sensorMatchesApplication(NUM_SENSORS, 1));
    TEST_ASSERT_FALSE(sensorMatchesApplication(1, NUM_APPLICATION_PRESETS));
    TEST_ASSERT_FALSE(sensorMatchesApplication(0xFF, 0xFF));
}

// The other half of the contract: "nothing paired yet" is a real match, not an
// unknown, and must keep passing -- a blanket fail-closed would break every
// caller that legitimately holds an unset sensor or application.
static void test_unset_indices_are_compatible(void) {
    TEST_ASSERT_TRUE(sensorMatchesApplication(0, 1));
    TEST_ASSERT_TRUE(sensorMatchesApplication(1, 0));
    TEST_ASSERT_TRUE(sensorMatchesApplication(0, 0));
}

static void test_json_import_refusal_leaves_earlier_records_intact(void) {
    JsonDocument doc;
    JsonObject good = doc.to<JsonObject>();
    makeInputRecord(good, 0, 4);
    TEST_ASSERT_TRUE(importInputFromJSON(good, 0));
    Input before = *getInputByPin(4);

    g_pinReserved[6] = true;
    JsonDocument doc2;
    JsonObject bad = doc2.to<JsonObject>();
    makeInputRecord(bad, 1, 6);
    TEST_ASSERT_FALSE(importInputFromJSON(bad, 1));

    TEST_ASSERT_NULL(getInputByPin(6));
    TEST_ASSERT_EQUAL_UINT8(1, occupiedSlots());
    TEST_ASSERT_EQUAL_INT(0, memcmp(&before, getInputByPin(4), sizeof(Input)));
}

// ---------------------------------------------------------------------------
// #51 (app) — DIVIDER only reaches readLinearSensor(). inputHonorsDivider()
// keys on CAL_LINEAR, which is only correct while the library keeps
// CAL_LINEAR and readLinearSensor paired one-to-one.
// ---------------------------------------------------------------------------

static void test_cal_linear_pairs_with_read_linear_sensor(void) {
    uint8_t linear = 0;
    for (uint8_t i = 0; i < NUM_SENSORS; i++) {
        SensorInfo info;
        loadSensorInfo(getSensorByIndex(i), &info);
        const bool isLinearCal  = info.calibrationType == CAL_LINEAR;
        const bool isLinearRead = info.readFunction == readLinearSensor;
        TEST_ASSERT_EQUAL_MESSAGE(isLinearCal, isLinearRead, info.name);
        if (isLinearCal) linear++;
    }
    TEST_ASSERT_TRUE(linear > 0);
}

static void test_divider_honored_only_by_linear_sensors(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("MPX4250AP")));
    TEST_ASSERT_TRUE(inputHonorsDivider(getInputByPin(4)));

    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("VDO_5BAR")));
    TEST_ASSERT_FALSE(inputHonorsDivider(getInputByPin(4)));

    TEST_ASSERT_FALSE(inputHonorsDivider(nullptr));
}

// A custom CAL profile rewrites input->calibrationType but never the read
// function, and CAL PRESET doesn't restore the type — so the predicate must
// follow the sensor, not that field (PR #459 review).
static void test_divider_follows_sensor_not_custom_cal(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("MPX4250AP")));
    Input* in = getInputByPin(4);
    // #460 made a mismatched profile impossible, so the type can't drift...
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalSteinhart(in, 10000.0f, 1.0e-3f, 2.0e-4f, 1.0e-7f));
    TEST_ASSERT_EQUAL_UINT8(CAL_LINEAR, in->calibrationType);
    TEST_ASSERT_TRUE(inputHonorsDivider(in));

    TEST_ASSERT_TRUE(setInputApplication(5, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(5, getSensorIndexByName("VDO_5BAR")));
    Input* vdo = getInputByPin(5);
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalLinear(vdo, 0.5f, 3.0f, 0.0f, 5.0f));
    // ...and the predicate still follows the sensor even if it did (legacy data).
    vdo->calibrationType = CAL_LINEAR;
    TEST_ASSERT_FALSE(inputHonorsDivider(vdo));
}

// #460: CAL PRESET (clearInputCalibration) restores the sensor's type and
// preset, so the driver's preset branch runs again.
static void test_cal_preset_restores_sensor_type(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("MPX4250AP")));
    Input* in = getInputByPin(4);
    const void* preset = in->presetCalibration;
    in->calibrationType = CAL_THERMISTOR_STEINHART;   // stale, as pre-#460 CLI left it
    in->presetCalibration = nullptr;
    in->flags.useCustomCalibration = true;
    TEST_ASSERT_TRUE(clearInputCalibration(4));
    TEST_ASSERT_EQUAL_UINT8(CAL_LINEAR, in->calibrationType);
    TEST_ASSERT_EQUAL_PTR(preset, in->presetCalibration);
    TEST_ASSERT_FALSE(in->flags.useCustomCalibration);
}

// #460: an override saved with another type than the sensor reads is dropped
// on load instead of being reinterpreted as this type's layout.
static void test_eeprom_load_drops_mismatched_custom_cal(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("MPX4250AP")));
    Input* in = getInputByPin(4);
    in->calibrationType = CAL_THERMISTOR_STEINHART;   // what the old CLI stored
    in->flags.useCustomCalibration = true;
    in->customCalibration.steinhart.bias_resistor = 2200.0f;
    InputEEPROM rec;
    buildInputRecord(*in, rec);
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_FALSE(loaded.flags.useCustomCalibration);
    TEST_ASSERT_EQUAL_UINT8(CAL_LINEAR, loaded.calibrationType);
    TEST_ASSERT_NOT_NULL(loaded.presetCalibration);

    // A matching custom survives.
    in->calibrationType = CAL_LINEAR;
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalLinear(in, 0.5f, 3.0f, 0.0f, 5.0f));
    buildInputRecord(*in, rec);
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_TRUE(loaded.flags.useCustomCalibration);
}

// ---------------------------------------------------------------------------
// #652 — an input lets go of its pin's hardware (a pulse sensor's interrupt)
// before its slot is wiped or its sensor changes. releaseSensorPin() is a
// recording stub here (firmware_stubs.h); the real one detaches only for the
// pulse sensors, keyed on the sensor's init function.
// ---------------------------------------------------------------------------

static void test_clear_releases_the_pin_first(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    g_releasedCount = 0;
    TEST_ASSERT_TRUE(clearInput(4));
    TEST_ASSERT_EQUAL_UINT8(1, g_releasedCount);
    TEST_ASSERT_EQUAL_UINT8(4, g_releasedPins[0]);   // read before the wipe
}

static void test_sensor_change_releases_the_old_sensor(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("MPX4250AP")));
    g_releasedCount = 0;
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("MPX4250AP")));
    TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, g_releasedCount, "same sensor: nothing to release");
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("GENERIC_PRESSURE_150PSI")));
    TEST_ASSERT_EQUAL_UINT8(1, g_releasedCount);
}

static void test_release_all_skips_empty_slots(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputApplication(5, appCHT()));
    g_releasedCount = 0;
    releaseAllInputPins();
    TEST_ASSERT_EQUAL_UINT8(2, g_releasedCount);
}

// ---------------------------------------------------------------------------
// #458 — units must exist and match the input's measurement type.
// ---------------------------------------------------------------------------

static void test_units_strict_lookup(void) {
    TEST_ASSERT_EQUAL_UINT8(UNITS_NOT_FOUND, findUnitsIndexByName("BAAR"));
    TEST_ASSERT_EQUAL_UINT8(UNITS_NOT_FOUND, findUnitsIndexByName(nullptr));
    TEST_ASSERT_EQUAL_UINT8(getUnitsIndexByName("FAHRENHEIT"), findUnitsIndexByName("F"));  // alias
    // The lenient lookup keeps its CELSIUS default for EEPROM/system callers.
    TEST_ASSERT_EQUAL_UINT8(0, getUnitsIndexByName("BAAR"));
}

// Every seed must pass the new check, or SET APPLICATION / an import degrade
// would hand an input units setInputUnits() itself refuses.
static void test_application_default_units_match_their_type(void) {
    for (uint8_t i = 1; i < NUM_APPLICATION_PRESETS; i++) {
        const ApplicationPreset* p = getApplicationByIndex(i);
        TEST_ASSERT_TRUE_MESSAGE(
            unitsMatchMeasurement(READ_APP_DEFAULT_UNITS(p), getApplicationExpectedMeasurementType(i)),
            getApplicationNameByIndex(i));
    }
}

// LIST APPLICATIONS JSON skips an entry with no label, so its clients never
// offer it (ENGINE_RPM and FUEL_PRESSURE were lost that way).
static void test_every_application_has_a_label(void) {
    for (uint8_t i = 1; i < NUM_APPLICATION_PRESETS; i++) {
        TEST_ASSERT_NOT_NULL_MESSAGE(READ_APP_LABEL(getApplicationByIndex(i)),
                                     getApplicationNameByIndex(i));
    }
}

static void test_set_units_refuses_unknown_and_wrong_type(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("MPX4250AP")));
    Input* in = getInputByPin(4);
    const uint8_t before = in->unitsIndex;

    TEST_ASSERT_FALSE(setInputUnits(4, UNITS_NOT_FOUND));
    TEST_ASSERT_FALSE(setInputUnits(4, findUnitsIndexByName("F")));   // temperature on pressure
    TEST_ASSERT_EQUAL_UINT8(before, in->unitsIndex);                   // refusal changes nothing

    TEST_ASSERT_TRUE(setInputUnits(4, findUnitsIndexByName("PSI")));
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("PSI"), in->unitsIndex);
}

// The one PERCENT unit is tagged HUMIDITY but is also what PERCENT inputs
// display in; nothing else crosses families. DIGITAL has STATE (#729).
static void test_percent_family_shares_the_percent_unit(void) {
    const uint8_t pct = findUnitsIndexByName("PERCENT");
    TEST_ASSERT_NOT_EQUAL(UNITS_NOT_FOUND, pct);
    TEST_ASSERT_TRUE(unitsMatchMeasurement(pct, MEASURE_HUMIDITY));
    TEST_ASSERT_TRUE(unitsMatchMeasurement(pct, MEASURE_PERCENT));
    TEST_ASSERT_FALSE(unitsMatchMeasurement(pct, MEASURE_DIGITAL));
    TEST_ASSERT_FALSE(unitsMatchMeasurement(pct, MEASURE_PRESSURE));
    TEST_ASSERT_FALSE(unitsMatchMeasurement(findUnitsIndexByName("VOLTS"), MEASURE_PERCENT));
}

// A float switch's 0/1 has its own unit, not PERCENT (#729), and both level
// applications default to it.
static void test_state_unit_is_digitals_own(void) {
    const uint8_t state = findUnitsIndexByName("STATE");
    TEST_ASSERT_NOT_EQUAL(UNITS_NOT_FOUND, state);
    TEST_ASSERT_TRUE(unitsMatchMeasurement(state, MEASURE_DIGITAL));
    TEST_ASSERT_FALSE(unitsMatchMeasurement(state, MEASURE_PERCENT));
    TEST_ASSERT_FALSE(unitsMatchMeasurement(state, MEASURE_HUMIDITY));
    TEST_ASSERT_TRUE(unitsIsState(state));
    TEST_ASSERT_FALSE(unitsIsState(findUnitsIndexByName("PERCENT")));
    TEST_ASSERT_EQUAL_UINT8(state, defaultUnitsForMeasurement(MEASURE_DIGITAL));
    TEST_ASSERT_EQUAL_UINT8(state, READ_APP_DEFAULT_UNITS(getApplicationByIndex(getApplicationIndexByName("COOLANT_LEVEL"))));
    TEST_ASSERT_EQUAL_UINT8(state, READ_APP_DEFAULT_UNITS(getApplicationByIndex(getApplicationIndexByName("OIL_LEVEL"))));
    // Its symbol is empty, and "" must not resolve to it
    TEST_ASSERT_EQUAL_UINT8(UNITS_NOT_FOUND, findUnitsIndexByNameOrSymbol(""));
    TEST_ASSERT_EQUAL_UINT8(state, findUnitsIndexByNameOrSymbol("STATE"));
}

// A float switch saved with PERCENT (before #729) loads as STATE.
static void test_eeprom_load_moves_percent_float_switch_to_state(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, getApplicationIndexByName("COOLANT_LEVEL")));
    Input* in = getInputByPin(4);
    in->unitsIndex = findUnitsIndexByName("PERCENT");
    InputEEPROM rec;
    buildInputRecord(*in, rec);
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("STATE"), loaded.unitsIndex);
}

// JSON names a unit by its symbol; STATE has none, so it exports its name,
// and that name imports back without a repair.
static void test_json_export_names_the_state_unit(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, getApplicationIndexByName("COOLANT_LEVEL")));
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    exportInputToJSON(o, getInputByPin(4));
    TEST_ASSERT_EQUAL_STRING("STATE", (const char*)o["units"]);
    TEST_ASSERT_EQUAL_STRING("FLOAT_SWITCH_NO", (const char*)o["sensor"]);
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("STATE"),
                            findUnitsIndexByNameOrSymbol((const char*)o["units"]));
}

static void test_json_import_degrades_bad_units_to_app_default(void) {
    const uint8_t chtDefault = READ_APP_DEFAULT_UNITS(getApplicationByIndex(appCHT()));
    const char* bad[] = {"BAAR", "PSI"};  // unknown; wrong type for a temperature input
    for (uint8_t k = 0; k < 2; k++) {
        setUp();
        JsonDocument doc;
        JsonObject o = doc.to<JsonObject>();
        makeInputRecord(o, 0, 4);
        o["units"] = bad[k];
        TEST_ASSERT_TRUE_MESSAGE(importInputFromJSON(o, 0), bad[k]);   // degrade, never reject
        TEST_ASSERT_EQUAL_UINT8_MESSAGE(chtDefault, getInputByPin(4)->unitsIndex, bad[k]);
    }
}

// A record without `units` degrades like a bad one instead of failing.
static void test_json_import_missing_units_uses_app_default(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    makeInputRecord(o, 0, 4);
    o.remove("units");
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_UINT8(READ_APP_DEFAULT_UNITS(getApplicationByIndex(appCHT())), getInputByPin(4)->unitsIndex);
}

// Units saved before #458 could be of another quantity; loading repairs them.
static void test_eeprom_load_repairs_wrong_type_units(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    Input* in = getInputByPin(4);
    in->unitsIndex = findUnitsIndexByName("PSI");   // what the old SET UNITS allowed
    InputEEPROM rec;
    buildInputRecord(*in, rec);
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_EQUAL_UINT8(READ_APP_DEFAULT_UNITS(getApplicationByIndex(appCHT())), loaded.unitsIndex);

    // A valid choice survives the round trip untouched.
    in->unitsIndex = findUnitsIndexByName("F");
    buildInputRecord(*in, rec);
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("F"), loaded.unitsIndex);
}

// #460: every typed profile is refused on an input whose sensor reads another
// type (one mutant per applyCal*() — the review found only 2 of 8 guarded).
// Arguments are all valid, so SENSOR_TYPE is the only possible refusal, and
// the input must be left exactly as it was.
static void test_every_typed_profile_refuses_a_wrong_sensor(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("VDO_5BAR")));   // CAL_PRESSURE_POLYNOMIAL
    Input* poly = getInputByPin(4);
    TEST_ASSERT_TRUE(setInputApplication(5, appOIL_P()));
    TEST_ASSERT_TRUE(setInputSensor(5, getSensorIndexByName("MPX4250AP")));        // CAL_LINEAR
    Input* lin = getInputByPin(5);
    const Input polyBefore = *poly, linBefore = *lin;

    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalSteinhart(lin, 10000.0f, 1.1e-3f, 2.3e-4f, 8.7e-8f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalBeta(lin, 10000.0f, 3950.0f, 10000.0f, 25.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalPressurePoly(lin, 220.0f, 1.0f, 2.0f, 3.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalLinear(poly, 0.5f, 3.0f, 0.0f, 5.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalRpm(lin, 12, 3.0f, 1.0f, 2000, 100, 8000));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalVoltageDivider(lin, 100000.0f, 22000.0f, 1.0f, 0.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalSpeed(lin, 100, 2008, 3.73f, 1.0f, 2000, 300));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalCanImport(lin, 0x7E8, 0x0C, 0, 2, true, 0.25f, 0.0f, 2000));

    TEST_ASSERT_EQUAL_INT(0, memcmp(&polyBefore, poly, sizeof(Input)));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&linBefore, lin, sizeof(Input)));
}

// #464: a sensor that can host a typed custom profile must actually be read,
// or CAL on it configures an input readAllInputs() skips.
static void test_every_calibratable_sensor_has_a_reader(void) {
    for (uint8_t i = 1; i < NUM_SENSORS; i++) {
        SensorInfo info;
        loadSensorInfo(getSensorByIndex(i), &info);
        switch (info.calibrationType) {
            case CAL_THERMISTOR_STEINHART: case CAL_THERMISTOR_BETA: case CAL_LINEAR:
            case CAL_PRESSURE_POLYNOMIAL: case CAL_RPM: case CAL_SPEED: case CAL_COIL:
            case CAL_VOLTAGE_DIVIDER: case CAL_CAN_IMPORT:
                TEST_ASSERT_NOT_NULL_MESSAGE((void*)info.readFunction, info.name);
                break;
            default:
                break;
        }
    }
}

// #465: CAL BIAS on a sensor with no preset seeds the reader's own 10 kΩ NTC
// defaults, not a zeroed (INF) or stale union.
static void test_bias_on_generic_ntc_seeds_defaults(void) {
    const uint8_t app = getApplicationIndexByName("OIL_TEMP");
    TEST_ASSERT_TRUE(setInputApplication(4, app));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("GENERIC_NTC")));
    Input* in = getInputByPin(4);
    in->calibrationType = CAL_THERMISTOR_STEINHART;
    memset(&in->customCalibration, 0x5A, sizeof(in->customCalibration));   // stale garbage
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalBias(in, 4700.0f));
    TEST_ASSERT_EQUAL_FLOAT(4700.0f, in->customCalibration.steinhart.bias_resistor);
    TEST_ASSERT_EQUAL_FLOAT(NTC_DEFAULT_STEINHART_A, in->customCalibration.steinhart.steinhart_a);
    TEST_ASSERT_EQUAL_FLOAT(NTC_DEFAULT_STEINHART_C, in->customCalibration.steinhart.steinhart_c);

    TEST_ASSERT_TRUE(setInputApplication(5, app));
    TEST_ASSERT_TRUE(setInputSensor(5, getSensorIndexByName("GENERIC_NTC")));
    Input* b = getInputByPin(5);
    memset(&b->customCalibration, 0, sizeof(b->customCalibration));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalBias(b, 2200.0f));
    TEST_ASSERT_EQUAL_FLOAT(NTC_DEFAULT_BETA, b->customCalibration.beta.beta);
    TEST_ASSERT_EQUAL_FLOAT(NTC_DEFAULT_R0_OHMS, b->customCalibration.beta.r0);
    TEST_ASSERT_EQUAL_FLOAT(NTC_DEFAULT_T0_C, b->customCalibration.beta.t0);

    // An existing custom profile's coefficients are kept.
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalBeta(b, 10000.0f, 3435.0f, 10000.0f, 25.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalBias(b, 4700.0f));
    TEST_ASSERT_EQUAL_FLOAT(3435.0f, b->customCalibration.beta.beta);
}

// #824: the generic NTC takes a Beta or a Steinhart-Hart profile and can switch
// between them; every other sensor still takes only its own type (#460).
static void test_generic_ntc_takes_either_method(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, getApplicationIndexByName("OIL_TEMP")));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("GENERIC_NTC")));
    Input* in = getInputByPin(4);
    TEST_ASSERT_EQUAL_UINT8(CAL_THERMISTOR_BETA, in->calibrationType);
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalSteinhart(in, 2490.0f, 1.1e-3f, 2.3e-4f, 8.7e-8f));
    TEST_ASSERT_EQUAL_UINT8(CAL_THERMISTOR_STEINHART, in->calibrationType);
    // BIAS changes the method in use, and leaves its coefficients
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalBias(in, 4700.0f));
    TEST_ASSERT_EQUAL_FLOAT(4700.0f, in->customCalibration.steinhart.bias_resistor);
    TEST_ASSERT_EQUAL_FLOAT(1.1e-3f, in->customCalibration.steinhart.steinhart_a);
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalBeta(in, 2490.0f, 3435.0f, 10000.0f, 25.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_THERMISTOR_BETA, in->calibrationType);
    TEST_ASSERT_EQUAL_FLOAT(3435.0f, in->customCalibration.beta.beta);
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalSteinhart(in, 2490.0f, 1.1e-3f, 2.3e-4f, 8.7e-8f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalPressurePoly(in, 100.0f, 1.0f, 2.0f, 3.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalLinear(in, 0.5f, 3.0f, 0.0f, 5.0f));
    TEST_ASSERT_TRUE(clearInputCalibration(4));
    TEST_ASSERT_EQUAL_UINT8(CAL_THERMISTOR_BETA, in->calibrationType);

    TEST_ASSERT_TRUE(setInputApplication(5, getApplicationIndexByName("OIL_TEMP")));
    TEST_ASSERT_TRUE(setInputSensor(5, getSensorIndexByName("VDO_150C")));
    Input* vdo = getInputByPin(5);
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_ERR_SENSOR_TYPE, applyCalBeta(vdo, 100.0f, 3435.0f, 10000.0f, 25.0f));
    TEST_ASSERT_EQUAL_UINT8(CAL_THERMISTOR_STEINHART, vdo->calibrationType);
}

// The method chosen on the generic NTC survives a save and a reboot; a Beta
// override saved on any other NTC sensor is still dropped.
static void test_eeprom_load_keeps_generic_ntc_method(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, getApplicationIndexByName("OIL_TEMP")));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("GENERIC_NTC")));
    Input* in = getInputByPin(4);
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalSteinhart(in, 2490.0f, 1.1e-3f, 2.3e-4f, 8.7e-8f));
    InputEEPROM rec;
    buildInputRecord(*in, rec);
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_TRUE(loaded.flags.useCustomCalibration);
    TEST_ASSERT_EQUAL_UINT8(CAL_THERMISTOR_STEINHART, loaded.calibrationType);
    TEST_ASSERT_EQUAL_FLOAT(1.1e-3f, loaded.customCalibration.steinhart.steinhart_a);

    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("VDO_150C")));
    in->calibrationType = CAL_THERMISTOR_BETA;
    in->flags.useCustomCalibration = true;
    buildInputRecord(*in, rec);
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_FALSE(loaded.flags.useCustomCalibration);
    TEST_ASSERT_EQUAL_UINT8(CAL_THERMISTOR_STEINHART, loaded.calibrationType);
}

// A table sensor's custom bias resistor is an override of one field: its curve
// is still the preset's, so the load must set that too or it reads nothing.
static void test_eeprom_load_keeps_table_with_custom_bias(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, getApplicationIndexByName("OIL_TEMP")));
    TEST_ASSERT_TRUE(setInputSensor(4, getSensorIndexByName("VDO_200C")));
    Input* in = getInputByPin(4);
    TEST_ASSERT_EQUAL_UINT8(CAL_APPLY_OK, applyCalBias(in, 220.0f));
    InputEEPROM rec;
    buildInputRecord(*in, rec);
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_TRUE(loaded.flags.useCustomCalibration);
    TEST_ASSERT_EQUAL_FLOAT(220.0f, loaded.customCalibration.lookup.bias_resistor);
    TEST_ASSERT_EQUAL_PTR(in->presetCalibration, loaded.presetCalibration);
    TEST_ASSERT_NOT_NULL(loaded.presetCalibration);
}

// #824: every sensor says what it is, in a name no other sensor has.
static void test_every_sensor_has_its_own_name_and_a_description(void) {
    for (uint8_t i = 1; i < NUM_SENSORS; i++) {
        SensorInfo a;
        loadSensorInfo(getSensorByIndex(i), &a);
        TEST_ASSERT_TRUE_MESSAGE(a.label != nullptr && a.label[0] != 0, a.name);
        TEST_ASSERT_TRUE_MESSAGE(a.description != nullptr && a.description[0] != 0, a.name);
        for (uint8_t j = i + 1; j < NUM_SENSORS; j++) {
            SensorInfo b;
            loadSensorInfo(getSensorByIndex(j), &b);
            TEST_ASSERT_TRUE_MESSAGE(strcmp(a.label, b.label) != 0, a.label);
        }
    }
}


// ===== #496: an imported OBD-II PID measures what the PID table says =====

// A CAN input as `SET CAN 0x0C` builds it: CAN_IMPORT sensor + custom cal.
static Input* makeCanImport(uint8_t pin, uint8_t pid, float scale) {
    Input* in = createCanImportInput(pin);
    if (in == nullptr) return nullptr;
    if (applyCalCanImport(in, 0x7E8, pid, 0, 2, true, scale, 0.0f, 2000) != CAL_APPLY_OK) return nullptr;
    return in;
}

static void test_can_import_measurement_type(void) {
    TEST_ASSERT_EQUAL_INT(MEASURE_RPM, canImportMeasurementType(0x7E8, 0x0C, MEASURE_TEMPERATURE));
    TEST_ASSERT_EQUAL_INT(MEASURE_SPEED, canImportMeasurementType(0x7E9, 0x0D, MEASURE_TEMPERATURE));
    TEST_ASSERT_EQUAL_INT(MEASURE_PRESSURE, canImportMeasurementType(0x7E8, 0x0B, MEASURE_TEMPERATURE));
    // Not an ECU response ID (custom broadcast), or a PID the table lacks
    TEST_ASSERT_EQUAL_INT(MEASURE_TEMPERATURE, canImportMeasurementType(0x400, 0x0C, MEASURE_TEMPERATURE));
    TEST_ASSERT_EQUAL_INT(MEASURE_TEMPERATURE, canImportMeasurementType(0x7E8, 0xEE, MEASURE_TEMPERATURE));

    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("BAR"), defaultUnitsForMeasurement(MEASURE_PRESSURE));
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("KPH"), defaultUnitsForMeasurement(MEASURE_SPEED));
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("RPM"), defaultUnitsForMeasurement(MEASURE_RPM));
}

// SET UNITS judges an imported RPM input as RPM, and the EEPROM round trip
// keeps both the unit and the measurement type (the OBD output reads it).
static void test_can_import_units_survive_eeprom(void) {
    Input* in = makeCanImport(0xC0, 0x0C, 0.25f);
    TEST_ASSERT_NOT_NULL(in);
    TEST_ASSERT_EQUAL_INT(MEASURE_RPM, inputMeasurementTypeOf(*in));
    TEST_ASSERT_TRUE(setInputUnits(0xC0, findUnitsIndexByName("RPM")));
    TEST_ASSERT_FALSE(setInputUnits(0xC0, findUnitsIndexByName("CELSIUS")));

    InputEEPROM rec;
    buildInputRecord(*in, rec);
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("RPM"), loaded.unitsIndex);
    TEST_ASSERT_EQUAL_INT(MEASURE_RPM, loaded.measurementType);

    // Saved before #496 with the preset's CELSIUS: repaired to the PID's unit type
    in->unitsIndex = findUnitsIndexByName("CELSIUS");
    buildInputRecord(*in, rec);
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("RPM"), loaded.unitsIndex);
}


// #612: routeMask round-trips through the EEPROM record, every bit as stored
static void test_route_mask_survives_eeprom(void) {
    Input* in = makeCanImport(0xC2, 0x0C, 1.0f);
    TEST_ASSERT_NOT_NULL(in);
    in->routeMask = (uint8_t)((1u << 2) | (1u << 4) | (1u << 5));
    InputEEPROM rec;
    buildInputRecord(*in, rec);
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_EQUAL_HEX8((1u << 2) | (1u << 4) | (1u << 5),
                           loaded.routeMask);
    freeInputSlot(0xC2);
}

// #499: a CAN input (app NONE + CAN_IMPORT) survives SYSTEM DUMP JSON ->
// JSON IMPORT with its calibration and units; import used to reject app NONE.
static void test_json_import_restores_can_input(void) {
    Input* in = makeCanImport(0xC1, 0x0D, 1.0f);
    TEST_ASSERT_NOT_NULL(in);
    TEST_ASSERT_TRUE(setInputUnits(0xC1, findUnitsIndexByName("MPH")));
    in->flags.isEnabled = true;
    const CANSensorCalibration before = in->customCalibration.can;

    // Through text, as SYSTEM DUMP JSON -> JSON IMPORT does: float params are
    // exported as serialized() raw text and only parse back as numbers.
    JsonDocument out;
    JsonObject e = out.to<JsonObject>();
    exportInputToJSON(e, in);
    char text[1024];
    serializeJson(out, text, sizeof(text));
    freeInputSlot(0xC1);
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, text));
    JsonObject o = doc.as<JsonObject>();

    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    Input* back = getInputByPin(0xC1);
    TEST_ASSERT_NOT_NULL(back);
    TEST_ASSERT_EQUAL_UINT8(0, back->applicationIndex);
    TEST_ASSERT_EQUAL_UINT8(getSensorIndexByName("CAN_IMPORT"), back->sensorIndex);
    TEST_ASSERT_TRUE(back->flags.useCustomCalibration);
    TEST_ASSERT_EQUAL_INT(CAL_CAN_IMPORT, back->calibrationType);
    const CANSensorCalibration& after = back->customCalibration.can;   // fieldwise: struct has padding
    TEST_ASSERT_EQUAL_HEX16(before.source_can_id, after.source_can_id);
    TEST_ASSERT_EQUAL_HEX8(before.source_pid, after.source_pid);
    TEST_ASSERT_EQUAL_UINT8(before.data_offset, after.data_offset);
    TEST_ASSERT_EQUAL_UINT8(before.data_length, after.data_length);
    TEST_ASSERT_EQUAL(before.is_big_endian, after.is_big_endian);
    TEST_ASSERT_EQUAL_FLOAT(before.scale_factor, after.scale_factor);
    TEST_ASSERT_EQUAL_FLOAT(before.offset, after.offset);
    TEST_ASSERT_EQUAL_UINT16(before.timeout_ms, after.timeout_ms);
    TEST_ASSERT_EQUAL_UINT8(findUnitsIndexByName("MPH"), back->unitsIndex);
    TEST_ASSERT_EQUAL_INT(MEASURE_SPEED, back->measurementType);
    TEST_ASSERT_TRUE(back->flags.isEnabled);

    // Importing over the existing CAN input replaces it in place, and does not
    // keep an OBD output PID the record doesn't carry
    back->obd2pid = 0x0D;
    back->obd2length = 1;
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_PTR(back, getInputByPin(0xC1));
    TEST_ASSERT_EQUAL_UINT8(0, back->obd2pid);

    // "none" is the same application as "NONE" (registry lookups ignore case)
    o["app"] = "none";
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
}

// App NONE is only a CAN import's shape: on a physical pin, or with an
// unknown app name, the record is still refused.
static void test_json_import_refuses_app_none_elsewhere(void) {
    Input* in = makeCanImport(0xC2, 0x0C, 0.25f);
    TEST_ASSERT_NOT_NULL(in);
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    exportInputToJSON(o, in);
    freeInputSlot(0xC2);

    o["pin"] = 4;                       // a physical pin
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(4));

    o["pin"] = 0xC2;
    o["app"] = "NOT_AN_APP";            // resolves to 0 too, but is a typo
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(0xC2));
}

// #501: a CAN input gets the defaults every new input gets from
// setInputApplication() — before, SET CAN left routeMask 0 (no CAN,
// RealDash, serial or SD output) and display off.
static void test_can_import_input_gets_new_input_defaults(void) {
    Input* in = createCanImportInput(0xC3);
    TEST_ASSERT_NOT_NULL(in);
    TEST_ASSERT_EQUAL_HEX8(ROUTE_MASK_ALL, in->routeMask);
    TEST_ASSERT_TRUE(in->flags.display);
    TEST_ASSERT_TRUE(in->flags.isEnabled);
    TEST_ASSERT_FALSE(in->flags.alarm);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, in->divider_ratio);
    TEST_ASSERT_EQUAL_UINT8(0, in->applicationIndex);
    TEST_ASSERT_EQUAL_UINT8(getSensorIndexByName("CAN_IMPORT"), in->sensorIndex);
    TEST_ASSERT_EQUAL_INT(CAL_CAN_IMPORT, in->calibrationType);

    // Rebuilding over an existing input resets it to that shape in place
    in->routeMask = 0;
    in->obd2pid = 0x0C;
    TEST_ASSERT_EQUAL_PTR(in, createCanImportInput(0xC3));
    TEST_ASSERT_EQUAL_HEX8(ROUTE_MASK_ALL, in->routeMask);
    TEST_ASSERT_EQUAL_UINT8(0, in->obd2pid);
}

// #502: a sensor/application mismatch imported over an EXISTING input used to
// commit the new application (setInputApplication) and then fail in
// setInputSensor, leaving the input half-rewritten. It must be refused before
// the first write and leave the input byte-identical.
static void test_json_import_mismatch_leaves_existing_input_intact(void) {
    TEST_ASSERT_TRUE(setInputApplication(4, appOIL_P()));
    const Input before = *getInputByPin(4);

    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["idx"] = 0;
    o["pin"] = 4;
    o["app"] = "CHT";          // MEASURE_TEMPERATURE
    o["sensor"] = "MPX4250AP"; // MEASURE_PRESSURE
    o["units"] = "CELSIUS";
    o["enabled"] = true;

    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&before, getInputByPin(4), sizeof(Input)));
}


// #528, #612: an input's route to the OBD output decides whether OBD-II tools
// on CAN get it at all. Off -> neither answered nor advertised; a second input
// on the same PID then takes it.
static void rpmInput(uint8_t slot, uint8_t pin, bool canOn) {
    Input* in = &inputs[slot];
    in->pin = pin;
    in->flags.isEnabled = true;
    in->obd2pid = 0x0C;
    in->measurementType = MEASURE_RPM;
    in->routeMask = canOn ? ROUTE_MASK_ALL : (ROUTE_MASK_ALL & ~(1 << 0));
}
static bool bitmapHas0C() {
    uint8_t bitmap[4];
    obdQuery_getSupportedPIDBitmap(bitmap, 0x00, 0);
    return bitmap[1] & 0x10;   // PID 0x0C: byte 1 (PIDs 0x09-0x10), bit 4
}
static void test_can_toggle_gates_obd_answers(void) {
    rpmInput(0, 10, true);
    obdQuery_buildLookupTable();
    TEST_ASSERT_EQUAL_PTR(&inputs[0], obdQuery_findByPID(0x0C, 0));
    TEST_ASSERT_TRUE(bitmapHas0C());

    inputs[0].routeMask &= ~(1 << 0);
    obdQuery_buildLookupTable();
    TEST_ASSERT_NULL(obdQuery_findByPID(0x0C, 0));
    TEST_ASSERT_FALSE(bitmapHas0C());

    rpmInput(1, 11, true);                 // same PID, toggle on: it answers now
    obdQuery_buildLookupTable();
    TEST_ASSERT_EQUAL_PTR(&inputs[1], obdQuery_findByPID(0x0C, 0));

    inputs[0].routeMask |= (1 << 0);   // first one back: first wins again
    obdQuery_buildLookupTable();
    TEST_ASSERT_EQUAL_PTR(&inputs[0], obdQuery_findByPID(0x0C, 0));
}


// #612 phase 2a (found with Torque): an input added after the table was built
// is answered once the configuration has changed (the CLI's CONFIG gate marks
// the table stale), without a SAVE or reboot rebuilding it
static void test_a_stale_pid_table_rebuilds_on_the_next_request(void) {
    obdQuery_buildLookupTable();               // nothing routed yet
    rpmInput(0, 10, true);
    inputs[0].routeMask = (uint8_t)(1u << 5);
    TEST_ASSERT_NULL(obdQuery_findByPID(0x0C, 5));   // stale table
    obdQuery_markStale();
    TEST_ASSERT_EQUAL_PTR(&inputs[0], obdQuery_findByPID(0x0C, 5));
    uint8_t bitmap[4];
    obdQuery_getSupportedPIDBitmap(bitmap, 0x00, 5);
    TEST_ASSERT_TRUE(bitmap[1] & 0x10);        // PID 0x0C listed as supported
}

// #612: each responder answers the inputs routed to it. OBD (CAN), ELM327 on
// a serial port and ELM327 over BLE have a bit each.
static void test_obd_and_elm327_answer_their_own_routes(void) {
    rpmInput(0, 10, true);
    inputs[0].routeMask = (uint8_t)(1u << 4);   // ELM327 only
    obdQuery_buildLookupTable();
    TEST_ASSERT_NULL(obdQuery_findByPID(0x0C, 0));
    TEST_ASSERT_EQUAL_PTR(&inputs[0], obdQuery_findByPID(0x0C, 4));
    TEST_ASSERT_NULL(obdQuery_findByPID(0x0C, 5));   // BLE has its own bit
    inputs[0].routeMask |= (uint8_t)(1u << 5);
    TEST_ASSERT_EQUAL_PTR(&inputs[0], obdQuery_findByPID(0x0C, 5));
    uint8_t bitmap[4];
    obdQuery_getSupportedPIDBitmap(bitmap, 0x00, 0);
    TEST_ASSERT_FALSE(bitmap[1] & 0x10);
    obdQuery_getSupportedPIDBitmap(bitmap, 0x00, 4);
    TEST_ASSERT_TRUE(bitmap[1] & 0x10);

    inputs[0].routeMask = 0;                                  // routed nowhere
    TEST_ASSERT_NULL(obdQuery_findByPID(0x0C, 4));
    TEST_ASSERT_NULL(obdQuery_findByPID(0x0C, 5));

    // Two inputs on one PID: each responder takes the first routed to it
    rpmInput(1, 11, true);
    inputs[0].routeMask = (uint8_t)(1u << 4);
    inputs[1].routeMask = (uint8_t)(1u << 0);
    obdQuery_buildLookupTable();
    TEST_ASSERT_EQUAL_PTR(&inputs[1], obdQuery_findByPID(0x0C, 0));
    TEST_ASSERT_EQUAL_PTR(&inputs[0], obdQuery_findByPID(0x0C, 4));
}

// #528: PID 01 and the no-codes modes answer for a car with no ECU, whatever
// its inputs, and PID 01 is always in the 0x00 bitmap
static void test_fixed_obd_answers(void) {
    uint8_t out[OBD_ANSWER_MAX];
    uint8_t n = 0;
    obdQuery_buildLookupTable();                 // no inputs at all
    TEST_ASSERT_TRUE(obdQuery_resolve(0x01, 0x01, out, &n, 0));
    const uint8_t pid01[] = {0x41, 0x01, 0x00, 0x00, 0x00, 0x00};
    TEST_ASSERT_EQUAL_UINT8(6, n);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(pid01, out, 6);
    const uint8_t modes[] = {0x03, 0x07, 0x0A};
    for (uint8_t m : modes) {
        TEST_ASSERT_TRUE(obdQuery_resolve(m, 0x00, out, &n, 0));
        TEST_ASSERT_EQUAL_UINT8(2, n);
        TEST_ASSERT_EQUAL_HEX8(m + 0x40, out[0]);
        TEST_ASSERT_EQUAL_HEX8(0x00, out[1]);       // no codes
    }
    TEST_ASSERT_FALSE(obdQuery_resolve(0x09, 0x02, out, &n, 0));   // VIN: not answered
    TEST_ASSERT_FALSE(obdQuery_resolve(0x04, 0x00, out, &n, 0));   // clear codes: not answered
    uint8_t bitmap[4];
    obdQuery_getSupportedPIDBitmap(bitmap, 0x00, 0);
    TEST_ASSERT_EQUAL_HEX8(0x80, bitmap[0]);                    // PID 01 only
    obdQuery_getSupportedPIDBitmap(bitmap, 0x20, 0);
    TEST_ASSERT_EQUAL_HEX8(0x00, bitmap[0]);                    // not in later ranges
}

// ---------------------------------------------------------------------------
// SYSTEM UNITS: a new input starts in the device default for its quantity.
// Before this the defaults were stored, shown and exported but never read —
// SYSTEM UNITS TEMP F still gave a new CHT input C.
// ---------------------------------------------------------------------------

static uint8_t unitsOf(uint8_t pin) { return getInputByPin(pin)->unitsIndex; }

static void test_factory_units_match_the_presets(void) {
    // An unconfigured board must behave as it did before the defaults were
    // honoured: each preset's own unit wins because the defaults equal it.
    const char* apps[] = { "CHT", "OIL_PRESSURE", "ELEVATION", "VEHICLE_SPEED" };
    for (uint8_t i = 0; i < 4; i++) {
        uint8_t app = getApplicationIndexByName(apps[i]);
        TEST_ASSERT_NOT_EQUAL_MESSAGE(0, app, apps[i]);
        const ApplicationPreset* p = getApplicationByIndex(app);
        TEST_ASSERT_EQUAL_MESSAGE(READ_APP_DEFAULT_UNITS(p),
                                  preferredUnitsForApplication(app), apps[i]);
    }
}

static void test_new_input_takes_the_system_default(void) {
    systemConfig.defaultTempUnits  = getUnitsIndexByName("FAHRENHEIT");
    systemConfig.defaultPressUnits = getUnitsIndexByName("PSI");
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    TEST_ASSERT_TRUE(setInputApplication(5, appOIL_P()));
    TEST_ASSERT_EQUAL(getUnitsIndexByName("FAHRENHEIT"), unitsOf(4));
    TEST_ASSERT_EQUAL(getUnitsIndexByName("PSI"), unitsOf(5));
}

static void test_system_default_leaves_other_quantities_alone(void) {
    // Voltage has no SYSTEM UNITS setting: still the preset's VOLTS
    systemConfig.defaultTempUnits = getUnitsIndexByName("FAHRENHEIT");
    uint8_t app = getApplicationIndexByName("PRIMARY_BATTERY");
    TEST_ASSERT_NOT_EQUAL(0, app);
    TEST_ASSERT_EQUAL(READ_APP_DEFAULT_UNITS(getApplicationByIndex(app)),
                      preferredUnitsForApplication(app));
}

static void test_bad_stored_default_falls_back_to_the_preset(void) {
    // A pressure unit in the temperature slot (corrupt or hand-edited EEPROM)
    // must never reach an input (#458)
    systemConfig.defaultTempUnits = getUnitsIndexByName("PSI");
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    TEST_ASSERT_EQUAL(READ_APP_DEFAULT_UNITS(getApplicationByIndex(appCHT())), unitsOf(4));
    systemConfig.defaultTempUnits = 0xFF;
    TEST_ASSERT_EQUAL(READ_APP_DEFAULT_UNITS(getApplicationByIndex(appCHT())),
                      preferredUnitsForApplication(appCHT()));
}

static void test_preferred_units_keyed_on_what_is_measured(void) {
    // SET CAN <id> <pid> and the #458 repairs know the measured quantity, not
    // an application (a CAN_IMPORT input's app says TEMPERATURE for every PID)
    const uint8_t BAR = getUnitsIndexByName("BAR"), PSI = getUnitsIndexByName("PSI");
    systemConfig.defaultPressUnits = PSI;
    TEST_ASSERT_EQUAL(PSI, preferredUnitsFor(MEASURE_PRESSURE, BAR));
    systemConfig.defaultPressUnits = 0xFF;                       // corrupt
    TEST_ASSERT_EQUAL(BAR, preferredUnitsFor(MEASURE_PRESSURE, BAR));
    // fallback of the wrong quantity too: the registry's first pressure unit
    TEST_ASSERT_EQUAL(defaultUnitsForMeasurement(MEASURE_PRESSURE),
                      preferredUnitsFor(MEASURE_PRESSURE, getUnitsIndexByName("CELSIUS")));
    // no SYSTEM UNITS setting for voltage: the fallback
    const uint8_t V = getUnitsIndexByName("VOLTS");
    TEST_ASSERT_EQUAL(V, preferredUnitsFor(MEASURE_VOLTAGE, V));
}

static void test_json_import_repairs_bad_units_to_the_system_default(void) {
    systemConfig.defaultTempUnits = getUnitsIndexByName("FAHRENHEIT");
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    makeInputRecord(o, 0, 4);
    o["units"] = "XYZ";
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL(getUnitsIndexByName("FAHRENHEIT"), unitsOf(4));
    // a valid unit in the record is the user's and is kept
    o["units"] = "CELSIUS";
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL(getUnitsIndexByName("CELSIUS"), unitsOf(4));
}

// #636: a CAN input with its PID's application (what SET CAN now sets) keeps
// it through SYSTEM DUMP JSON -> JSON IMPORT; one whose application is not
// what the PID measures is refused, new or over an existing input (#502).
static void canRecordText(Input* in, char* text, size_t n) {
    JsonDocument out;
    JsonObject e = out.to<JsonObject>();
    exportInputToJSON(e, in);
    serializeJson(out, text, n);
}

static void test_json_import_keeps_can_application(void) {
    Input* in = makeCanImport(0xC3, 0x0C, 0.25f);
    TEST_ASSERT_NOT_NULL(in);
    in->applicationIndex = APP_ENGINE_RPM;
    char text[1024];
    canRecordText(in, text, sizeof(text));
    TEST_ASSERT_NOT_NULL(strstr(text, "\"app\":\"ENGINE_RPM\""));
    freeInputSlot(0xC3);

    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, text));
    JsonObject o = doc.as<JsonObject>();
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    Input* back = getInputByPin(0xC3);
    TEST_ASSERT_NOT_NULL(back);
    TEST_ASSERT_EQUAL_UINT8(APP_ENGINE_RPM, back->applicationIndex);
    TEST_ASSERT_EQUAL_UINT8(getSensorIndexByName("CAN_IMPORT"), back->sensorIndex);
    TEST_ASSERT_EQUAL_INT(MEASURE_RPM, back->measurementType);
    TEST_ASSERT_EQUAL_UINT8(0, back->obd2pid);   // not re-served by the OBD output

    // Over the existing input: an application of another quantity is refused
    // and the input is left exactly as it was
    o["app"] = "COOLANT_TEMP";
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_PTR(back, getInputByPin(0xC3));
    TEST_ASSERT_EQUAL_UINT8(APP_ENGINE_RPM, back->applicationIndex);
    TEST_ASSERT_EQUAL_HEX8(0x0C, back->customCalibration.can.source_pid);
    freeInputSlot(0xC3);

    // ... and as a new input it leaves nothing behind
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(0xC3));

    // Without its decode a CAN record measures nothing in particular: NONE only
    o["app"] = "ENGINE_RPM";
    o.remove("calibration");
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(0xC3));
    o["app"] = "COOLANT_TEMP";          // the preset's TEMPERATURE must not let it through
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(0xC3));
    // Nor a custom (non-OBD) CAN ID: it has no PID quantity to judge against
    Input* custom = createCanImportInput(0xC5);
    TEST_ASSERT_NOT_NULL(custom);
    TEST_ASSERT_EQUAL_INT(CAL_APPLY_OK, applyCalCanImport(custom, 0x400, 0x05, 0, 1, true, 1.0f, -40.0f, 2000));
    char ctext[1024];
    canRecordText(custom, ctext, sizeof(ctext));
    freeInputSlot(0xC5);
    JsonDocument cdoc;
    TEST_ASSERT_FALSE(deserializeJson(cdoc, ctext));
    JsonObject co = cdoc.as<JsonObject>();
    co["app"] = "COOLANT_TEMP";
    TEST_ASSERT_FALSE(importInputFromJSON(co, 0));
    TEST_ASSERT_NULL(getInputByPin(0xC5));
    co["app"] = "NONE";
    TEST_ASSERT_TRUE(importInputFromJSON(co, 0));
    freeInputSlot(0xC5);
    o["app"] = "NONE";
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    freeInputSlot(0xC3);

    // The CAN shape is still only for CAN pins
    o["app"] = "ENGINE_RPM";
    o["pin"] = 4;
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(4));
}

// CAL CLEAR on a CAN import drops its decode, and with it the PID's application
static void test_clear_calibration_drops_can_application(void) {
    Input* in = makeCanImport(0xC4, 0x05, 1.0f);
    TEST_ASSERT_NOT_NULL(in);
    in->applicationIndex = APP_COOLANT_TEMP;
    TEST_ASSERT_TRUE(clearInputCalibration(0xC4));
    TEST_ASSERT_EQUAL_UINT8(0, in->applicationIndex);
    freeInputSlot(0xC4);
}

// ===== #640: SET CAN:n APPLICATION changes only a CAN import's application =====

static void test_can_import_application_override(void) {
    Input* in = makeCanImport(0xC6, 0x05, 1.0f);
    TEST_ASSERT_NOT_NULL(in);
    in->applicationIndex = APP_COOLANT_TEMP;   // what SET CAN gives 0x05
    TEST_ASSERT_TRUE(isCanImportInput(*in));
    Input before;
    memcpy(&before, in, sizeof(Input));

    // Another temperature: only the application changes (decode, sensor,
    // names, units, OBD PID, route, read function all stay)
    TEST_ASSERT_EQUAL_INT(PID_APP_OK, setCanImportApplication(0xC6, APP_OIL_TEMP));
    before.applicationIndex = APP_OIL_TEMP;
    TEST_ASSERT_EQUAL_MEMORY(&before, in, sizeof(Input));

    // A refusal changes nothing
    TEST_ASSERT_EQUAL_INT(PID_APP_QUANTITY, setCanImportApplication(0xC6, APP_OIL_PRESSURE));
    TEST_ASSERT_EQUAL_MEMORY(&before, in, sizeof(Input));

    // NONE is always allowed
    TEST_ASSERT_EQUAL_INT(PID_APP_OK, setCanImportApplication(0xC6, APP_NONE));
    TEST_ASSERT_EQUAL_UINT8(APP_NONE, in->applicationIndex);
    TEST_ASSERT_TRUE(in->flags.useCustomCalibration);

    // With its decode dropped it measures nothing in particular: NONE only
    TEST_ASSERT_TRUE(clearInputCalibration(0xC6));
    TEST_ASSERT_TRUE(isCanImportInput(*in));
    TEST_ASSERT_EQUAL_INT(PID_APP_NOT_STANDARD, setCanImportApplication(0xC6, APP_COOLANT_TEMP));
    TEST_ASSERT_EQUAL_INT(PID_APP_OK, setCanImportApplication(0xC6, APP_NONE));
    freeInputSlot(0xC6);

    // A custom CAN ID: NONE only (its quantity is the user's, phase 4)
    Input* custom = createCanImportInput(0xC5);
    TEST_ASSERT_NOT_NULL(custom);
    TEST_ASSERT_EQUAL_INT(CAL_APPLY_OK, applyCalCanImport(custom, 0x400, 0x05, 0, 1, true, 1.0f, -40.0f, 2000));
    TEST_ASSERT_EQUAL_INT(PID_APP_NOT_STANDARD, setCanImportApplication(0xC5, APP_COOLANT_TEMP));
    TEST_ASSERT_EQUAL_UINT8(APP_NONE, custom->applicationIndex);
    freeInputSlot(0xC5);

    // Not a CAN import: refused, nothing created
    TEST_ASSERT_EQUAL_INT(PID_APP_NOT_STANDARD, setCanImportApplication(0xC7, APP_COOLANT_TEMP));
    TEST_ASSERT_NULL(getInputByPin(0xC7));
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    TEST_ASSERT_FALSE(isCanImportInput(*getInputByPin(4)));
    TEST_ASSERT_EQUAL_INT(PID_APP_NOT_STANDARD, setCanImportApplication(4, APP_OIL_TEMP));
    TEST_ASSERT_EQUAL_UINT8(appCHT(), getInputByPin(4)->applicationIndex);
}

// The wired-input paths refuse every CAN pin: they dropped the decode, or
// built an analog input on a virtual pin
static void test_can_pins_refuse_wired_paths(void) {
    Input* in = makeCanImport(0xC2, 0x0C, 0.25f);
    TEST_ASSERT_NOT_NULL(in);
    in->applicationIndex = APP_ENGINE_RPM;
    Input before;
    memcpy(&before, in, sizeof(Input));

    TEST_ASSERT_FALSE(setInputApplication(0xC2, APP_ENGINE_RPM));
    TEST_ASSERT_EQUAL_MEMORY(&before, in, sizeof(Input));
    TEST_ASSERT_NOT_EQUAL(0, getSensorIndexByName("VDO_120C"));
    TEST_ASSERT_FALSE(setInputSensor(0xC2, getSensorIndexByName("VDO_120C")));
    TEST_ASSERT_EQUAL_MEMORY(&before, in, sizeof(Input));

    // An empty CAN pin: no wired-style input on it
    TEST_ASSERT_FALSE(setInputApplication(0xC9, appCHT()));
    TEST_ASSERT_NULL(getInputByPin(0xC9));
    TEST_ASSERT_EQUAL_UINT8(1, occupiedSlots());

    // CAN_IMPORT itself stays allowed: createCanImportInput() rebuilds an
    // existing CAN input through it (JSON import over a dump)
    TEST_ASSERT_EQUAL_PTR(in, createCanImportInput(0xC2));
    TEST_ASSERT_EQUAL_UINT8(getSensorIndexByName("CAN_IMPORT"), in->sensorIndex);
    freeInputSlot(0xC2);
}

// JSON import judges a CAN record's application with the same rule, and a
// dump re-imports over the inputs it came from
static void test_json_import_can_application_rule(void) {
    Input* in = makeCanImport(0xC7, 0x70, 1.0f);
    TEST_ASSERT_NOT_NULL(in);
    in->applicationIndex = APP_OIL_TEMP;         // hand-edited: 0x70 is a pressure
    char text[1024];
    canRecordText(in, text, sizeof(text));
    freeInputSlot(0xC7);
    JsonDocument doc;
    TEST_ASSERT_FALSE(deserializeJson(doc, text));
    JsonObject o = doc.as<JsonObject>();
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_NULL(getInputByPin(0xC7));
    o["app"] = "BOOST_PRESSURE";                 // absolute PID, gauge application: converted (#639)
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_UINT8(APP_BOOST_PRESSURE, getInputByPin(0xC7)->applicationIndex);
    freeInputSlot(0xC7);
    o["app"] = "MAP_PRESSURE";                   // absolute on absolute
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_UINT8(APP_MAP_PRESSURE, getInputByPin(0xC7)->applicationIndex);
    // ... again over the input it just made
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    Input* back = getInputByPin(0xC7);
    TEST_ASSERT_EQUAL_UINT8(APP_MAP_PRESSURE, back->applicationIndex);
    TEST_ASSERT_TRUE(back->flags.useCustomCalibration);
    TEST_ASSERT_EQUAL_HEX8(0x70, back->customCalibration.can.source_pid);
    freeInputSlot(0xC7);

    // A wired record on a CAN pin is refused
    TEST_ASSERT_TRUE(setInputApplication(4, appCHT()));
    char wtext[1024];
    canRecordText(getInputByPin(4), wtext, sizeof(wtext));
    freeInputSlot(4);
    JsonDocument wdoc;
    TEST_ASSERT_FALSE(deserializeJson(wdoc, wtext));
    JsonObject w = wdoc.as<JsonObject>();
    w["pin"] = 0xC8;
    TEST_ASSERT_FALSE(importInputFromJSON(w, 0));
    TEST_ASSERT_NULL(getInputByPin(0xC8));
}

static void test_can_import_rule_action(void) {
    TEST_ASSERT_EQUAL_INT(CAN_RULES_KEEP, canImportRuleAction(false, APP_OIL_TEMP, APP_COOLANT_TEMP));   // never seeds
    TEST_ASSERT_EQUAL_INT(CAN_RULES_RESEED, canImportRuleAction(true, APP_OIL_TEMP, APP_COOLANT_TEMP));
    TEST_ASSERT_EQUAL_INT(CAN_RULES_RESEED, canImportRuleAction(true, APP_NONE, APP_COOLANT_TEMP));
    TEST_ASSERT_EQUAL_INT(CAN_RULES_KEEP, canImportRuleAction(true, APP_COOLANT_TEMP, APP_COOLANT_TEMP));
}

// ---------------------------------------------------------------------------
// #740: a sensor that reads a voltage needs a pin the board can read analog on.
// The board here: pins 14..17 are A0..A3, pin 5 is digital only.
// ---------------------------------------------------------------------------

static void analogPins14to17() { g_stubAnalogFirst = 14; g_stubAnalogCount = 4; }
static uint8_t appCOOLANT() { return getApplicationIndexByName("COOLANT_TEMP"); }

static void test_analog_default_refused_on_a_digital_pin(void) {
    analogPins14to17();
    // OIL_PRESSURE's default VDO_5BAR reads a voltage: refused, no slot
    TEST_ASSERT_FALSE(setInputApplication(5, appOIL_P()));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    TEST_ASSERT_EQUAL_UINT8(0, numActiveInputs);
    // ...and so is naming it
    TEST_ASSERT_FALSE(setInputApplication(5, appOIL_P(), getSensorIndexByName("VDO_5BAR")));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
}

static void test_analog_pin_by_its_number_fits(void) {
    analogPins14to17();
    // 14 is A0 on this board, however it is spelled
    TEST_ASSERT_TRUE(setInputApplication(14, appOIL_P()));
    TEST_ASSERT_EQUAL_UINT8(getSensorIndexByName("VDO_5BAR"), getInputByPin(14)->sensorIndex);
    TEST_ASSERT_NOT_NULL(getInputByPin(14)->readFunction);
}

// The combined SET passes its sensor: an analog default doesn't stand in the
// way of a digital sensor on a digital pin (SET 5 COOLANT_TEMP MAX6675).
static void test_given_digital_sensor_installs_over_an_analog_default(void) {
    analogPins14to17();
    const uint8_t max6675 = getSensorIndexByName("MAX6675");
    TEST_ASSERT_TRUE(setInputApplication(5, appCOOLANT(), max6675));
    TEST_ASSERT_EQUAL_UINT8(max6675, getInputByPin(5)->sensorIndex);
    TEST_ASSERT_EQUAL_UINT8(appCOOLANT(), getInputByPin(5)->applicationIndex);
}

static void test_analog_sensor_refused_on_existing_digital_input(void) {
    analogPins14to17();
    TEST_ASSERT_TRUE(setInputApplication(5, appCHT()));   // MAX31855, digital
    const Input before = *getInputByPin(5);
    TEST_ASSERT_FALSE(setInputSensor(5, getSensorIndexByName("VDO_120C")));
    TEST_ASSERT_FALSE(setInputApplication(5, appCOOLANT()));   // analog default
    TEST_ASSERT_EQUAL_INT(0, memcmp(&before, getInputByPin(5), sizeof(Input)));
}

static void test_json_import_refuses_analog_sensor_on_digital_pin(void) {
    analogPins14to17();
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["idx"] = 0;
    o["pin"] = 5;
    o["app"] = "OIL_PRESSURE";
    o["sensor"] = "VDO_5BAR";
    o["units"] = "BAR";
    o["enabled"] = true;
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());

    // The same record on A0's pin imports, and a digital sensor whose
    // application defaults to an analog one imports on pin 5
    o["pin"] = 14;
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
    JsonObject t = doc.to<JsonObject>();
    t["idx"] = 1;
    t["pin"] = 5;
    t["app"] = "COOLANT_TEMP";
    t["sensor"] = "MAX6675";
    t["units"] = "CELSIUS";
    t["enabled"] = true;
    TEST_ASSERT_TRUE(importInputFromJSON(t, 1));
    TEST_ASSERT_EQUAL_UINT8(getSensorIndexByName("MAX6675"), getInputByPin(5)->sensorIndex);
}

// A saved input on such a pin (SET accepted it before) loads as not readable:
// it keeps its sensor, for a SAVE, but has no read function.
static void test_eeprom_load_keeps_misfit_input_unreadable(void) {
    // Saved on a board where pin 5 read analog...
    TEST_ASSERT_TRUE(setInputApplication(5, appOIL_P()));
    InputEEPROM rec;
    buildInputRecord(*getInputByPin(5), rec);
    // ...loaded where it doesn't
    analogPins14to17();
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(rec, loaded);
    TEST_ASSERT_EQUAL_UINT8(getSensorIndexByName("VDO_5BAR"), loaded.sensorIndex);
    TEST_ASSERT_NULL(loaded.readFunction);
    TEST_ASSERT_FALSE(loaded.flags.hasReading);
    TEST_ASSERT_TRUE(isnan(loaded.value));      // no 0 for outputs that check only the value
    TEST_ASSERT_TRUE(loaded.flags.isEnabled);   // the record is unchanged
    // and round-trips: a SAVE writes the same sensor back
    InputEEPROM again;
    buildInputRecord(loaded, again);
    TEST_ASSERT_EQUAL_HEX16(rec.sensorHash, again.sensorHash);
}

// Virtual sensors tagged PIN_ANALOG that read no pin fit anywhere
static void test_none_and_can_import_fit_any_pin(void) {
    analogPins14to17();
    TEST_ASSERT_TRUE(sensorFitsPin(0, 5));
    TEST_ASSERT_TRUE(sensorFitsPin(getSensorIndexByName("CAN_IMPORT"), 0xC0));
    TEST_ASSERT_FALSE(sensorFitsPin(getSensorIndexByName("VDO_5BAR"), 5));
    TEST_ASSERT_FALSE(sensorFitsPin(getSensorIndexByName("VDO_5BAR"), 0xF0));  // I2C:0
    TEST_ASSERT_TRUE(sensorFitsPin(getSensorIndexByName("MAX6675"), 5));
}


// ---------------------------------------------------------------------------
// #744: digital sensors need a digital pin, I2C sensors an I2C slot.
// The board here: pins 0..40 do digital I/O; A0..A3 are pins 38..41, so 41 is
// ADC-only (as Teensy 3.6 A10/A11 are).
// ---------------------------------------------------------------------------

static void digitalTo40WithAdcOnly41() {
    g_stubDigitalPinMax = 40;
    g_stubAnalogFirst = 38;
    g_stubAnalogCount = 4;
}
static uint8_t appEGT()     { return getApplicationIndexByName("EGT"); }
static uint8_t appAMBIENT() { return getApplicationIndexByName("AMBIENT_TEMP"); }
static uint8_t sMAX31855()  { return getSensorIndexByName("MAX31855"); }
static uint8_t sBME280T()   { return getSensorIndexByName("BME280_TEMP"); }

static void test_digital_sensor_refused_on_i2c_slot(void) {
    digitalTo40WithAdcOnly41();
    TEST_ASSERT_FALSE(setInputApplication(PIN_I2C_BASE, appEGT(), sMAX31855()));
    TEST_ASSERT_FALSE(setInputApplication(PIN_I2C_BASE, appEGT()));   // its default too
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    TEST_ASSERT_TRUE(setInputApplication(5, appEGT(), sMAX31855()));
}

static void test_digital_sensor_refused_on_adc_only_pin(void) {
    digitalTo40WithAdcOnly41();
    TEST_ASSERT_FALSE(setInputApplication(41, appEGT(), sMAX31855()));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    // An analog pin that also does digital I/O fits a digital sensor
    TEST_ASSERT_TRUE(setInputApplication(38, appEGT(), sMAX31855()));
    // ...and the ADC-only pin still fits an analog sensor
    TEST_ASSERT_TRUE(setInputApplication(41, appOIL_P()));
}

static void test_i2c_sensor_refused_on_real_pin(void) {
    digitalTo40WithAdcOnly41();
    TEST_ASSERT_FALSE(setInputApplication(5, appAMBIENT(), sBME280T()));
    TEST_ASSERT_FALSE(setInputApplication(5, appAMBIENT()));   // BME280_TEMP is the default
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    TEST_ASSERT_TRUE(setInputApplication(PIN_I2C_BASE, appAMBIENT(), sBME280T()));
    // and an existing digital input can't be switched to it
    TEST_ASSERT_TRUE(setInputApplication(6, appCHT()));   // MAX31855
    const Input before = *getInputByPin(6);
    TEST_ASSERT_FALSE(setInputSensor(6, sBME280T()));
    TEST_ASSERT_EQUAL_INT(0, memcmp(&before, getInputByPin(6), sizeof(Input)));
}

static void test_json_import_refuses_digital_and_i2c_misfits(void) {
    digitalTo40WithAdcOnly41();
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["idx"] = 0;
    o["pin"] = 5;
    o["app"] = "AMBIENT_TEMP";
    o["sensor"] = "BME280_TEMP";
    o["units"] = "CELSIUS";
    o["enabled"] = true;
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    o["pin"] = PIN_I2C_BASE;
    o["app"] = "EGT";
    o["sensor"] = "MAX31855";
    TEST_ASSERT_FALSE(importInputFromJSON(o, 0));
    TEST_ASSERT_EQUAL_UINT8(0, occupiedSlots());
    o["pin"] = 5;
    TEST_ASSERT_TRUE(importInputFromJSON(o, 0));
}

// An I2C sensor saved on a real pin reads over the bus whatever its pin: it
// keeps reading. A digital sensor saved on an I2C slot never could: unreadable.
static void test_eeprom_load_of_digital_and_i2c_misfits(void) {
    digitalTo40WithAdcOnly41();
    TEST_ASSERT_TRUE(setInputApplication(PIN_I2C_BASE, appAMBIENT(), sBME280T()));
    InputEEPROM bme;
    buildInputRecord(*getInputByPin(PIN_I2C_BASE), bme);
    bme.pin = 5;                                   // as SET once accepted
    Input loaded;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(bme, loaded);
    TEST_ASSERT_EQUAL_UINT8(sBME280T(), loaded.sensorIndex);
    TEST_ASSERT_NOT_NULL(loaded.readFunction);

    TEST_ASSERT_TRUE(setInputApplication(5, appEGT(), sMAX31855()));
    InputEEPROM tc;
    buildInputRecord(*getInputByPin(5), tc);
    tc.pin = PIN_I2C_BASE + 1;
    memset(&loaded, 0, sizeof(loaded));
    applyInputRecord(tc, loaded);
    TEST_ASSERT_EQUAL_UINT8(sMAX31855(), loaded.sensorIndex);
    TEST_ASSERT_NULL(loaded.readFunction);
    TEST_ASSERT_TRUE(isnan(loaded.value));
}

static void test_pin_kind_predicate(void) {
    digitalTo40WithAdcOnly41();
    TEST_ASSERT_TRUE(sensorFitsPin(sMAX31855(), 0));
    TEST_ASSERT_TRUE(sensorFitsPin(sMAX31855(), 40));
    TEST_ASSERT_FALSE(sensorFitsPin(sMAX31855(), 41));
    TEST_ASSERT_FALSE(sensorFitsPin(sMAX31855(), PIN_I2C_BASE));
    TEST_ASSERT_FALSE(sensorFitsPin(sMAX31855(), PIN_CAN_BASE));
    TEST_ASSERT_TRUE(sensorFitsPin(sBME280T(), PIN_I2C_BASE));
    TEST_ASSERT_TRUE(sensorFitsPin(sBME280T(), PIN_I2C_MAX));
    TEST_ASSERT_FALSE(sensorFitsPin(sBME280T(), 5));
    TEST_ASSERT_FALSE(sensorFitsPin(sBME280T(), 38));
    TEST_ASSERT_TRUE(sensorReadsOverI2C(sBME280T()));
    TEST_ASSERT_FALSE(sensorReadsOverI2C(sMAX31855()));
    // every digital sensor in the library refuses an I2C slot
    for (uint8_t i = 1; i < NUM_SENSORS; i++) {
        const SensorInfo* s = getSensorByIndex(i);
        if ((PinTypeRequirement)pgm_read_byte(&s->pinTypeRequirement) != PIN_DIGITAL) continue;
        TEST_ASSERT_FALSE_MESSAGE(sensorFitsPin(i, PIN_I2C_BASE), getSensorNameByIndex(i));
        TEST_ASSERT_TRUE_MESSAGE(sensorFitsPin(i, 5), getSensorNameByIndex(i));
    }
}


// ---------------------------------------------------------------------------
// #746: SYSTEM DIAG INPUTS classes an I2C sensor by its bus, never as a
// thermocouple; only the thermocouple amplifiers are thermocouples.
// ---------------------------------------------------------------------------
static void test_diag_classes_every_library_sensor(void) {
    uint8_t thermocouples = 0, i2c = 0;
    for (uint8_t i = 1; i < NUM_SENSORS; i++) {
        const SensorInfo* s = getSensorByIndex(i);
        const char* name = getSensorNameByIndex(i);
        PinTypeRequirement kind = (PinTypeRequirement)pgm_read_byte(&s->pinTypeRequirement);
        DiagClass c = diagClassifySensor(i,
            (CalibrationType)pgm_read_byte(&s->calibrationType),
            (MeasurementType)pgm_read_byte(&s->measurementType));
        if (kind == PIN_I2C) {
            TEST_ASSERT_EQUAL_MESSAGE(DC_I2C, c, name);
            TEST_ASSERT_TRUE_MESSAGE(diagSensorIsBme280(i), name);
            i2c++;
        } else {
            TEST_ASSERT_NOT_EQUAL_MESSAGE(DC_I2C, c, name);
            TEST_ASSERT_FALSE_MESSAGE(diagSensorIsBme280(i), name);
        }
        if (c == DC_THERMOCOUPLE) {
            TEST_ASSERT_EQUAL_MESSAGE(PIN_DIGITAL, kind, name);
            thermocouples++;
        }
    }
    TEST_ASSERT_EQUAL_UINT8(4, i2c);   // the four BME280 entries
    TEST_ASSERT_TRUE(thermocouples >= 2);
    const uint8_t tcs[] = { getSensorIndexByName("MAX6675"), getSensorIndexByName("MAX31855") };
    for (uint8_t t : tcs) {
        TEST_ASSERT_EQUAL(DC_THERMOCOUPLE,
            diagClassifySensor(t, CAL_NONE, MEASURE_TEMPERATURE));
    }
    // A BME280 temperature: no calibration and a temperature, as a
    // thermocouple has, but it is an I2C sensor.
    TEST_ASSERT_EQUAL(DC_I2C,
        diagClassifySensor(getSensorIndexByName("BME280_TEMP"), CAL_NONE, MEASURE_TEMPERATURE));
}


int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_can_import_application_override);
    RUN_TEST(test_can_pins_refuse_wired_paths);
    RUN_TEST(test_json_import_can_application_rule);
    RUN_TEST(test_can_import_rule_action);
    RUN_TEST(test_can_toggle_gates_obd_answers);
    RUN_TEST(test_a_stale_pid_table_rebuilds_on_the_next_request);
    RUN_TEST(test_obd_and_elm327_answer_their_own_routes);
    RUN_TEST(test_fixed_obd_answers);
    RUN_TEST(test_registry_available);
    RUN_TEST(test_accepts_a_valid_new_input);
    RUN_TEST(test_refused_new_input_claims_no_slot);
    RUN_TEST(test_refused_existing_input_is_byte_identical);
    RUN_TEST(test_refused_existing_input_stays_disabled);
    RUN_TEST(test_refused_on_pin_conflict_leaves_target_intact);
    RUN_TEST(test_refused_bad_application_claims_no_slot);
    RUN_TEST(test_successful_reapplication_updates_existing_input);
    RUN_TEST(test_two_step_refuses_measurement_type_mismatch);
    RUN_TEST(test_two_step_accepts_matching_measurement_type);
    RUN_TEST(test_json_import_accepts_a_valid_record);
    RUN_TEST(test_json_import_refuses_measurement_type_mismatch);
    RUN_TEST(test_json_import_mismatch_leaves_existing_input_intact);
    RUN_TEST(test_json_import_refuses_a_bus_reserved_pin);
    RUN_TEST(test_json_import_refusal_leaves_earlier_records_intact);
    RUN_TEST(test_out_of_range_indices_fail_closed);
    RUN_TEST(test_unset_indices_are_compatible);
    RUN_TEST(test_clear_releases_the_pin_first);
    RUN_TEST(test_sensor_change_releases_the_old_sensor);
    RUN_TEST(test_release_all_skips_empty_slots);
    RUN_TEST(test_cal_linear_pairs_with_read_linear_sensor);
    RUN_TEST(test_divider_honored_only_by_linear_sensors);
    RUN_TEST(test_divider_follows_sensor_not_custom_cal);
    RUN_TEST(test_cal_preset_restores_sensor_type);
    RUN_TEST(test_every_typed_profile_refuses_a_wrong_sensor);
    RUN_TEST(test_every_calibratable_sensor_has_a_reader);
    RUN_TEST(test_bias_on_generic_ntc_seeds_defaults);
    RUN_TEST(test_generic_ntc_takes_either_method);
    RUN_TEST(test_eeprom_load_keeps_generic_ntc_method);
    RUN_TEST(test_eeprom_load_keeps_table_with_custom_bias);
    RUN_TEST(test_every_sensor_has_its_own_name_and_a_description);
    RUN_TEST(test_eeprom_load_drops_mismatched_custom_cal);
    RUN_TEST(test_units_strict_lookup);
    RUN_TEST(test_application_default_units_match_their_type);
    RUN_TEST(test_set_units_refuses_unknown_and_wrong_type);
    RUN_TEST(test_percent_family_shares_the_percent_unit);
    RUN_TEST(test_state_unit_is_digitals_own);
    RUN_TEST(test_eeprom_load_moves_percent_float_switch_to_state);
    RUN_TEST(test_json_export_names_the_state_unit);
    RUN_TEST(test_json_import_degrades_bad_units_to_app_default);
    RUN_TEST(test_json_import_missing_units_uses_app_default);
    RUN_TEST(test_eeprom_load_repairs_wrong_type_units);
    RUN_TEST(test_can_import_measurement_type);
    RUN_TEST(test_can_import_units_survive_eeprom);
    RUN_TEST(test_route_mask_survives_eeprom);
    RUN_TEST(test_json_import_restores_can_input);
    RUN_TEST(test_can_import_input_gets_new_input_defaults);
    RUN_TEST(test_json_import_refuses_app_none_elsewhere);
    RUN_TEST(test_json_import_keeps_can_application);
    RUN_TEST(test_clear_calibration_drops_can_application);
    RUN_TEST(test_factory_units_match_the_presets);
    RUN_TEST(test_new_input_takes_the_system_default);
    RUN_TEST(test_system_default_leaves_other_quantities_alone);
    RUN_TEST(test_bad_stored_default_falls_back_to_the_preset);
    RUN_TEST(test_preferred_units_keyed_on_what_is_measured);
    RUN_TEST(test_json_import_repairs_bad_units_to_the_system_default);
    RUN_TEST(test_analog_default_refused_on_a_digital_pin);
    RUN_TEST(test_analog_pin_by_its_number_fits);
    RUN_TEST(test_given_digital_sensor_installs_over_an_analog_default);
    RUN_TEST(test_analog_sensor_refused_on_existing_digital_input);
    RUN_TEST(test_json_import_refuses_analog_sensor_on_digital_pin);
    RUN_TEST(test_eeprom_load_keeps_misfit_input_unreadable);
    RUN_TEST(test_none_and_can_import_fit_any_pin);
    RUN_TEST(test_digital_sensor_refused_on_i2c_slot);
    RUN_TEST(test_digital_sensor_refused_on_adc_only_pin);
    RUN_TEST(test_i2c_sensor_refused_on_real_pin);
    RUN_TEST(test_json_import_refuses_digital_and_i2c_misfits);
    RUN_TEST(test_eeprom_load_of_digital_and_i2c_misfits);
    RUN_TEST(test_pin_kind_predicate);
    RUN_TEST(test_diag_classes_every_library_sensor);
    RUN_TEST(test_every_application_has_a_label);
    return UNITY_END();
}
