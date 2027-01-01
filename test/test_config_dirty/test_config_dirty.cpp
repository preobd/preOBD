// Native unit test: the config-dirty fingerprint (#703).
//
// configDirty() says "a reboot would lose changes": a CRC32 of the persisted
// config in RAM against a baseline adopted at the end of setup(), after SAVE
// and after LOAD. The answer is cached per configGeneration(), which every
// real config command bumps before its handler runs; here the test bumps it
// where the dispatcher would. Same TU set as test_bus_needs plus
// system_config.cpp (test_config_crc).
#include <unity.h>
#include <Arduino.h>
#include <string.h>

#include "../../src/buses/pinctrl/pin_registry.cpp"
#include "../../src/buses/pinctrl/pin_owner.cpp"
#include "../../src/buses/bus_needs.cpp"   // display vote; the sensor mapping is
                                        // inline in sensor_helpers.h
// SENSOR_LIBRARY / UNITS_REGISTRY / APPLICATION_PRESETS are now defined in
// their own .cpp (#400), not inline in the header — pull the data in.
// SENSOR_CATEGORIES too (missed by #400, fixed separately) — pull it in.
#include "../../src/sensors/sensor_library.cpp"
#include "../../src/sensors/sensor_library/sensor_categories.cpp"
#include "../../src/sensors/units_registry.cpp"
#include "../../src/sensors/application_presets.cpp"
#include "../../src/inputs/input_manager.cpp"
#include "../../src/buses/bus_manager.cpp"
#include "../../src/config/system_config.cpp"
#include "../../src/config/config_dirty.cpp"
#include "../../src/core/config_generation.cpp"
#include "../../src/core/watchdog.cpp"
#include "../../src/core/watchdog_policy.cpp"
#include "../../src/core/watchdog_trace.cpp"
#include "../../src/config/input_store.cpp"   // EEPROM persistence, split out by #402 step 2
#include "../../src/outputs/table/output_table.cpp"   // the stored outputs (#612)
#include "../../src/outputs/table/output_admission.cpp"   // one per kind on load (#612)
#include "../../src/outputs/formats/can_layout_ids.cpp"   // the layouts' CAN IDs (#612 phase 4)
#include "../../src/inputs/measurement_compat.cpp"  // units check on load (#458)
#include "../../src/sensors/can_sensor_library/standard_pids.cpp"  // PID table (#509)
#include "../../src/sensors/can_sensor_library/obd_output_pids.cpp"  // obdLengthFor (#516)

// ---------------------------------------------------------------------------
// Firmware symbols the included TUs expect from elsewhere.
// ---------------------------------------------------------------------------
MessageAPI msg;
LogFilter::LogFilter() {}
TransportInterface* messageSink(MessagePlane, bool) { return nullptr; }
size_t MessageStream::error(const char*, const char*, ...) { return 0; }
size_t MessageStream::warn(const char*, const char*, ...) { return 0; }
size_t MessageStream::info(const char*, const char*, ...) { return 0; }
size_t MessageStream::debug(const char*, const char*, ...) { return 0; }

// initInputManager()/loadInputConfig() (exercised end to end by the #385
// self-conflict regression tests below) touch the control-engine tables even
// though nothing here configures any Rule/Action — an empty, inert stand-in
// for each is enough.
#if INCLUDE_RULES_ENGINE
Rule rules[MAX_RULES];
Action actions[MAX_ACTIONS];
ActionLink actionLinks[MAX_ACTION_LINKS];
// Counts calls: the real one switches off and releases every action pin first
// (#648), so a LOAD must reach it only once the store has been validated.
static int g_resetTablesCalls = 0;
void rulesResetTables() { g_resetTablesCalls++; }
uint8_t rulesSweepActionRules() { return 0; }
#endif

int8_t analogIndexForPin(uint8_t) { return -1; }
// requireInput() now comes from the amalgamated input_manager.cpp (#411).
bool i2cBusPinsConflict(uint8_t) { return false; }

// Sensor read/init entry points referenced by SENSOR_LIBRARY[] as data.
#define STUB_READ(fn) void fn(Input*) {}
STUB_READ(readMAX6675)          STUB_READ(readMAX31855)
STUB_READ(readThermistorSteinhart) STUB_READ(readThermistorLookup) STUB_READ(readThermistorBeta) STUB_READ(readThermistorNtc)
STUB_READ(readLinearSensor)     STUB_READ(readPressureTable)
STUB_READ(readPressureTableDescending) STUB_READ(readPressurePolynomial)
STUB_READ(readVoltageDivider)   STUB_READ(readLevelTable)
STUB_READ(readFloatSwitchNO) STUB_READ(readFloatSwitchNC) STUB_READ(readHallSpeed)
STUB_READ(readCoilRPM)
STUB_READ(readWPhaseRPM)        STUB_READ(readBME280Temp)
STUB_READ(readBME280Pressure)   STUB_READ(readBME280Humidity)
STUB_READ(readBME280Elevation)
STUB_READ(initThermocoupleCS)   STUB_READ(initFloatSwitch)
STUB_READ(initHallSpeed)        STUB_READ(initWPhaseRPM)
STUB_READ(initBME280)
STUB_READ(releaseSensorPin)     // #652: the real one is in sensor_read.cpp
#undef STUB_READ

// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// Fixture
// ---------------------------------------------------------------------------
void setUp(void) {
    initPinRegistry();
    EEPROM.clear();
    memset(inputs, 0, sizeof(inputs));
    for (uint8_t i = 0; i < MAX_INPUTS; i++) inputs[i].pin = 0xFF;
    numActiveInputs = 0;
    memset(rules, 0, sizeof(rules));
    memset(actions, 0, sizeof(actions));
    memset(actionLinks, 0, sizeof(actionLinks));
    for (int i = 0; i < MAX_RULES; i++) rules[i].id = RULES_ID_NONE;
    for (int i = 0; i < MAX_ACTIONS; i++) actions[i].id = RULES_ID_NONE;
    for (int i = 0; i < MAX_ACTION_LINKS; i++) actionLinks[i].actionId = RULES_ID_NONE;
    outputsClear();
    memset(&systemConfig, 0, sizeof(systemConfig));
    systemConfig.seaLevelPressure = 1013.25f;
    configGenerationBump();           // fresh generation for each test
    configDirtyAdoptBaseline();
}
void tearDown(void) {}

// What a CONFIG-mode command does: the dispatcher bumps, then the handler mutates.
static void mutate() { configGenerationBump(); }

static void test_clean_after_adopt(void) {
    TEST_ASSERT_FALSE(configDirty());
}

static void test_system_config_field_dirty_then_clean_again(void) {
    const float orig = systemConfig.seaLevelPressure;
    mutate(); systemConfig.seaLevelPressure = 1000.0f;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); systemConfig.seaLevelPressure = orig;
    TEST_ASSERT_FALSE(configDirty());
    mutate(); systemConfig.seaLevelPressure = 990.0f;
    TEST_ASSERT_TRUE(configDirty());       // on -> off -> on
}

static void test_checksum_byte_alone_is_not_a_change(void) {
    mutate(); systemConfig.checksum ^= 0x5A;
    TEST_ASSERT_FALSE(configDirty());
}

static void test_input_field(void) {
    inputs[0].pin = 14;               // a configured input present at the baseline
    mutate(); configDirtyAdoptBaseline();
    TEST_ASSERT_FALSE(configDirty());
    mutate(); inputs[0].minValue = 12.5f;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); inputs[0].minValue = 0.0f;
    TEST_ASSERT_FALSE(configDirty());
    mutate(); inputs[0].flags.alarm = true;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); inputs[0].flags.alarm = false;
    TEST_ASSERT_FALSE(configDirty());
    mutate(); inputs[1].pin = 15;     // a new input
    TEST_ASSERT_TRUE(configDirty());
}

static void test_rule(void) {
    mutate();
    rules[0].id = 1; rules[0].sourceInput = 14; rules[0].limitLo = 100.0f;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); configDirtyAdoptBaseline();
    TEST_ASSERT_FALSE(configDirty());
    mutate(); rules[0].limitLo = 110.0f;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); rules[0].limitLo = 100.0f;
    TEST_ASSERT_FALSE(configDirty());
}

// A handler that rebuilds a Rule with the same values may leave other tail
// padding (32 B on ARM, 29 B of fields): that is not a change.
static void test_rule_padding_is_not_a_change(void) {
    mutate();
    rules[0].id = 1; rules[0].sourceInput = 14; rules[0].limitLo = 100.0f;
    configDirtyAdoptBaseline();
    const size_t fields = offsetof(Rule, flags) + sizeof(rules[0].flags);
    mutate();
    if (sizeof(Rule) > fields) memset((uint8_t*)&rules[0] + fields, 0xA5, sizeof(Rule) - fields);
    TEST_ASSERT_FALSE(configDirty());
}

static void test_action_and_link(void) {
    mutate(); actions[0].id = 1;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); configDirtyAdoptBaseline();
    mutate(); actions[0].id = RULES_ID_NONE;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); actions[0].id = 1;
    TEST_ASSERT_FALSE(configDirty());
    mutate(); actionLinks[0].actionId = 1;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); actionLinks[0].actionId = RULES_ID_NONE;
    TEST_ASSERT_FALSE(configDirty());
}

static void test_output_record(void) {
    mutate();
    uint8_t id = outputCreate(FMT_ELM327, OT_BLE, true);
    TEST_ASSERT_NOT_EQUAL(OUT_ID_NONE, id);
    TEST_ASSERT_TRUE(configDirty());
    mutate(); configDirtyAdoptBaseline();
    TEST_ASSERT_FALSE(configDirty());
    mutate(); outputRecords[id].enabled = 0;
    TEST_ASSERT_TRUE(configDirty());
    mutate(); outputRecords[id].enabled = 1;
    TEST_ASSERT_FALSE(configDirty());
    mutate(); outputErase(id);
    TEST_ASSERT_TRUE(configDirty());
}

// The contract: without a bump the cached answer stands; a bump recomputes.
static void test_no_bump_means_cached_answer(void) {
    TEST_ASSERT_FALSE(configDirty());
    systemConfig.seaLevelPressure = 1.0f;          // no bump
    TEST_ASSERT_FALSE(configDirty());              // still the cached "clean"
    configGenerationBump();
    TEST_ASSERT_TRUE(configDirty());               // recomputed
    systemConfig.seaLevelPressure = 1013.25f;      // no bump
    TEST_ASSERT_TRUE(configDirty());               // still the cached "dirty"
    configGenerationBump();
    TEST_ASSERT_FALSE(configDirty());
}

static void test_adopt_after_change_is_clean(void) {
    mutate(); systemConfig.seaLevelPressure = 900.0f;
    TEST_ASSERT_TRUE(configDirty());
    configDirtyAdoptBaseline();                    // SAVE / LOAD / end of setup
    TEST_ASSERT_FALSE(configDirty());
    mutate(); systemConfig.seaLevelPressure = 1013.25f;
    TEST_ASSERT_TRUE(configDirty());               // the old value is now the change
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_clean_after_adopt);
    RUN_TEST(test_system_config_field_dirty_then_clean_again);
    RUN_TEST(test_checksum_byte_alone_is_not_a_change);
    RUN_TEST(test_input_field);
    RUN_TEST(test_rule);
    RUN_TEST(test_rule_padding_is_not_a_change);
    RUN_TEST(test_action_and_link);
    RUN_TEST(test_output_record);
    RUN_TEST(test_no_bump_means_cached_answer);
    RUN_TEST(test_adopt_after_change_is_clean);
    return UNITY_END();
}
