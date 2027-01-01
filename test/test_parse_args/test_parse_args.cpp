// Native unit test: reading the numbers in a command (#818, #819). atoi()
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

static void test_uint32_never_wraps(void) {
    uint32_t v = 77;
    TEST_ASSERT_TRUE(parseUint32("4294967295", 0xFFFFFFFFUL, &v)); TEST_ASSERT_EQUAL_UINT32(4294967295UL, v);
    v = 77;
    const char* bad[] = { "4294967296", "42949672950", "99999999999999999999", "96OO", "10s", "" };
    for (const char* t : bad) TEST_ASSERT_FALSE_MESSAGE(parseUint32(t, 0xFFFFFFFFUL, &v), t);
    TEST_ASSERT_FALSE(parseUint32("50000001", 50000000, &v));
    TEST_ASSERT_EQUAL_UINT32(77, v);
    TEST_ASSERT_TRUE(parseUint32("50000000", 50000000, &v));
    TEST_ASSERT_TRUE(parseUint32("0", 0, &v));
    TEST_ASSERT_FALSE(parseUint32("1", 0, &v));
    // Every value against every small maximum: 9 is above 8 with one digit too
    for (uint32_t max = 0; max <= 30; max++) {
        for (uint32_t n = 0; n <= 320; n++) {
            char t[8]; snprintf(t, sizeof(t), "%u", (unsigned)n);
            TEST_ASSERT_EQUAL_MESSAGE(n <= max, parseUint32(t, max, &v), t);
        }
    }
}

static void test_number_takes_the_whole_text(void) {
    float v = 77;
    const char* bad[] = { "", "12O", "1OO", "1,5", "x", "nan", "inf", "-inf", "infinity", "0x10", " 1", "1 ",
                          "1.2.3", "-", ".", "e5", "1e", "--1", "1e99", "5V" };
    for (const char* t : bad) TEST_ASSERT_FALSE_MESSAGE(parseNumber(t, &v), t);
    TEST_ASSERT_FALSE(parseNumber(nullptr, &v));
    TEST_ASSERT_EQUAL_FLOAT(77, v);
    struct { const char* t; float want; } ok[] = { {"0", 0}, {"-40", -40}, {"+3", 3}, {"120.5", 120.5f}, {".5", .5f},
        {"5.", 5}, {"-6.75e-4", -6.75e-4f}, {"1.87E-9", 1.87e-9f}, {"1e+3", 1000}, {"0.00000008775", 8.775e-8f} };
    for (auto& c : ok) {
        TEST_ASSERT_TRUE_MESSAGE(parseNumber(c.t, &v), c.t);
        TEST_ASSERT_EQUAL_FLOAT(c.want, v);
    }
}

static void test_pid_literal_does_not_wrap(void) {
    uint16_t v = 77;
    const char* bad[] = { "", "0x", "COOLANT", "0xG1", "1F", "12x", "-5", "0x-5", " 5" };
    for (const char* t : bad) TEST_ASSERT_FALSE_MESSAGE(parsePidLiteral(t, &v), t);
    TEST_ASSERT_EQUAL_UINT16(77, v);
    TEST_ASSERT_TRUE(parsePidLiteral("12", &v));    TEST_ASSERT_EQUAL_UINT16(12, v);
    TEST_ASSERT_TRUE(parsePidLiteral("0x0C", &v));  TEST_ASSERT_EQUAL_UINT16(12, v);
    TEST_ASSERT_TRUE(parsePidLiteral("0Xff", &v));  TEST_ASSERT_EQUAL_UINT16(255, v);
    TEST_ASSERT_TRUE(parsePidLiteral("0x000C", &v)); TEST_ASSERT_EQUAL_UINT16(12, v);
    const char* big[] = { "256", "268", "0x100", "0x10C", "65548", "0x1000C", "4294967308", "0x10000000C" };
    for (const char* t : big) {
        TEST_ASSERT_TRUE_MESSAGE(parsePidLiteral(t, &v), t);   // 268 imported PID 12
        TEST_ASSERT_TRUE_MESSAGE(v > 0xFF, t);
    }
}

static void test_readers_name_what_they_refuse(void) {
    uint32_t u = 77;
    reply.clear();
    TEST_ASSERT_FALSE(readWhole("2OOO", 65535, &u));
    TEST_ASSERT_NOT_NULL(strstr(reply.out, "ERROR: '2OOO' is not a whole number from 0 to 65535"));
    float v[3] = { 1, 2, 3 };
    const char* args[] = { "0.5", "4,5", "x" };
    reply.clear();
    TEST_ASSERT_FALSE(readNumbers(args, 3, v));
    TEST_ASSERT_NOT_NULL(strstr(reply.out, "ERROR: '4,5' is not a number"));
    TEST_ASSERT_NULL(strstr(reply.out, "'x'"));
    reply.clear();
    TEST_ASSERT_TRUE(readNumbers(args, 1, v));
    TEST_ASSERT_TRUE(readWhole("2000", 65535, &u));
    TEST_ASSERT_EQUAL_STRING("", reply.out);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_uint_is_digits_only_and_in_range);
    RUN_TEST(test_record_id_never_falls_back_to_zero);
    RUN_TEST(test_a_mistyped_pin_is_refused_and_named);
    RUN_TEST(test_real_pins_still_parse);
    RUN_TEST(test_a_pin_the_board_lacks_is_refused);
    RUN_TEST(test_virtual_slots);
    RUN_TEST(test_uint32_never_wraps);
    RUN_TEST(test_number_takes_the_whole_text);
    RUN_TEST(test_pid_literal_does_not_wrap);
    RUN_TEST(test_readers_name_what_they_refuse);
    return UNITY_END();
}
