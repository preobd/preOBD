// Native unit test: the framed mux's TX queue (src/transports/frame_tx_queue.cpp, #635).
//
// The queue is pure, so the implementation is compiled straight in. A fake
// "UART" takes at most N bytes per call, as Teensy 4's 64-byte Serial1 does,
// and records what went out; the frames must come out whole, in order, and
// midFrame() must be true exactly while one is part-way out.
#include <unity.h>
#include <stdint.h>
#include <string.h>

#include "../../src/transports/frame_tx_queue.cpp"

void setUp(void) {}
void tearDown(void) {}

static uint8_t wire[4096];
static size_t wireLen;

// Drain up to `room` bytes, the way MuxTransport::drainTxQueue does (but
// without its one-frame-per-call stop, so a test can drain everything).
static size_t drain(FrameTxQueue& q, size_t room) {
    size_t total = 0;
    while (total < room) {
        const uint8_t* p = nullptr;
        size_t n = q.front(&p);
        if (n == 0) break;
        if (n > room - total) n = room - total;
        memcpy(wire + wireLen, p, n);
        wireLen += n;
        total += n;
        q.consume(n);
    }
    return total;
}

static void fill(uint8_t* f, size_t n, uint8_t seed) {
    for (size_t i = 0; i < n; ++i) f[i] = (uint8_t)(seed + i);
}

static void test_off_without_buffer(void) {
    FrameTxQueue q;
    uint8_t f[8] = {1};
    TEST_ASSERT_FALSE(q.enabled());
    TEST_ASSERT_FALSE(q.push(f, sizeof(f)));
    TEST_ASSERT_TRUE(q.empty());
    const uint8_t* p;
    TEST_ASSERT_EQUAL_UINT(0, q.front(&p));
}

static void test_frames_come_out_whole_and_in_order(void) {
    static uint8_t buf[1024];
    FrameTxQueue q;
    q.attach(buf, sizeof(buf));
    wireLen = 0;
    uint8_t a[261], b[100], c[5];
    fill(a, sizeof(a), 0x10); fill(b, sizeof(b), 0x80); fill(c, sizeof(c), 0xF0);
    TEST_ASSERT_TRUE(q.push(a, sizeof(a)));
    TEST_ASSERT_TRUE(q.push(b, sizeof(b)));
    TEST_ASSERT_TRUE(q.push(c, sizeof(c)));
    while (!q.empty()) drain(q, 63);   // a 64-byte UART ring's worth at a time
    TEST_ASSERT_EQUAL_UINT(sizeof(a) + sizeof(b) + sizeof(c), wireLen);
    TEST_ASSERT_EQUAL_MEMORY(a, wire, sizeof(a));
    TEST_ASSERT_EQUAL_MEMORY(b, wire + sizeof(a), sizeof(b));
    TEST_ASSERT_EQUAL_MEMORY(c, wire + sizeof(a) + sizeof(b), sizeof(c));
}

// front() never offers bytes past the end of the front frame, so the mux can
// tell where one ends and let a broadcaster's frame in between.
static void test_front_stops_at_frame_end(void) {
    static uint8_t buf[256];
    FrameTxQueue q;
    q.attach(buf, sizeof(buf));
    uint8_t a[10], b[10];
    fill(a, 10, 1); fill(b, 10, 50);
    q.push(a, 10); q.push(b, 10);
    const uint8_t* p;
    TEST_ASSERT_EQUAL_UINT(10, q.front(&p));
    TEST_ASSERT_EQUAL_MEMORY(a, p, 10);
    q.consume(10);
    TEST_ASSERT_EQUAL_UINT(10, q.front(&p));
    TEST_ASSERT_EQUAL_MEMORY(b, p, 10);
}

static void test_mid_frame_only_while_part_sent(void) {
    static uint8_t buf[256];
    FrameTxQueue q;
    q.attach(buf, sizeof(buf));
    uint8_t a[40]; fill(a, 40, 3);
    TEST_ASSERT_FALSE(q.midFrame());
    q.push(a, 40);
    TEST_ASSERT_FALSE(q.midFrame());       // queued, nothing out yet
    const uint8_t* p;
    q.front(&p);
    TEST_ASSERT_FALSE(q.midFrame());       // looked at, still nothing out
    q.consume(1);
    TEST_ASSERT_TRUE(q.midFrame());
    q.consume(38);
    TEST_ASSERT_TRUE(q.midFrame());
    q.consume(1);
    TEST_ASSERT_FALSE(q.midFrame());
    TEST_ASSERT_TRUE(q.empty());
}

// Room is counted with the front frame's unsent bytes still in the ring, and
// a frame that doesn't fit is refused whole (the mux then waits for room).
static void test_full_queue_refuses_whole_frame(void) {
    static uint8_t buf[100];
    FrameTxQueue q;
    q.attach(buf, sizeof(buf));
    uint8_t a[60], b[60];
    fill(a, 60, 7); fill(b, 60, 9);
    TEST_ASSERT_TRUE(q.push(a, 60));         // 62 of 100
    TEST_ASSERT_FALSE(q.fits(60));
    TEST_ASSERT_FALSE(q.push(b, 60));
    const uint8_t* p;
    q.front(&p);
    q.consume(20);                            // 40 of a still in the ring
    TEST_ASSERT_FALSE(q.push(b, 60));         // 40 + 62 > 100
    q.consume(40);
    TEST_ASSERT_TRUE(q.push(b, 60));
}

// Frames that straddle the end of the ring come out intact.
static void test_wraparound(void) {
    static uint8_t buf[128];
    FrameTxQueue q;
    q.attach(buf, sizeof(buf));
    uint8_t f[50];
    for (int round = 0; round < 40; ++round) {
        wireLen = 0;
        fill(f, sizeof(f), (uint8_t)(round * 7));
        TEST_ASSERT_TRUE(q.push(f, sizeof(f)));
        while (!q.empty()) drain(q, 13);
        TEST_ASSERT_EQUAL_UINT(sizeof(f), wireLen);
        TEST_ASSERT_EQUAL_MEMORY(f, wire, sizeof(f));
    }
}

// Interleaved pushes while the front frame is part-way out (a command printing
// while the last reply drains) keep order and don't corrupt the front frame.
static void test_push_while_draining(void) {
    static uint8_t buf[300];
    FrameTxQueue q;
    q.attach(buf, sizeof(buf));
    wireLen = 0;
    uint8_t expect[2048];
    size_t expectLen = 0;
    uint8_t f[70];
    uint8_t seed = 0;
    for (int i = 0; i < 20; ++i) {
        fill(f, sizeof(f), seed);
        while (!q.push(f, sizeof(f))) drain(q, 17);
        memcpy(expect + expectLen, f, sizeof(f));
        expectLen += sizeof(f);
        seed += 31;
        drain(q, 23);
    }
    while (!q.empty()) drain(q, 64);
    TEST_ASSERT_EQUAL_UINT(expectLen, wireLen);
    TEST_ASSERT_EQUAL_MEMORY(expect, wire, expectLen);
    TEST_ASSERT_TRUE(q.peak() <= sizeof(buf));
}

static void test_clear_and_peak(void) {
    static uint8_t buf[200];
    FrameTxQueue q;
    q.attach(buf, sizeof(buf));
    uint8_t f[50] = {0};
    q.push(f, 50); q.push(f, 50);
    TEST_ASSERT_EQUAL_UINT(104, q.peak());
    const uint8_t* p;
    q.front(&p); q.consume(10);
    q.clear();
    TEST_ASSERT_TRUE(q.empty());
    TEST_ASSERT_FALSE(q.midFrame());
    TEST_ASSERT_EQUAL_UINT(104, q.peak());   // peak survives clear (it's since boot)
    TEST_ASSERT_TRUE(q.fits(198));
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_off_without_buffer);
    RUN_TEST(test_frames_come_out_whole_and_in_order);
    RUN_TEST(test_front_stops_at_frame_end);
    RUN_TEST(test_mid_frame_only_while_part_sent);
    RUN_TEST(test_full_queue_refuses_whole_frame);
    RUN_TEST(test_wraparound);
    RUN_TEST(test_push_while_draining);
    RUN_TEST(test_clear_and_peak);
    return UNITY_END();
}
