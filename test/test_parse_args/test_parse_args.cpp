// Native unit test: reading pins and record ids from a command (#818). atoi()
// made pin 0, rule #0 and action #0 the target of any typo.
#include <unity.h>
#include <Arduino.h>
#include <string.h>

#include "../../src/console/parse_args.cpp"
#include "../../src/core/message_api.cpp"
#include "../../src/core/log_filter.cpp"

Input inputs[MAX_INPUTS];
void applyLogFilterConfig() {}

// A Teensy 4.1-like board: 55 digital pins, A0..A13 = 14..27, A14..A17 = 38..41
uint8_t analogPinCount() { return 18; }
uint8_t analogPinForIndex(uint8_t i) { return i >= 18 ? 0xFF : (i < 14 ? 14 + i : 24 + i); }
bool boardHasPin(uint8_t pin) { return pin < 55; }

// The console, as far as msg is concerned: keeps what is printed
class Capture : public TransportInterface {
public:
    char out[256] = {0};
    size_t len = 0;
    size_t write(uint8_t c) override { if (len < sizeof(out) - 1) { out[len++] = (char)c; out[len] = '\0'; } return 1; }
    size_t write(const uint8_t* b, size_t n) override { for (size_t i = 0; i < n; i++) write(b[i]); return n; }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
    const char* getName() const override { return "CAPTURE"; }
    uint8_t getCapabilities() const override { return 0; }
    TransportState getState() const override { return TRANSPORT_CONNECTED; }
    bool begin() override { return true; }
    void end() override {}
    void update() override {}
    void clear() { len = 0; out[0] = '\0'; }
};
static Capture reply;
static TransportInterface* sink(bool secondary) { return secondary ? nullptr : &reply; }

static bool valid;
static uint8_t pin(const char* text) {
    reply.clear();
    valid = false;
    return parsePin(text, &valid);
}

void setUp(void) {
    memset(inputs, 0, sizeof(inputs));
    for (uint8_t i = 0; i < MAX_INPUTS; i++) inputs[i].pin = 0xFF;
    setMessageSinkResolver(PLANE_CONTROL, sink);
}
void tearDown(void) {}

static void test_uint_is_digits_only_and_in_range(void) {
    uint16_t v = 77;
    const char* bad[] = { "", "x", "D5", "5V", "2x4", "-1", "+1", " 1", "1 ", "1.0", "0x10", "256", "65536", "4294967296" };
    for (const char* t : bad) TEST_ASSERT_FALSE_MESSAGE(parseUint(t, 255, &v), t);
    TEST_ASSERT_FALSE(parseUint(nullptr, 255, &v));
    TEST_ASSERT_EQUAL_UINT16(77, v);                       // a refusal leaves it alone
    TEST_ASSERT_TRUE(parseUint("0", 255, &v));     TEST_ASSERT_EQUAL_UINT16(0, v);
    TEST_ASSERT_TRUE(parseUint("007", 255, &v));   TEST_ASSERT_EQUAL_UINT16(7, v);
    TEST_ASSERT_TRUE(parseUint("255", 255, &v));   TEST_ASSERT_EQUAL_UINT16(255, v);
    TEST_ASSERT_TRUE(parseUint("65535", 0xFFFF, &v)); TEST_ASSERT_EQUAL_UINT16(65535, v);
}

static void test_record_id_never_falls_back_to_zero(void) {
    uint8_t id = 77;
    const char* bad[] = { "x", "", "3x", "255", "256", "257", "-1", "NONE" };   // 256 wrapped to #0
    for (const char* t : bad) TEST_ASSERT_FALSE_MESSAGE(parseRecordId(t, &id), t);
    TEST_ASSERT_EQUAL_UINT8(77, id);
    TEST_ASSERT_TRUE(parseRecordId("0", &id));   TEST_ASSERT_EQUAL_UINT8(0, id);
    TEST_ASSERT_TRUE(parseRecordId("254", &id)); TEST_ASSERT_EQUAL_UINT8(254, id);
}

static void test_a_mistyped_pin_is_refused_and_named(void) {
    const char* bad[] = { "D5", "X", "GPIO4", "5V", "2x4", "A", "Ax", "A2x", "AMBIENT", "", "-1", "I2C:", "I2C:x", "i2c:1x", "CAN:x", "CAN:" };
    for (const char* t : bad) {
        pin(t);
        TEST_ASSERT_FALSE_MESSAGE(valid, t);
        char want[32];
        snprintf(want, sizeof(want), "ERROR: '%s' is not a pin", t);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(reply.out, want), reply.out);
    }
}

static void test_real_pins_still_parse(void) {
    TEST_ASSERT_EQUAL_UINT8(0, pin("0"));     TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(24, pin("024"));  TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(54, pin("54"));   TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(16, pin("A2"));   TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(38, pin("a14"));  TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_STRING("", reply.out);
}

static void test_a_pin_the_board_lacks_is_refused(void) {
    const char* bad[] = { "55", "255", "256", "300", "A18", "A256", "I2C:13", "I2C:256", "CAN:32", "CAN:256" };
    for (const char* t : bad) {
        pin(t);
        TEST_ASSERT_FALSE_MESSAGE(valid, t);
        TEST_ASSERT_NOT_NULL_MESSAGE(strstr(reply.out, "ERROR: "), t);
    }
}

static void test_virtual_slots(void) {
    TEST_ASSERT_EQUAL_UINT8(0xF0, pin("I2C:0"));   TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(0xFC, pin("i2c:12"));  TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(0xC0, pin("Can:0"));   TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(0xDF, pin("CAN:31"));  TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(0xF0, pin("I2C"));     TEST_ASSERT_TRUE(valid);
    TEST_ASSERT_EQUAL_UINT8(0xC0, pin("can"));     TEST_ASSERT_TRUE(valid);
    inputs[0].pin = 0xF3;
    inputs[1].pin = 0xC1;
    TEST_ASSERT_EQUAL_UINT8(0xF4, pin("i2c"));     // the next free slot
    TEST_ASSERT_EQUAL_UINT8(0xC2, pin("CAN"));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_uint_is_digits_only_and_in_range);
    RUN_TEST(test_record_id_never_falls_back_to_zero);
    RUN_TEST(test_a_mistyped_pin_is_refused_and_named);
    RUN_TEST(test_real_pins_still_parse);
    RUN_TEST(test_a_pin_the_board_lacks_is_refused);
    RUN_TEST(test_virtual_slots);
    return UNITY_END();
}
