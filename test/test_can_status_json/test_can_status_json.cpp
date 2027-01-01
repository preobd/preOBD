// Native unit test: machine-readable CAN scan and bus status (#510), and
// the SCAN PIDS supported-PID discovery's scan lifecycle and JSON (#511).
//
// Pins the JSON contract the webapp and mobile app build their CAN UIs on
// (key names, enum spellings, null ages, hex payloads) and the scan's frame
// accounting: true frame counts, the real payload length, and no missed IDs
// when more are active than the frame cache holds (the old scan sampled the
// cache every loop pass).
#include <unity.h>
#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>

#ifndef MAX_SCAN_RESULTS
#define MAX_SCAN_RESULTS 32
#endif

#include "../../src/sensors/can/can_status_json.cpp"
#include "../../src/sensors/can/readers/can_scan.cpp"
#include "../../src/sensors/can_sensor_library/standard_pids.cpp"  // PID table (#509)

// can_scan.cpp prints through msg.control; a null msg sink makes
// every print a no-op.
MessageAPI msg;
LogFilter::LogFilter() {}
TransportInterface* messageSink(MessagePlane, bool) { return nullptr; }
size_t MessageStream::error(const char*, const char*, ...) { return 0; }
size_t MessageStream::debug(const char*, const char*, ...) { return 0; }

void setUp(void) { cancelCANScan(); }
void tearDown(void) {}

static void test_scan_status_json(void) {
    CanScanSnapshot s = {CAN_SCAN_JSON_LISTENING, 3, 10000, 6200, 5, true, 0};
    JsonDocument doc;
    canScanStatusToJson(s, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("listening", doc["state"]);
    TEST_ASSERT_EQUAL_UINT8(3, doc["scanId"]);
    TEST_ASSERT_EQUAL_UINT16(10000, doc["durationMs"]);
    TEST_ASSERT_EQUAL_UINT32(6200, doc["remainingMs"]);
    TEST_ASSERT_EQUAL_UINT8(5, doc["found"]);
    TEST_ASSERT_TRUE(doc["passive"]);
    TEST_ASSERT_TRUE(doc["ecus"].isNull());   // passive: no ECU count

    s.state = CAN_SCAN_JSON_QUERYING;
    s.passive = false;
    s.ecus = 2;
    canScanStatusToJson(s, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("querying", doc["state"]);
    TEST_ASSERT_FALSE(doc["passive"]);
    TEST_ASSERT_EQUAL_UINT8(2, doc["ecus"]);

    s.state = CAN_SCAN_JSON_DONE;
    canScanStatusToJson(s, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("done", doc["state"]);
    s.state = CAN_SCAN_JSON_IDLE;
    canScanStatusToJson(s, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("idle", doc["state"]);
}

static void test_scan_entry_json(void) {
    const uint8_t data[] = {0x1A, 0xF8};
    CanScanEntrySnapshot e = {0x7E8, 0x0C, 2, 143, 40, data};
    JsonDocument doc;
    canScanEntryToJson(e, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_UINT16(2024, doc["canId"]);
    TEST_ASSERT_EQUAL_UINT8(12, doc["pid"]);
    TEST_ASSERT_TRUE(doc["obd"]);
    TEST_ASSERT_EQUAL_UINT8(2, doc["dataLength"]);
    TEST_ASSERT_EQUAL_UINT32(143, doc["frames"]);
    TEST_ASSERT_EQUAL_UINT32(40, doc["ageMs"]);
    TEST_ASSERT_EQUAL_STRING("1AF8", doc["data"]);

    e.canId = 0x400;               // custom broadcast: not OBD
    canScanEntryToJson(e, doc.to<JsonObject>());
    TEST_ASSERT_FALSE(doc["obd"]);
}

static void test_bus_can_json(void) {
    CanBusSnapshot s;
    memset(&s, 0, sizeof(s));
    s.buses = 2; s.maxScanResults = 32;
    s.formats[0] = "OBD"; s.formats[1] = "MAXXECU";
    // CAN1 NORMAL 500k, up, CAN input and OBD on it; CAN2 LISTEN 250k, idle (#612)
    s.bus[0] = {1, 500000, 2, true, true, true};
    s.bus[1] = {2, 250000, 1, false, false, false};   // pins used by another function (#633)
    s.bus[2] = {1, 1000000, 2, true, false, true};   // past s.buses: not written
    s.bus[1].layout = true;   // a PREOBD output on CAN2
    s.inBus = 0; s.inRunning = true; s.pollMs = 200;
    s.framesRx = 81234; s.haveFrame = true; s.lastFrameAgeMs = 12;
    s.pollActive = true; s.missStreak = 0; s.requests = 5120; s.answers = 5101;

    JsonDocument doc;
    JsonArray imports = canBusStatusToJson(s, doc.to<JsonObject>());
    CanImportSnapshot a = {0xC0, "CAN:0", 0x7E8, 0x78, 5, true, true, 35};
    CanImportSnapshot b = {0xC1, "CAN:1", 0x400, 0x10, 0, false, false, 0};
    canImportToJson(a, imports.add<JsonObject>());
    canImportToJson(b, imports.add<JsonObject>());

    TEST_ASSERT_EQUAL_UINT8(2, doc["caps"]["buses"]);
    TEST_ASSERT_EQUAL_UINT32(1000000, doc["caps"]["baudrates"][3]);
    TEST_ASSERT_TRUE(doc["caps"]["listenShared"].isNull());   // gone with the per-bus model
    TEST_ASSERT_EQUAL_UINT16(60000, doc["caps"]["scanMs"][1]);
    TEST_ASSERT_EQUAL_UINT16(50, doc["caps"]["pollMs"][0]);     // BUS CAN POLL's range (#633)
    TEST_ASSERT_EQUAL_UINT16(1000, doc["caps"]["pollMs"][1]);

    TEST_ASSERT_EQUAL_UINT32(2, doc["caps"]["formats"].size());   // the CAN output formats in the image (#822)
    TEST_ASSERT_EQUAL_STRING("OBD", doc["caps"]["formats"][0]);
    TEST_ASSERT_EQUAL_STRING("MAXXECU", doc["caps"]["formats"][1]);

    TEST_ASSERT_EQUAL_UINT32(2, doc["buses"].size());
    TEST_ASSERT_EQUAL_UINT8(0, doc["buses"][0]["bus"]);
    TEST_ASSERT_EQUAL_STRING("NORMAL", doc["buses"][0]["mode"]);
    TEST_ASSERT_EQUAL_UINT32(500000, doc["buses"][0]["baudrate"]);
    TEST_ASSERT_EQUAL_STRING("up", doc["buses"][0]["state"]);
    TEST_ASSERT_TRUE(doc["buses"][0]["input"]);
    TEST_ASSERT_TRUE(doc["buses"][0]["obd"]);
    TEST_ASSERT_EQUAL_STRING("LISTEN", doc["buses"][1]["mode"]);
    TEST_ASSERT_EQUAL_STRING("idle", doc["buses"][1]["state"]);
    TEST_ASSERT_FALSE(doc["buses"][1]["obd"]);
    TEST_ASSERT_TRUE(doc["buses"][1]["layout"]);
    TEST_ASSERT_FALSE(doc["buses"][0]["layout"]);
    TEST_ASSERT_TRUE(doc["buses"][0]["pinsFree"]);
    TEST_ASSERT_FALSE(doc["buses"][1]["pinsFree"]);

    TEST_ASSERT_EQUAL_UINT8(0, doc["input"]["bus"]);
    TEST_ASSERT_TRUE(doc["input"]["running"]);
    TEST_ASSERT_EQUAL_UINT16(200, doc["input"]["pollMs"]);
    TEST_ASSERT_TRUE(doc["input"]["mode"].isNull());          // the bus's, in buses[]
    TEST_ASSERT_TRUE(doc["input"]["rebootPending"].isNull()); // changes apply at once
    TEST_ASSERT_EQUAL_UINT32(12, doc["input"]["lastFrameAgeMs"]);
    TEST_ASSERT_EQUAL_UINT32(5101, doc["input"]["poll"]["answers"]);
    TEST_ASSERT_FALSE(doc["input"]["poll"]["backoff"]);
    TEST_ASSERT_TRUE(doc["output"].isNull());                 // OBD is buses[].obd

    TEST_ASSERT_EQUAL_STRING("CAN:0", doc["imports"][0]["pinLabel"]);
    TEST_ASSERT_EQUAL_UINT8(192, doc["imports"][0]["pin"]);
    TEST_ASSERT_EQUAL_UINT16(2024, doc["imports"][0]["sourceCanId"]);
    TEST_ASSERT_EQUAL_UINT8(5, doc["imports"][0]["dataOffset"]);   // EGT sensor 3 (#535)
    TEST_ASSERT_EQUAL_UINT32(35, doc["imports"][0]["ageMs"]);
    TEST_ASSERT_TRUE(doc["imports"][1]["ageMs"].isNull());   // never seen

    s.haveFrame = false; s.bus[0].state = 3;
    canBusStatusToJson(s, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_STRING("waiting", doc["buses"][0]["state"]);
    TEST_ASSERT_TRUE(doc["input"]["lastFrameAgeMs"].isNull());
}

// The scan counts frames, keeps the real payload length, and records IDs
// independently of the frame cache's size.
static void test_scan_counts_frames(void) {
    startCANScan(10000, true);
    const uint8_t rpm[] = {0x1A, 0xF8};
    const uint8_t ect[] = {0x7B};
    for (int i = 0; i < 5; i++) canScanOnFrame(0x7E8, 0x0C, rpm, 2, 100 + i);
    canScanOnFrame(0x7E8, 0x05, ect, 1, 200);

    uint8_t n = 0;
    const CANScanResult* r = getCANScanResults(&n);
    TEST_ASSERT_EQUAL_UINT8(2, n);
    TEST_ASSERT_EQUAL_UINT32(5, r[0].sample_count);
    TEST_ASSERT_EQUAL_UINT8(2, r[0].data_length);
    TEST_ASSERT_EQUAL_UINT32(104, r[0].last_seen_ms);
    TEST_ASSERT_EQUAL_UINT8(1, r[1].data_length);
    TEST_ASSERT_EQUAL_HEX8(0x7B, r[1].last_data[0]);

    // More distinct IDs than a 16-entry frame cache: all recorded, up to the cap
    for (uint16_t id = 0x100; id < 0x100 + MAX_SCAN_RESULTS + 4; id++) {
        canScanOnFrame(id, 0x01, ect, 1, 300);
    }
    getCANScanResults(&n);
    TEST_ASSERT_EQUAL_UINT8(MAX_SCAN_RESULTS, n);
}

// Frames are ignored unless listening; each start bumps scanId.
static void test_scan_lifecycle(void) {
    const uint8_t d[] = {0x00};
    canScanOnFrame(0x7E8, 0x0C, d, 1, 0);
    uint8_t n = 0;
    getCANScanResults(&n);
    TEST_ASSERT_EQUAL_UINT8(0, n);          // idle: not recorded

    uint8_t id0 = getCANScanId();
    g_test_now = 1000;
    startCANScan(5000, true);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)(id0 + 1), getCANScanId());
    TEST_ASSERT_EQUAL_INT(SCAN_LISTENING, getCANScanState());
    TEST_ASSERT_EQUAL_UINT32(3000, getCANScanRemainingMs(3000));

    g_test_now = 6001;                       // window elapsed
    updateCANScan();
    TEST_ASSERT_EQUAL_INT(SCAN_DONE, getCANScanState());
    TEST_ASSERT_EQUAL_UINT32(0, getCANScanRemainingMs(6001));
    canScanOnFrame(0x7E8, 0x0C, d, 1, 6002);
    getCANScanResults(&n);
    TEST_ASSERT_EQUAL_UINT8(0, n);          // done: not recorded
}

// SCAN SUPPORTED JSON: PIDs as numbers, bitmap PIDs left out
static void test_scan_supported_json(void) {
    uint8_t bits[32] = {0};
    // 0x05, 0x0C, 0x20 (bitmap), 0xFF
    const uint8_t set[] = {0x05, 0x0C, 0x20, 0xFF};
    for (uint8_t p : set) bits[p >> 3] |= (uint8_t)(0x80 >> (p & 7));
    JsonDocument doc;
    canScanSupportedToJson(0x7E8, bits, doc.to<JsonObject>());
    TEST_ASSERT_EQUAL_UINT16(2024, doc["canId"]);
    JsonArray pids = doc["pids"];
    TEST_ASSERT_EQUAL(3, pids.size());
    TEST_ASSERT_EQUAL_UINT8(5, pids[0]);
    TEST_ASSERT_EQUAL_UINT8(12, pids[1]);
    TEST_ASSERT_EQUAL_UINT8(255, pids[2]);
}

// SCAN PIDS: querying -> bitmaps consumed -> done; frames are not recorded
// meanwhile; SCAN CAN afterwards clears the discovery
static void test_pid_scan_lifecycle(void) {
    g_test_now = 1000;
    uint8_t id0 = getCANScanId();
    startCANPidScan(true);
    TEST_ASSERT_EQUAL_UINT8((uint8_t)(id0 + 1), getCANScanId());
    TEST_ASSERT_EQUAL_INT(SCAN_QUERYING, getCANScanState());
    TEST_ASSERT_TRUE(canScanQuerying());

    uint8_t base = 0xAA;
    TEST_ASSERT_TRUE(canScanDiscoveryDue(1000, base));
    TEST_ASSERT_EQUAL_HEX8(0x00, base);
    canScanDiscoverySent(1000);

    const uint8_t bm[4] = {0x08, 0x10, 0x00, 0x00};   // 0x05, 0x0C; no more
    TEST_ASSERT_TRUE(canScanOnBitmap(0x7E8, 0x00, bm, 4));
    const uint8_t rpm[] = {0x1A, 0xF8};
    TEST_ASSERT_FALSE(canScanOnBitmap(0x7E8, 0x0C, rpm, 2));   // a value, not a bitmap
    TEST_ASSERT_TRUE(canScanOnBitmap(0x7E9, 0x40, bm, 4));     // stray bitmap: dropped, not recorded
    TEST_ASSERT_FALSE(canDiscSupports(*getCANScanDiscovery(), 0x7E9, 0x41));
    canScanOnFrame(0x7E8, 0x0C, rpm, 2, 1010);
    uint8_t n = 0;
    getCANScanResults(&n);
    TEST_ASSERT_EQUAL_UINT8(0, n);          // querying: frames not recorded

    TEST_ASSERT_FALSE(canScanDiscoveryDue(1000 + CAN_DISC_WINDOW_MS, base));
    updateCANScan();
    TEST_ASSERT_EQUAL_INT(SCAN_DONE, getCANScanState());
    const CanDiscState* d = getCANScanDiscovery();
    TEST_ASSERT_NOT_NULL(d);
    TEST_ASSERT_TRUE(canDiscSupports(*d, 0x7E8, 0x05));
    TEST_ASSERT_TRUE(canDiscSupports(*d, 0x7E8, 0x0C));
    TEST_ASSERT_EQUAL_UINT8(1, canDiscEcuCount(*d));

    startCANScan(5000, true);
    TEST_ASSERT_NULL(getCANScanDiscovery());
}

// An input that leaves NORMAL (or stops) mid-query ends the scan rather
// than leaving it querying forever
static void test_pid_scan_stop(void) {
    startCANPidScan(true);
    canScanDiscoveryStop();
    updateCANScan();
    TEST_ASSERT_EQUAL_INT(SCAN_DONE, getCANScanState());
    TEST_ASSERT_EQUAL_UINT8(0, canDiscEcuCount(*getCANScanDiscovery()));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_scan_status_json);
    RUN_TEST(test_scan_entry_json);
    RUN_TEST(test_bus_can_json);
    RUN_TEST(test_scan_counts_frames);
    RUN_TEST(test_scan_lifecycle);
    RUN_TEST(test_scan_supported_json);
    RUN_TEST(test_pid_scan_lifecycle);
    RUN_TEST(test_pid_scan_stop);
    return UNITY_END();
}
