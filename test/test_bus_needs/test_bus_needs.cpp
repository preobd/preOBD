// Native unit test: bus acquisition is driven by what needs a bus (#358).
//
// Two properties, both of which the firmware got wrong before:
//
//  1. WHO decides. Bus bring-up used to be a side effect of whichever client
//     initialized first — in practice only the LCD, because it was the sole
//     caller of acquireI2C(). An I2C sensor therefore worked only if a display
//     happened to be configured. The stored CONFIGURATION decides now:
//     storedInputBusNeeds() pre-scans the records and the display is one more
//     voter (busNeedsForDisplayType) with no special status.
//
//  2. WHO is consulted before a bus claims copper. i2cBusPinsConflict() was the
//     only check that looked at configured inputs (which never enter the pin
//     registry — mega2560 has no RAM for them), and it was wired to exactly two
//     CLI commands: no boot path, and no bus but I2C. pinsConflict() /
//     claimPins() in pin_owner.cpp is that check's one home now, used by every
//     pin claimant — I2C, SPI, CAN, serial, RGB, system pins, actions — at
//     boot and at runtime.
//
// The peripheral half (Wire/SPI/FlexCAN) is not reachable on the host, so what
// is tested here is the decision logic — which is where the bug lived.
#include <unity.h>
#include <Arduino.h>
#include <string.h>

#include "../../src/buses/pinctrl/pin_registry.cpp"
#include "../../src/buses/pinctrl/pin_owner.cpp"
#include "../../src/buses/pinctrl/pin_label.cpp"   // input_store names an unknown sensor's pin (#732)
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
#include "../../src/config/input_store.cpp"   // EEPROM persistence, split out by #402 step 2
#include "../../src/outputs/table/output_table.cpp"   // the stored outputs (#612)
#include "../../src/outputs/table/output_admission.cpp"   // one per kind on load (#612)
#include "../../src/outputs/formats/can_layout_ids.cpp"   // the layouts' CAN IDs (#612 phase 4)
#include "../../src/inputs/measurement_compat.cpp"  // units check on load (#458)
#include "../../src/inputs/calibration_apply.cpp"  // a saved calibration must fit its sensor (#460)
#include "../../src/sensors/can_sensor_library/standard_pids.cpp"  // PID table (#509)
#include "../../src/sensors/can_sensor_library/obd_output_pids.cpp"  // obdLengthFor (#516)

// ---------------------------------------------------------------------------
// Firmware symbols the included TUs expect from elsewhere.
// ---------------------------------------------------------------------------
MessageAPI msg;
SystemConfig systemConfig;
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
bool boardHasDigitalPin(uint8_t pin) { return pin < 0xC0; }   // sensorFitsPin (#744)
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
// Fixture
// ---------------------------------------------------------------------------
static const char* OWNER_WIRE = "Wire";
static const char* OWNER_SPI  = "SPI";
static const char* OWNER_CAN  = "CAN1";

void setUp(void) {
    initPinRegistry();
    EEPROM.clear();
    memset(inputs, 0, sizeof(inputs));
    for (uint8_t i = 0; i < MAX_INPUTS; i++) inputs[i].pin = 0xFF;
    numActiveInputs = 0;
    systemConfig.displayType = DISPLAY_NONE;
    setPinOwnerInputProbe(inputHoldsPin);
    // This suite drives inputs[] directly via giveInputThePin() rather than
    // through initInputManager(), so tell inputHoldsPin() (#385) inputs[] is
    // the live table. Section 4 below flips this back off to exercise the
    // boot-window EEPROM path on its own.
    inputsTableIsLive = true;
    inputStoreForgetValidity();
}
void tearDown(void) { setPinOwnerInputProbe(nullptr); }

// Put a configured input on a physical pin (slot 0 unless taken).
static void giveInputThePin(uint8_t pin) {
    for (uint8_t i = 0; i < MAX_INPUTS; i++) {
        if (inputs[i].pin == 0xFF) { inputs[i].pin = pin; return; }
    }
    TEST_FAIL_MESSAGE("no free input slot");
}

static uint16_t hashOfSensor(const char* name) {
    uint8_t index = getSensorIndexByName(name);
    TEST_ASSERT_TRUE_MESSAGE(index != 0 || strcmp(name, "NONE") == 0,
                             "sensor name not in the library");
    return pgm_read_word(&SENSOR_LIBRARY[index].nameHash);
}

// A FULLY valid store, checksummed: the boot probes answer only from a store
// loadInputConfig() will accept (#598), so every fixture must be one. xorBytes() is a
// static in input_manager.cpp, reachable here because this TU #includes that
// .cpp directly (line 30).
static void writeValidStore(const char* const* sensorNames, const uint8_t* pins, uint8_t n) {
    ConfigStoreHeader header;
    memset(&header, 0, sizeof(header));
    header.magic = EEPROM_MAGIC;
    header.version = EEPROM_VERSION;
    header.numInputs = n;

    uint8_t checksum = 0;
    for (uint8_t i = 0; i < n; i++) {
        InputEEPROM rec;
        memset(&rec, 0, sizeof(rec));
        rec.pin = pins[i];
        rec.sensorHash = hashOfSensor(sensorNames[i]);
        EEPROM.put(EEPROM_HEADER_SIZE + (size_t)i * EEPROM_INPUT_SIZE, rec);
        checksum ^= xorBytes(&rec, sizeof(rec));
    }
    header.checksum = (uint8_t)(checksum ^ arenaChecksumSeed(header));   // layout + counts (#612)
    EEPROM.put(0, header);
    inputStoreForgetValidity();   // a new store: the probes must re-check it
}

// The probes and the loader judge the same store.
static void writeStore(const char* const* sensorNames, const uint8_t* pins, uint8_t n) {
    writeValidStore(sensorNames, pins, n);
}

// ===========================================================================
// 1. The predicate: a bus must not claim copper a configured input is on
// ===========================================================================

// The core of #358's silent-wrong ordering: inputs are invisible to the pin
// registry, so reservePins_unchecked() alone would hand this bus the pin and say nothing.
static void test_i2c_claim_refused_when_an_input_holds_a_bus_pin(void) {
    giveInputThePin(19);                       // A5 / SCL on Teensy 4.x

    const uint8_t pins[2] = { 18, 19 };
    TEST_ASSERT_FALSE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "I2C", OWNER_WIRE));

    // …and the refusal claims nothing at all, not even the free half.
    TEST_ASSERT_TRUE(isPinAvailable(18));
    TEST_ASSERT_EQUAL(0, getPinRegistrySize());
}

// The generalization: the check used to exist for I2C only.
static void test_spi_claim_refused_when_an_input_holds_a_bus_pin(void) {
    giveInputThePin(13);                       // SCK

    const uint8_t pins[3] = { 11, 12, 13 };
    TEST_ASSERT_FALSE(claimPins(pins, 3, PIN_RESERVED, PIN_RANK_BUS, "SPI", OWNER_SPI));
    TEST_ASSERT_EQUAL(0, getPinRegistrySize());
}

static void test_can_claim_refused_when_an_input_holds_a_bus_pin(void) {
    giveInputThePin(23);

    const uint8_t pins[2] = { 22, 23 };
    TEST_ASSERT_FALSE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "CAN", OWNER_CAN));
    TEST_ASSERT_EQUAL(0, getPinRegistrySize());
}

// A bus whose pins nobody holds still comes up — the guard must not be a veto
// on everything.
static void test_claim_succeeds_when_no_input_is_in_the_way(void) {
    giveInputThePin(14);

    const uint8_t pins[2] = { 18, 19 };
    TEST_ASSERT_TRUE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "I2C", OWNER_WIRE));
    TEST_ASSERT_EQUAL_STRING(OWNER_WIRE, getPinDescription(18));
    TEST_ASSERT_EQUAL_STRING(OWNER_WIRE, getPinDescription(19));
}

// initConfiguredBuses()'s fallback and acquireI2C() can both reach a bus that
// is already up; re-claiming must be a no-op, not a refusal.
static void test_reclaim_by_the_same_owner_still_succeeds(void) {
    const uint8_t pins[2] = { 18, 19 };
    TEST_ASSERT_TRUE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "I2C", OWNER_WIRE));
    TEST_ASSERT_TRUE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "I2C", OWNER_WIRE));
    TEST_ASSERT_EQUAL(2, getPinRegistrySize());
}

// 0xFF means "this bus has no such pin here" — and is also the free-slot marker
// in inputs[], which is exactly the phantom conflict the probe must not report.
static void test_absent_pins_are_not_an_input_conflict(void) {
    const uint8_t pins[2] = { 0xFF, 0xFF };
    TEST_ASSERT_TRUE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "CAN", OWNER_CAN));
    TEST_ASSERT_EQUAL(0, getPinRegistrySize());
}

// Another system function on the pin is still a conflict — the registry half of
// the predicate survives.
static void test_registry_owner_is_still_a_conflict(void) {
    TEST_ASSERT_TRUE(registerPin_unchecked(16, PIN_RESERVED, "Serial4", PIN_RANK_SERIAL));

    const uint8_t pins[2] = { 17, 16 };
    TEST_ASSERT_FALSE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "I2C", "Wire1"));
    TEST_ASSERT_EQUAL_STRING("Serial4", getPinDescription(16));
}

// With no probe registered (early boot, before inputs exist) the answer is
// "no input holds it" — true at that point, and it must not crash.
static void test_unregistered_probe_falls_back_to_the_registry(void) {
    setPinOwnerInputProbe(nullptr);
    giveInputThePin(19);

    const uint8_t pins[2] = { 18, 19 };
    TEST_ASSERT_TRUE(claimPins(pins, 2, PIN_RESERVED, PIN_RANK_BUS, "I2C", OWNER_WIRE));
}

// ===========================================================================
// 2. Requirements are declared by the sensor, not discovered at init time
// ===========================================================================

static void test_i2c_sensor_declares_an_i2c_need(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_I2C, busNeedsForSensorHash(hashOfSensor("BME280_TEMP")));
}

static void test_thermocouple_declares_an_spi_need(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_SPI, busNeedsForSensorHash(hashOfSensor("MAX6675")));
    TEST_ASSERT_EQUAL(BUS_NEED_SPI, busNeedsForSensorHash(hashOfSensor("MAX31855")));
}

static void test_analog_and_digital_sensors_need_no_bus(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, busNeedsForSensorHash(hashOfSensor("VDO_120C")));
    // A float switch is CAL_NONE on a digital pin like a thermocouple, but it is
    // MEASURE_DIGITAL — it must not be mistaken for an SPI part.
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, busNeedsForSensorHash(hashOfSensor("FLOAT_SWITCH_NO")));
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, busNeedsForSensorHash(hashOfSensor("FLOAT_SWITCH_NC")));
}

static void test_unknown_sensor_hash_needs_no_bus(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, busNeedsForSensorHash(0xDEAD));
}

// The display votes like anything else: it neither wins nor is exempt.
static void test_display_is_one_more_voter(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_I2C, busNeedsForDisplayType(DISPLAY_LCD));
    TEST_ASSERT_EQUAL(BUS_NEED_I2C, busNeedsForDisplayType(DISPLAY_OLED));
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, busNeedsForDisplayType(DISPLAY_NONE));
}

// An SD card on an external chip-select is an SPI device and must vote for the
// bus before the SD library starts clocking it (#381). The built-in slot is
// SDIO and must not: voting would reserve MOSI/MISO/SCK for nothing.
static void test_sd_votes_spi_only_on_an_external_cs(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_SPI,  busNeedsForSdPin(10));
    TEST_ASSERT_EQUAL(BUS_NEED_SPI,  busNeedsForSdPin(4));
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, busNeedsForSdPin(254));
}

// An MCP2515's library starts SPI by itself, so a wired CAN_CS_0 votes for the
// bus like the SD card (#658), whatever the CAN bus's mode: the controller is
// copper on the SPI pins either way. No controller (0xFF) needs nothing.
static void test_spi_can_cs_votes_spi(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_SPI,  busNeedsForCanCs(9));
    TEST_ASSERT_EQUAL(BUS_NEED_SPI,  busNeedsForCanCs(53));
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, busNeedsForCanCs(0xFF));
}

// ===========================================================================
// 3. The boot pre-scan: the stored records are read BEFORE anything loads
// ===========================================================================

static void test_stored_i2c_sensor_asks_for_the_i2c_bus(void) {
    const char* sensors[] = { "BME280_TEMP" };
    const uint8_t pins[]  = { 0xF0 };
    writeStore(sensors, pins, 1);

    TEST_ASSERT_EQUAL(BUS_NEED_I2C, storedInputBusNeeds());
}

static void test_stored_thermocouple_asks_for_the_spi_bus(void) {
    const char* sensors[] = { "MAX6675" };
    const uint8_t pins[]  = { 10 };
    writeStore(sensors, pins, 1);

    TEST_ASSERT_EQUAL(BUS_NEED_SPI, storedInputBusNeeds());
}

// #769: a stored thermocouple's CS goes HIGH before the SD card or MCP2515 starts,
// latch first, and no other sensor's pin is touched.
static void test_stored_thermocouples_are_deselected(void) {
    inputsTableIsLive = false;   // boot
    const char* sensors[] = { "MAX6675", "VDO_120C", "MAX31855" };
    const uint8_t pins[]  = { 10, 14, 6 };
    writeStore(sensors, pins, 3);
    stubPinReset();
    deselectStoredThermocouples();
    const uint8_t cs[] = { 10, 6 };
    for (uint8_t p : cs) {
        TEST_ASSERT_EQUAL(OUTPUT, stubPinMode[p]);
        TEST_ASSERT_EQUAL(HIGH, stubPinLatch[p]);
    }
    TEST_ASSERT_FALSE(stubPinModeSet[14]);
    TEST_ASSERT_EQUAL('W', stubPinLog[1].kind);      // after pinMode(INPUT), HIGH before OUTPUT
    TEST_ASSERT_EQUAL(HIGH, stubPinLog[1].value);
    TEST_ASSERT_EQUAL(OUTPUT, stubPinLog[2].value);
}

// A record that won't get its pin at load must not drive it (§12.5).
static void test_deselect_leaves_a_pin_it_does_not_own(void) {
    inputsTableIsLive = false;   // boot
    TEST_ASSERT_TRUE(registerPin_unchecked(10, PIN_CS, "SD CS", PIN_RANK_BUILTIN));
    const char* sensors[] = { "MAX6675", "MAX31855", "VDO_120C", "MAX6675" };
    const uint8_t pins[]  = { 10, 6, 6, 0xF0 };   // held; shared with record 2; not a real pin
    writeStore(sensors, pins, 4);
    stubPinReset();
    deselectStoredThermocouples();
    TEST_ASSERT_FALSE(stubPinModeSet[10]);
    TEST_ASSERT_FALSE(stubPinModeSet[6]);
    TEST_ASSERT_FALSE(stubPinModeSet[0xF0]);
}

static void test_deselect_ignores_a_store_that_will_not_load(void) {
    inputsTableIsLive = false;   // boot
    const char* sensors[] = { "MAX6675" };
    const uint8_t pins[]  = { 10 };
    writeStore(sensors, pins, 1);
    EEPROM.write(EEPROM_HEADER_SIZE, 11);   // breaks the checksum
    inputStoreForgetValidity();
    stubPinReset();
    deselectStoredThermocouples();
    TEST_ASSERT_FALSE(stubPinModeSet[10]);
    TEST_ASSERT_FALSE(stubPinModeSet[11]);
}

// The ordering hazard the issue is about: with acquisition driven by the
// records rather than by init order, WHERE the bus-needing record sits in the
// store cannot change the outcome.
static void test_record_order_does_not_change_the_answer(void) {
    const char* first[]  = { "BME280_TEMP", "VDO_120C", "VDO_120C" };
    const char* last[]   = { "VDO_120C", "VDO_120C", "BME280_TEMP" };
    const uint8_t pins[] = { 0xF0, 14, 19 };

    writeStore(first, pins, 3);
    const uint8_t needsFirst = storedInputBusNeeds();

    EEPROM.clear();
    writeStore(last, pins, 3);
    const uint8_t needsLast = storedInputBusNeeds();

    TEST_ASSERT_EQUAL(BUS_NEED_I2C, needsFirst);
    TEST_ASSERT_EQUAL(needsFirst, needsLast);
}

static void test_both_buses_can_be_needed_at_once(void) {
    const char* sensors[] = { "MAX6675", "BME280_PRESSURE" };
    const uint8_t pins[]  = { 10, 0xF0 };
    writeStore(sensors, pins, 2);

    TEST_ASSERT_EQUAL(BUS_NEED_I2C | BUS_NEED_SPI, storedInputBusNeeds());
}

// A board with only analog inputs must keep its SDA/SCL free — bringing a bus
// up "just in case" is the behaviour break this whole change has to avoid.
static void test_analog_only_config_asks_for_nothing(void) {
    const char* sensors[] = { "VDO_120C", "VDO_120C" };
    const uint8_t pins[]  = { 18, 19 };
    writeStore(sensors, pins, 2);

    TEST_ASSERT_EQUAL(BUS_NEED_NONE, storedInputBusNeeds());
}

static void test_blank_eeprom_asks_for_nothing(void) {
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, storedInputBusNeeds());
}

// A store from another firmware version is not walked at all: its records are
// not this layout, so their bytes must not be read as sensor hashes.
static void test_foreign_store_version_asks_for_nothing(void) {
    const char* sensors[] = { "BME280_TEMP" };
    const uint8_t pins[]  = { 0xF0 };
    writeStore(sensors, pins, 1);

    ConfigStoreHeader header;
    EEPROM.get(0, header);
    header.version = EEPROM_VERSION + 1;
    EEPROM.put(0, header);

    TEST_ASSERT_EQUAL(BUS_NEED_NONE, storedInputBusNeeds());
}

// A record count that would run past the SystemConfig block is a corrupt
// header; the scan must refuse it rather than read into the config region.
static void test_impossible_record_count_asks_for_nothing(void) {
    const char* sensors[] = { "BME280_TEMP" };
    const uint8_t pins[]  = { 0xF0 };
    writeStore(sensors, pins, 1);

    ConfigStoreHeader header;
    EEPROM.get(0, header);
    header.numInputs = 255;
    EEPROM.put(0, header);

    TEST_ASSERT_EQUAL(BUS_NEED_NONE, storedInputBusNeeds());
}

// #598: a store whose header is fine but whose checksum fails is rejected by
// loadInputConfig(), so its records must not ask for a bus either.
static void flipStoredInputByte(uint8_t record) {
    const size_t at = EEPROM_HEADER_SIZE + (size_t)record * EEPROM_INPUT_SIZE + 2;  // in abbrName
    EEPROM.write(at, (uint8_t)(EEPROM.read(at) ^ 0x5A));
}

static void test_corrupt_store_asks_for_nothing(void) {
    const char* sensors[] = { "BME280_TEMP" };
    const uint8_t pins[]  = { 0xF0 };
    writeStore(sensors, pins, 1);
    flipStoredInputByte(0);
    inputStoreForgetValidity();

    TEST_ASSERT_EQUAL(BUS_NEED_NONE, storedInputBusNeeds());
#if INCLUDE_RULES_ENGINE
    g_resetTablesCalls = 0;
#endif
    TEST_ASSERT_FALSE(loadInputConfig());   // the loader agrees
#if INCLUDE_RULES_ENGINE
    // ...and switched no relay off: the release runs only past validation (#648)
    TEST_ASSERT_EQUAL_INT(0, g_resetTablesCalls);
#endif
}

#if INCLUDE_RULES_ENGINE
// A good store resets the tables (and so releases the old relay pins) once,
// before any stored input configures a pin (#648).
static void test_valid_load_releases_old_relays_once(void) {
    const char* sensors[] = { "BME280_TEMP" };
    const uint8_t pins[]  = { 0xF0 };
    writeStore(sensors, pins, 1);
    g_resetTablesCalls = 0;
    TEST_ASSERT_TRUE(loadInputConfig());
    TEST_ASSERT_EQUAL_INT(1, g_resetTablesCalls);
}
#endif

#if INCLUDE_RULES_ENGINE
// The checksum covers every section: a good inputs section with a corrupt rule
// behind it still fails, and the probes say so too.
static void test_store_corrupt_only_in_the_rules_section_asks_for_nothing(void) {
    ConfigStoreHeader header;
    memset(&header, 0, sizeof(header));
    header.magic = EEPROM_MAGIC;
    header.version = EEPROM_VERSION;
    header.numInputs = 1;
    header.numRules = 1;

    InputEEPROM rec;
    memset(&rec, 0, sizeof(rec));
    rec.pin = 0xF0;
    rec.sensorHash = hashOfSensor("BME280_TEMP");
    EEPROM.put(EEPROM_HEADER_SIZE, rec);
    Rule rule;
    memset(&rule, 0, sizeof(rule));
    const size_t ruleAt = EEPROM_HEADER_SIZE + EEPROM_INPUT_SIZE;
    EEPROM.put(ruleAt, rule);
    header.checksum = (uint8_t)(xorBytes(&rec, sizeof(rec)) ^ xorBytes(&rule, sizeof(rule)) ^
                                arenaChecksumSeed(header));
    EEPROM.put(0, header);
    inputStoreForgetValidity();
    TEST_ASSERT_EQUAL(BUS_NEED_I2C, storedInputBusNeeds());   // the fixture itself is sound

    EEPROM.write(ruleAt, (uint8_t)(EEPROM.read(ruleAt) ^ 0x01));
    inputStoreForgetValidity();
    TEST_ASSERT_EQUAL(BUS_NEED_NONE, storedInputBusNeeds());
}
#endif

// ===========================================================================
// 4. The boot window: inputHoldsPin() before inputs[] is live (#385)
//
// registerSystemPins() and the bus bring-up that follows it run BEFORE
// initInputManager() populates inputs[] — in that window every real slot
// reads pin==0xFF (BSS-zero), so a probe that only ever looked at inputs[]
// would answer "not held" for every stored input, and "held" for pin 0 (the
// 0xFF guard's job). inputHoldsPin() must instead read the SAME stored
// records loadInputConfig() will apply, exactly like storedInputBusNeeds()
// does for bus needs.
// ===========================================================================

static void test_stored_input_is_seen_before_inputs_table_is_live(void) {
    inputsTableIsLive = false;   // the exact state at the top of setup()
    const char* sensors[] = { "VDO_120C" };
    const uint8_t pins[]  = { 7 };
    writeStore(sensors, pins, 1);

    // inputs[] itself is still blank (setUp() cleared it) — the probe cannot
    // be reading THAT and getting the right answer.
    TEST_ASSERT_NULL(getInputByPin(7));
    TEST_ASSERT_TRUE(inputHoldsPin(7));
    TEST_ASSERT_FALSE(inputHoldsPin(8));   // an unrelated pin is not "held"
}

// The #351/#358 failure mode restated for boot: a bus claim over a pin a
// STORED (not-yet-loaded) input occupies must still be refused.
static void test_bus_claim_refused_against_a_stored_input_before_load(void) {
    inputsTableIsLive = false;
    const char* sensors[] = { "VDO_120C" };
    const uint8_t pins[]  = { 19 };
    writeStore(sensors, pins, 1);

    const uint8_t busPins[2] = { 18, 19 };
    TEST_ASSERT_FALSE(claimPins(busPins, 2, PIN_RESERVED, PIN_RANK_BUS, "I2C", OWNER_WIRE));
    TEST_ASSERT_EQUAL(0, getPinRegistrySize());
}

// #598: a stored input in a store that fails its checksum never loads, so it
// holds no pin. Before, it did: SD's chip select on that pin was refused, the
// card never mounted, and the advice to CLEAR the input couldn't be followed.
static void test_corrupt_store_holds_no_pin_before_load(void) {
    inputsTableIsLive = false;
    const char* sensors[] = { "VDO_120C" };
    const uint8_t pins[]  = { 10 };   // say, SD_PIN
    writeStore(sensors, pins, 1);
    TEST_ASSERT_TRUE(inputHoldsPin(10));   // sound store: held

    flipStoredInputByte(0);
    inputStoreForgetValidity();
    TEST_ASSERT_FALSE(inputHoldsPin(10));
    const uint8_t cs = 10;
    TEST_ASSERT_TRUE(claimPins(&cs, 1, PIN_RESERVED, PIN_RANK_BUILTIN, "SD CS", "SD card"));
}

// The remembered answer follows the store: SAVE and RESET forget it.
static void test_save_and_reset_refresh_the_remembered_answer(void) {
    inputsTableIsLive = false;
    const char* sensors[] = { "VDO_120C" };
    const uint8_t pins[]  = { 7 };
    writeStore(sensors, pins, 1);
    TEST_ASSERT_TRUE(inputHoldsPin(7));    // remembered: valid

    resetInputConfig();                    // header zeroed
    TEST_ASSERT_FALSE(inputHoldsPin(7));

    inputs[0].pin = 7;                     // one input in RAM, saved
    TEST_ASSERT_TRUE(saveInputConfig());
    inputs[0].pin = 0xFF;
    TEST_ASSERT_TRUE(inputHoldsPin(7));    // the saved store, not the reset one
}

// pin 0xFF is BOTH "no such pin on this platform" (bus_defaults) and the
// free-slot sentinel inputs[] uses — the boot-window scan must not confuse
// "no records reference pin 0xFF" with "pin 0xFF is held".
static void test_boot_window_probe_does_not_misread_the_free_slot_sentinel(void) {
    inputsTableIsLive = false;
    EEPROM.clear();   // no store at all — every slot would read 0x00 if BSS-zero were consulted
    TEST_ASSERT_FALSE(inputHoldsPin(0));
    TEST_ASSERT_FALSE(inputHoldsPin(0xFF));
}

// Regression: loadInputConfig() validates record i by asking
// the SAME store (via the boot-window probe above) whether the pin is already
// held — WHILE record i's own bytes are still sitting right there in EEPROM,
// unapplied. Without self-exclusion by record index, every legitimate single
// input record "conflicted" with itself and was silently dropped on every
// boot (#385 follow-up). Reaching it requires a properly checksummed store:
// a stub that skips the checksum is rejected earlier, before this code runs.
static void test_loadInputConfig_does_not_self_conflict_its_own_records(void) {
    // The real boot state (setUp() flips this true for the OTHER tests in
    // this file, which drive inputs[] directly — undo that here): before
    // initInputManager() runs, inputs[] is not live yet, which is exactly the
    // condition that has to hold for this regression to be reachable at all.
    inputsTableIsLive = false;
    const char* sensors[] = { "VDO_120C" };
    const uint8_t pins[]  = { 7 };
    writeValidStore(sensors, pins, 1);

    TEST_ASSERT_TRUE(initInputManager());
    TEST_ASSERT_NOT_NULL_MESSAGE(getInputByPin(7),
        "a lone stored record must survive its own load, not self-conflict");
}

// The same load, with TWO records on DIFFERENT pins — both must survive, not
// just whichever happens to be checked first.
static void test_loadInputConfig_does_not_self_conflict_multiple_records(void) {
    inputsTableIsLive = false;
    const char* sensors[] = { "VDO_120C", "VDO_120C" };
    const uint8_t pins[]  = { 7, 9 };
    writeValidStore(sensors, pins, 2);

    TEST_ASSERT_TRUE(initInputManager());
    TEST_ASSERT_NOT_NULL(getInputByPin(7));
    TEST_ASSERT_NOT_NULL(getInputByPin(9));
}

// A GENUINE duplicate (two stored records naming the SAME pin) must still be
// caught — self-exclusion must be scoped to exactly the record being checked,
// not to "any record sharing this pin".
static void test_loadInputConfig_still_catches_a_genuine_duplicate_pin(void) {
    const char* sensors[] = { "VDO_120C", "VDO_120C" };
    const uint8_t pins[]  = { 7, 7 };
    writeValidStore(sensors, pins, 2);

    TEST_ASSERT_TRUE(initInputManager());
    // Exactly one of the two survives (the first one loaded); the record
    // count is what proves the second was refused, not silently merged.
    TEST_ASSERT_NOT_NULL(getInputByPin(7));
    uint8_t occupied = 0;
    for (uint8_t i = 0; i < MAX_INPUTS; i++) if (inputs[i].pin != 0xFF) occupied++;
    TEST_ASSERT_EQUAL_UINT8(1, occupied);
}

// saveInputConfig() in this binary (the outputs tests below): the watchdog
// and the control-engine counts it reads
void watchdogReset() {}
WatchdogScope::WatchdogScope(uint16_t, const char*) {}
WatchdogScope::~WatchdogScope() {}
#if INCLUDE_RULES_ENGINE
uint8_t rulesRuleCount() { return 0; }
uint8_t rulesActionCount() { return 0; }
uint8_t rulesActionLinkCount() { return 0; }
#endif

// #612 phase 2b-1: the outputs section rides in the same store. Saved last,
// budgeted first, each record checked on load, and the counts and layout
// fold into the checksum so an earlier layout under the same version is
// rejected instead of read with the wrong shape.
static void test_outputs_survive_save_and_load(void) {
    outputsClear();
    outputCreate(FMT_ELM327, OT_BLE, true);
    const uint8_t rd = outputCreate(FMT_REALDASH, OT_USB, false);
    outputRecord(rd)->interval = 250;
    TEST_ASSERT_TRUE(saveInputConfig());
    outputsClear();
    TEST_ASSERT_TRUE(loadInputConfig());
    TEST_ASSERT_EQUAL_UINT8(2, outputCount());
    TEST_ASSERT_EQUAL(FMT_ELM327, outputFormatOf(0));
    TEST_ASSERT_TRUE(outputIsEnabled(0));
    TEST_ASSERT_EQUAL_UINT16(250, outputRecord(rd)->interval);
    outputsClear();
}

static void test_a_stored_output_this_board_cant_run_is_dropped(void) {
    outputsClear();
    outputCreate(FMT_CSV, OT_USB, true);
    TEST_ASSERT_TRUE(saveInputConfig());
    // Corrupt the record in place to an OBD output (not built here), and
    // re-checksum so only the record check can catch it
    ConfigStoreHeader h;
    EEPROM.get(0, h);
    const size_t at = EEPROM_HEADER_SIZE + (size_t)h.numInputs * EEPROM_INPUT_SIZE
#if INCLUDE_RULES_ENGINE
                      + (size_t)h.numRules * sizeof(Rule) + (size_t)h.numActions * sizeof(Action)
                      + (size_t)h.numLinks * sizeof(ActionLink)
#endif
                      ;
    OutputRecord r;
    EEPROM.get(at, r);
    h.checksum ^= xorBytes(&r, sizeof(r));
    r.format = FMT_OBD;
    r.transport = OT_CAN1;
    r.interval = 0;
    h.checksum ^= xorBytes(&r, sizeof(r));
    EEPROM.put(at, r);
    EEPROM.put(0, h);
    outputsClear();
    TEST_ASSERT_TRUE(loadInputConfig());
    TEST_ASSERT_EQUAL_UINT8(0, outputCount());
}

static void test_a_store_of_an_earlier_layout_is_rejected(void) {
    outputsClear();
    TEST_ASSERT_TRUE(saveInputConfig());
    ConfigStoreHeader h;
    EEPROM.get(0, h);
    h.checksum ^= (uint8_t)(ARENA_LAYOUT ^ 0x2A);   // as if written by another layout
    EEPROM.put(0, h);
    TEST_ASSERT_FALSE(loadInputConfig());
}

// One per kind on load: a store with two ELM327-on-BLE records (a hand-edited
// or merged store; OUTPUT ADD can't make one) keeps the lower id only
static void test_a_second_one_per_kind_output_is_dropped_on_load(void) {
    outputsClear();
    outputCreate(FMT_ELM327, OT_BLE, true);           // id 0
    outputCreate(FMT_CSV, OT_USB, true);              // id 1
    OutputRecord twin = *outputRecord(0);
    twin.id = 2;
    outputRecords[2] = twin;                          // a second ELM327 on BLE
    TEST_ASSERT_TRUE(saveInputConfig());
    outputsClear();
    TEST_ASSERT_TRUE(loadInputConfig());
    TEST_ASSERT_EQUAL_UINT8(2, outputCount());
    TEST_ASSERT_EQUAL(FMT_ELM327, outputFormatOf(0));
    TEST_ASSERT_EQUAL(FMT_CSV, outputFormatOf(1));
    TEST_ASSERT_FALSE(outputExists(2));
    outputsClear();
}

// ... and when the lower one is disabled, the enabled one keeps the slot
static void test_the_enabled_one_per_kind_output_wins_on_load(void) {
    outputsClear();
    outputCreate(FMT_ELM327, OT_BLE, false);          // id 0, disabled
    OutputRecord twin = *outputRecord(0);
    twin.id = 2;
    twin.enabled = 1;
    outputRecords[2] = twin;                          // id 2, enabled
    TEST_ASSERT_TRUE(saveInputConfig());
    outputsClear();
    TEST_ASSERT_TRUE(loadInputConfig());
    TEST_ASSERT_FALSE(outputExists(0));
    TEST_ASSERT_TRUE(outputIsEnabled(2));
    outputsClear();
}

// A store of the earlier layout was checksummed from 0, so the seed must never
// be 0, whatever the counts: here they XOR to ARENA_LAYOUT
static void test_the_checksum_seed_is_never_zero(void) {
    ConfigStoreHeader h;
    memset(&h, 0, sizeof(h));
    h.numRules = 0x20;
    h.numInputs = (uint8_t)(ARENA_LAYOUT ^ 0x20);     // counts that cancel the layout
    TEST_ASSERT_EQUAL_HEX8(ARENA_LAYOUT, (uint8_t)(h.numInputs ^ h.numRules));
    TEST_ASSERT_NOT_EQUAL(0, arenaChecksumSeed(h));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_outputs_survive_save_and_load);
    RUN_TEST(test_a_second_one_per_kind_output_is_dropped_on_load);
    RUN_TEST(test_the_enabled_one_per_kind_output_wins_on_load);
    RUN_TEST(test_the_checksum_seed_is_never_zero);
    RUN_TEST(test_a_stored_output_this_board_cant_run_is_dropped);
    RUN_TEST(test_a_store_of_an_earlier_layout_is_rejected);
    RUN_TEST(test_i2c_claim_refused_when_an_input_holds_a_bus_pin);
    RUN_TEST(test_spi_claim_refused_when_an_input_holds_a_bus_pin);
    RUN_TEST(test_can_claim_refused_when_an_input_holds_a_bus_pin);
    RUN_TEST(test_claim_succeeds_when_no_input_is_in_the_way);
    RUN_TEST(test_reclaim_by_the_same_owner_still_succeeds);
    RUN_TEST(test_absent_pins_are_not_an_input_conflict);
    RUN_TEST(test_registry_owner_is_still_a_conflict);
    RUN_TEST(test_unregistered_probe_falls_back_to_the_registry);

    RUN_TEST(test_i2c_sensor_declares_an_i2c_need);
    RUN_TEST(test_thermocouple_declares_an_spi_need);
    RUN_TEST(test_analog_and_digital_sensors_need_no_bus);
    RUN_TEST(test_unknown_sensor_hash_needs_no_bus);
    RUN_TEST(test_display_is_one_more_voter);
    RUN_TEST(test_sd_votes_spi_only_on_an_external_cs);
    RUN_TEST(test_spi_can_cs_votes_spi);

    RUN_TEST(test_stored_i2c_sensor_asks_for_the_i2c_bus);
    RUN_TEST(test_stored_thermocouple_asks_for_the_spi_bus);
    RUN_TEST(test_record_order_does_not_change_the_answer);
    RUN_TEST(test_both_buses_can_be_needed_at_once);
    RUN_TEST(test_analog_only_config_asks_for_nothing);
    RUN_TEST(test_blank_eeprom_asks_for_nothing);
    RUN_TEST(test_foreign_store_version_asks_for_nothing);
    RUN_TEST(test_impossible_record_count_asks_for_nothing);
    RUN_TEST(test_corrupt_store_asks_for_nothing);
#if INCLUDE_RULES_ENGINE
    RUN_TEST(test_valid_load_releases_old_relays_once);
#endif
#if INCLUDE_RULES_ENGINE
    RUN_TEST(test_store_corrupt_only_in_the_rules_section_asks_for_nothing);
#endif

    RUN_TEST(test_stored_input_is_seen_before_inputs_table_is_live);
    RUN_TEST(test_bus_claim_refused_against_a_stored_input_before_load);
    RUN_TEST(test_corrupt_store_holds_no_pin_before_load);
    RUN_TEST(test_stored_thermocouples_are_deselected);
    RUN_TEST(test_deselect_leaves_a_pin_it_does_not_own);
    RUN_TEST(test_deselect_ignores_a_store_that_will_not_load);
    RUN_TEST(test_save_and_reset_refresh_the_remembered_answer);
    RUN_TEST(test_boot_window_probe_does_not_misread_the_free_slot_sentinel);

    RUN_TEST(test_loadInputConfig_does_not_self_conflict_its_own_records);
    RUN_TEST(test_loadInputConfig_does_not_self_conflict_multiple_records);
    RUN_TEST(test_loadInputConfig_still_catches_a_genuine_duplicate_pin);
    return UNITY_END();
}
