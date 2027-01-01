// Native unit test: SYSTEM PINS JSON (#817), the list a client offers digital
// pins from. It must agree with what a claim would say, so the real registry
// and ownership predicate are linked in; only the inputs and the stored bus
// selection are stand-ins.
#include <unity.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <string>

// The core and board.h this test plays: pins 0..19, A0..A2 at 14..16, and one
// ADC-only analog name past the digital range. The host's default buses put
// I2C0 on 18/19 and SPI0 on 11/12/13.
#undef A0
#define A0 14
#define A1 15
#define A2 16
#define A3 64
#define NUM_DIGITAL_PINS 20
#define NUM_ANALOG_INPUTS 4
#define ARDUINO_TEENSY41   // boardName() wants one
#define SUPPORTS_JSON_EXPORT 1
#define BOARD_CAUTION_PINS { 3, "Start-up pin" }, { 13, "On-board LED" }

#include "../../src/core/transport_interface.h"
#include "../../src/hal/bus_defaults.h"
#include "../../src/buses/pinctrl/board_pins.cpp"
#include "../../src/buses/pinctrl/bus_pin_roles.cpp"
#include "../../src/buses/pinctrl/pin_registry.cpp"
#include "../../src/buses/pinctrl/pin_owner.cpp"
#include "../../src/console/pins_json.cpp"

MessageAPI msg;
LogFilter::LogFilter() {}
TransportInterface* messageSink(MessagePlane, bool) { return nullptr; }
size_t MessageStream::error(const char*, const char*, ...) { return 0; }
void watchdogReset() {}

static Input g_input;
static bool  g_hasInput;
Input* getInputByPin(uint8_t pin) { return g_hasInput && g_input.pin == pin ? &g_input : nullptr; }

Action actions[MAX_ACTIONS];

static uint8_t g_pendingBusPin;
bool storedBusHoldsPin(uint8_t pin, const char*, const char** desc) {
    if (pin != g_pendingBusPin) return false;
    if (desc) *desc = "CAN2";
    return true;
}

class StringPrint : public Print {
public:
    std::string s;
    size_t write(uint8_t c) override { s += (char)c; return 1; }
};

static JsonDocument doc;
static JsonObject entry(uint8_t pin) {
    for (JsonObject o : doc.as<JsonArray>()) if (o["pin"] == pin) return o;
    return JsonObject();
}
static void read() {
    StringPrint out;
    writePinsJson(out);
    TEST_ASSERT_TRUE(deserializeJson(doc, out.s) == DeserializationError::Ok);
}

void setUp(void) {
    initPinRegistry();
    g_hasInput = false;
    g_pendingBusPin = 0xFF;
    for (Action& a : actions) a.id = RULES_ID_NONE;
}
void tearDown(void) {}

static void test_every_digital_pin_once_and_nothing_else(void) {
    read();
    TEST_ASSERT_EQUAL(20, doc.as<JsonArray>().size());
    for (uint8_t p = 0; p < 20; p++) TEST_ASSERT_EQUAL_UINT8(p, doc[p]["pin"].as<uint8_t>());
    TEST_ASSERT_TRUE(entry(64).isNull());   // ADC-only A3
}

static void test_an_open_pin_has_no_holder(void) {
    read();
    TEST_ASSERT_EQUAL_STRING("open", entry(5)["state"]);
    TEST_ASSERT_EQUAL_STRING("5", entry(5)["label"]);
    TEST_ASSERT_EQUAL_STRING("A2", entry(16)["label"]);
    TEST_ASSERT_TRUE(entry(5)["by"].isNull());
    TEST_ASSERT_TRUE(entry(5)["busRole"].isNull());
    TEST_ASSERT_TRUE(entry(5)["caution"].isNull());
}

static void test_a_registered_pin_names_its_holder(void) {
    const uint8_t pin = 6;
    TEST_ASSERT_TRUE(claimPins(&pin, 1, PIN_BUZZER, PIN_RANK_BUILTIN, "T", "Buzzer"));
    read();
    TEST_ASSERT_EQUAL_STRING("in_use", entry(6)["state"]);
    TEST_ASSERT_EQUAL_STRING("Buzzer", entry(6)["by"]);
}

// Disabled too: its stored row still keeps the pin.
static void test_an_input_names_itself(void) {
    memset(&g_input, 0, sizeof(g_input));
    g_input.pin = 7;
    strcpy(g_input.displayName, "Oil \"Level\"");
    g_hasInput = true;
    read();
    TEST_ASSERT_EQUAL_STRING("input", entry(7)["state"]);
    TEST_ASSERT_EQUAL_STRING("Oil \"Level\"", entry(7)["by"]);
}

// A bus selected and not started is in no registry entry, yet SET refuses it.
// It goes by its own name: a pin can carry the signals of several buses.
static void test_a_selected_bus_not_started_is_not_open(void) {
    g_pendingBusPin = 18;
    read();
    TEST_ASSERT_EQUAL_STRING("in_use", entry(18)["state"]);
    TEST_ASSERT_EQUAL_STRING("CAN2", entry(18)["by"]);
    TEST_ASSERT_EQUAL_STRING("I2C0 SDA", entry(18)["busRole"]);
    TEST_ASSERT_EQUAL_STRING("open", entry(19)["state"]);
    TEST_ASSERT_EQUAL_STRING("I2C0 SCL", entry(19)["busRole"]);
}

// Its claim was refused and the pin has come free since: the next sync takes it.
static void test_a_relay_not_driven_still_has_its_pin(void) {
    actions[1].id = 3;
    actions[1].type = ACT_RELAY;
    actions[1].target = 9;
    read();
    TEST_ASSERT_EQUAL_STRING("in_use", entry(9)["state"]);
    TEST_ASSERT_EQUAL_STRING("Action #3 (not driven)", entry(9)["by"]);
}

static void test_a_poor_choice_stays_open_with_its_reason(void) {
    read();
    TEST_ASSERT_EQUAL_STRING("open", entry(3)["state"]);
    TEST_ASSERT_EQUAL_STRING("Start-up pin", entry(3)["caution"]);
    TEST_ASSERT_EQUAL_STRING("On-board LED", entry(13)["caution"]);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_every_digital_pin_once_and_nothing_else);
    RUN_TEST(test_an_open_pin_has_no_holder);
    RUN_TEST(test_a_registered_pin_names_its_holder);
    RUN_TEST(test_an_input_names_itself);
    RUN_TEST(test_a_selected_bus_not_started_is_not_open);
    RUN_TEST(test_a_relay_not_driven_still_has_its_pin);
    RUN_TEST(test_a_poor_choice_stays_open_with_its_reason);
    return UNITY_END();
}
