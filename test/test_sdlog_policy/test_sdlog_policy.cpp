// Native unit test: the SD logger's policy against a fake LogFileSink (#692).
//
// The format (outputs/formats/output_sdlog.cpp) decides when a file opens,
// rolls, retries and gives up; the sink only does the card work. With the card
// work behind an interface the policy runs on the host:
//   - no file in CONFIG; the first row in RUN opens one, header then row;
//   - an input-set change rolls a WIDE file, never a LONG one;
//   - nothing routed closes the file and opens none;
//   - a failed write reopens once; a second failure latches; 60 good rows
//     after the reopen re-arm the single retry;
//   - a pulled card latches "removed" and closes WITHOUT a flush first;
//   - a failed flush counts as a write failure;
//   - no sink, or no card mounted, latches instead of retrying every tick.
#include <unity.h>
#include <Arduino.h>
#include <string.h>
#include <string>
#include <vector>

#define INCLUDE_SD_LOGGING 1
#include "../../src/outputs/formats/output_sdlog.cpp"

// ===== The fake card =====

struct FakeSink : public LogFileSink {
    bool        mountedV = true, present = true, open = false, failNextCreate = false;
    bool        failWrites = false, failSync = false;
    int         opens = 0, closes = 0, closesWithFlush = 0, syncs = 0, probes = 0;
    uint16_t    index = 0;
    std::string cur;                       // the open file's contents
    std::vector<std::string> files;        // every file, closed or open, in order
    uint64_t    closedBytes = 0;

    bool mounted() override { return mountedV; }
    bool mediaPresent() override { probes++; return present; }
    bool openNext(char* name, size_t len, bool& exhausted) override {
        exhausted = false;
        snprintf(name, len, "LOG%04u.CSV", (unsigned)++index);
        if (failNextCreate) { failNextCreate = false; return false; }
        open = true; opens++; failWrites = false; cur.clear();
        return true;
    }
    bool isOpen() override { return open; }
    bool sync() override { syncs++; return !failSync; }
    void close(bool flushFirst) override {
        if (!open) return;
        closes++; if (flushFirst) closesWithFlush++;
        closedBytes += cur.size();
        files.push_back(cur);
        open = false;
    }
    bool writeFailed() override { return failWrites; }
    void clearError() override { failWrites = false; }
    uint64_t bytesWritten() override { return closedBytes + (open ? cur.size() : 0); }
    size_t write(uint8_t c) override { cur.push_back((char)c); return 1; }
};

static FakeSink* g_sink;

// ===== Firmware stand-ins =====

Input inputs[MAX_INPUTS];
static bool g_config = false;
bool isInConfigMode() { return g_config; }
static OutputRecord g_rec = {0, FMT_CSV, OT_SD, 1, SDLOG_FORMAT_WIDE, 0, 100};
OutputRecord* outputRecord(uint8_t id) { return id == 0 ? &g_rec : nullptr; }
WatchdogScope::WatchdogScope(uint16_t, const char*) {}
WatchdogScope::~WatchdogScope() {}
float convertFromBaseUnits(float v, uint8_t) { return v; }
const char* getUnitStringByIndex(uint8_t) { return "C"; }
MessageAPI msg;
TransportInterface* messageSink(MessagePlane, bool) { return nullptr; }
LogFilter::LogFilter() {}
size_t MessageStream::error(const char*, const char*, ...) { return 0; }
size_t MessageStream::warn(const char*, const char*, ...) { return 0; }
size_t MessageStream::info(const char*, const char*, ...) { return 0; }
size_t MessageStream::debug(const char*, const char*, ...) { return 0; }

static void addInput(uint8_t slot, const char* abbr, float v) {
    inputs[slot].pin = slot + 1;
    inputs[slot].flags.isEnabled = true;
    inputs[slot].routeMask = 1;            // output id 0
    strncpy(inputs[slot].abbrName, abbr, sizeof(inputs[slot].abbrName) - 1);
    inputs[slot].value = v;
}

// One sample tick past the interval
static void tick() { g_test_now += 100; updateSDLog(); }

void setUp(void) {
    static FakeSink sink;
    sink = FakeSink();
    g_sink = &sink;
    memset(inputs, 0, sizeof(inputs));
    for (auto& in : inputs) in.pin = 0xFF;
    g_config = false;
    g_rec.option = SDLOG_FORMAT_WIDE;
    g_test_now = 1000;
    sdLogSetSink(g_sink);
    addInput(0, "CLT", 87.5f);
    initSDLog(0);
}
void tearDown(void) {}

static void test_config_opens_nothing_run_writes_header_then_row(void) {
    g_config = true;
    initSDLog(0);
    tick(); tick();
    TEST_ASSERT_EQUAL(0, g_sink->opens);

    g_config = false;
    tick();
    TEST_ASSERT_EQUAL(1, g_sink->opens);
    TEST_ASSERT_EQUAL_STRING("millis,CLT_C\n1300,87.50\n", g_sink->cur.c_str());
    TEST_ASSERT_TRUE(sdLogIsActive());
    TEST_ASSERT_EQUAL_STRING("LOG0001.CSV", sdLogFileName());
    TEST_ASSERT_EQUAL_UINT32(1, sdLogRowsWritten());
}

static void test_wide_rolls_on_input_change_long_does_not(void) {
    tick();
    addInput(1, "OILP", 3.0f);
    tick();
    TEST_ASSERT_EQUAL(2, g_sink->opens);
    TEST_ASSERT_EQUAL_STRING("millis,CLT_C,OILP_C\n1200,87.50,3.00\n", g_sink->cur.c_str());

    g_rec.option = SDLOG_FORMAT_LONG;   // a layout change rolls too
    tick();
    TEST_ASSERT_EQUAL(3, g_sink->opens);
    inputs[1].pin = 0xFF;               // LONG rows describe themselves
    tick();
    TEST_ASSERT_EQUAL(3, g_sink->opens);
}

static void test_nothing_routed_closes_and_opens_none(void) {
    tick();
    inputs[0].routeMask = 0;
    tick(); tick();
    TEST_ASSERT_EQUAL(1, g_sink->opens);
    TEST_ASSERT_FALSE(g_sink->open);
    TEST_ASSERT_EQUAL(1, g_sink->closesWithFlush);
}

static void test_write_failure_reopens_once_then_latches(void) {
    tick();
    g_sink->failWrites = true;
    tick();                                   // fails: reopen
    TEST_ASSERT_EQUAL(2, g_sink->opens);
    TEST_ASSERT_FALSE(sdLogIsFaulted());
    g_sink->failWrites = true;
    tick();                                   // fails again: latch
    TEST_ASSERT_TRUE(sdLogIsFaulted());
    TEST_ASSERT_FALSE(sdLogCardRemoved());
    TEST_ASSERT_EQUAL_UINT16(2, sdLogWriteErrors());
    tick(); tick();
    TEST_ASSERT_EQUAL(2, g_sink->opens);      // stays stopped
}

static void test_probation_rearms_the_retry(void) {
    tick();
    g_sink->failWrites = true;
    tick();                                   // reopen used
    for (int i = 0; i < SDLOG_REOPEN_PROBATION_ROWS; i++) tick();
    g_sink->failWrites = true;
    tick();                                   // retry available again
    TEST_ASSERT_FALSE(sdLogIsFaulted());
    TEST_ASSERT_EQUAL(3, g_sink->opens);
}

static void test_failed_sync_counts_as_write_failure(void) {
    tick();
    g_sink->failSync = true;
    g_test_now += SDLOG_FLUSH_INTERVAL_MS;   // flushes are at most once a second
    tick();
    TEST_ASSERT_EQUAL_UINT16(1, sdLogWriteErrors());
}

static void test_pulled_card_latches_and_never_flushes_first(void) {
    tick();
    const int flushedCloses = g_sink->closesWithFlush;
    g_sink->present = false;
    tick();
    TEST_ASSERT_TRUE(sdLogIsFaulted());
    TEST_ASSERT_TRUE(sdLogCardRemoved());
    TEST_ASSERT_FALSE(g_sink->open);
    TEST_ASSERT_EQUAL(flushedCloses, g_sink->closesWithFlush);
    const int probes = g_sink->probes;
    tick();
    TEST_ASSERT_EQUAL(probes, g_sink->probes);   // stops calling the probe
}

static void test_no_card_or_no_sink_latches(void) {
    g_sink->mountedV = false;
    initSDLog(0);
    tick(); tick();
    TEST_ASSERT_TRUE(sdLogIsFaulted());
    TEST_ASSERT_EQUAL(0, g_sink->opens);

    sdLogSetSink(nullptr);
    initSDLog(0);
    tick();
    TEST_ASSERT_TRUE(sdLogIsFaulted());
    TEST_ASSERT_EQUAL_UINT64(0, sdLogBytesWritten());
}

static void test_failed_create_latches_and_names_no_file(void) {
    // The name is the last file that existed (earlier tests' here), never
    // the one whose create failed (#536)
    g_sink->index = 100;
    g_sink->failNextCreate = true;
    tick();
    TEST_ASSERT_TRUE(sdLogIsFaulted());
    TEST_ASSERT_TRUE(strcmp("LOG0101.CSV", sdLogFileName()) != 0);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_config_opens_nothing_run_writes_header_then_row);
    RUN_TEST(test_wide_rolls_on_input_change_long_does_not);
    RUN_TEST(test_nothing_routed_closes_and_opens_none);
    RUN_TEST(test_write_failure_reopens_once_then_latches);
    RUN_TEST(test_probation_rearms_the_retry);
    RUN_TEST(test_failed_sync_counts_as_write_failure);
    RUN_TEST(test_pulled_card_latches_and_never_flushes_first);
    RUN_TEST(test_no_card_or_no_sink_latches);
    RUN_TEST(test_failed_create_latches_and_names_no_file);
    return UNITY_END();
}
