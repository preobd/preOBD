// Native unit test: W-phase RPM measured over two crank turns (#733).
//
// Drives the real window with the pulses an engine would make and reads it
// every 50 ms, as loop() does, beside the reading it replaced (one pulse
// interval, blended 80/20).
#include <unity.h>
#include <math.h>
#include <stdio.h>

#include "../../src/sensors/drivers/rpm/rpm_window.h"

void setUp(void) {}
void tearDown(void) {}

static const double PI2 = 6.283185307179586;

struct Rig {
    RpmWindow w;
    double ppr = 18.0;       // real pulses per turn
    float factor = 18.0f;    // the calibration's
    uint32_t timeoutUs = 2000000, t0 = 0;
    float minRpm = 100, maxRpm = 10000;
    int dropEvery = 0;
    float value = 0, old = 0;
    // stand-in for the replaced code
    uint32_t oldLast = 0, oldInterval = 0;
    double t = 0, theta = 0, nextRead = 0.05;
    long pulse = 0;
    // statistics from `from` on
    double from = 1e9, n = 0, sum = 0, sq = 0, osum = 0, osq = 0, err = 0, oerr = 0;
    double firstAt = -1;
    int nans = 0;

    Rig() { rpmWindowReset(w, 18, 0); }

    void edge(uint32_t us) {
        rpmWindowEdge(w, us);
        if (us - oldLast > 100) { oldInterval = us - oldLast; oldLast = us; }
    }
    void read(uint32_t us) {   // what readWPhaseRPM() does
        uint16_t p = rpmPulsesPerTurn(factor);
        if (w.pulsesPerTurn != p) rpmWindowReset(w, p, us);
        uint32_t gap = us - w.lastEdge;
        if (gap > timeoutUs) { if (w.running) rpmWindowReset(w, p, us); value = 0; }
        else if (w.running) {
            float i = rpmWindowInterval(w);
            if (i > 0) w.gapLimit = rpmGapLimit(i);
            value = rpmWindowRead(w, gap, 60000000.0f / factor, minRpm, maxRpm, value);
        }
        if (us - oldLast > timeoutUs) old = 0;
        else if (oldInterval) {
            float r = 60000000.0f / (oldInterval * factor);
            old = !(r >= minRpm && r <= maxRpm) ? NAN : (!isnan(old) && old > 0) ? old * 0.8f + r * 0.2f : r;
        }
    }
    template <class F, class G> void run(double until, F rpm, G each) {
        const double dt = 5e-6;
        while (t < until) {
            double v = rpm(t, theta);
            theta += v / 60 * dt; t += dt;
            if (theta * ppr >= pulse + 1) {
                pulse++;
                if (!dropEvery || pulse % dropEvery) edge(t0 + (uint32_t)(t * 1e6));
            }
            if (t >= nextRead) {
                nextRead += 0.0513;
                read(t0 + (uint32_t)(t * 1e6));
                if (isnan(value)) nans++;
                if (value > 0 && firstAt < 0) firstAt = t;
                if (t > from) {
                    n++; sum += value; sq += (double)value * value;
                    osum += old; osq += (double)old * old;
                    err += fabs(value - v); oerr += fabs(old - v);
                }
                each(t, v);
            }
        }
    }
    template <class F> void run(double until, F rpm) { run(until, rpm, [](double, double) {}); }
    double mean() { return sum / n; }
    double sd() { double v = sq / n - mean() * mean(); return v > 0 ? sqrt(v) : 0; }
    double oldSd() { double m = osum / n, v = osq / n - m * m; return v > 0 ? sqrt(v) : 0; }
};

// Speed through the cycle: `fire` per firing stroke, `uneven` between cylinders.
static auto engine(double mean, double fire, int cyl, double uneven) {
    return [=](double, double th) {
        return mean + fire * sin(PI2 * th * cyl / 2) + uneven * sin(PI2 * th / 2) +
               uneven * 0.5 * sin(PI2 * th);
    };
}

static void test_steady_speeds_are_exact(void) {
    const double speeds[] = {150, 650, 3000, 9000};
    for (double s : speeds) {
        Rig r; r.from = 2;
        r.run(5, engine(s, 0, 4, 0));
        TEST_ASSERT_FLOAT_WITHIN(s * 0.001, s, r.mean());
        TEST_ASSERT_TRUE(r.sd() < s * 0.001);
    }
}

static void test_idle_is_steady_whatever_the_engine(void) {
    struct { double rpm, fire; int cyl; double uneven; } c[] = {
        {650, 60, 4, 0}, {650, 120, 4, 30}, {700, 40, 4, 15}, {650, 60, 1, 0},
        {650, 60, 3, 10}, {650, 60, 5, 10}, {650, 120, 6, 20}, {650, 60, 8, 20}};
    for (auto& e : c) {
        Rig r; r.from = 2;
        r.run(20, engine(e.rpm, e.fire, e.cyl, e.uneven));
        char m[80]; snprintf(m, sizeof m, "%d cyl: sd %.2f, was %.2f", e.cyl, r.sd(), r.oldSd());
        TEST_MESSAGE(m);
        TEST_ASSERT_TRUE_MESSAGE(r.sd() < r.oldSd() / 4, m);
        TEST_ASSERT_EQUAL_INT(0, r.nans);
    }
}

static void test_wrong_pulley_ratio_still_beats_the_old_reading(void) {
    const double real[] = {15.6, 16.8, 19.2, 20.4};
    for (double p : real) {
        Rig r; r.ppr = p; r.from = 2;
        r.run(20, engine(650, 120, 4, 0));
        TEST_ASSERT_TRUE(r.sd() < r.oldSd() / 2);
    }
}

static void test_real_slow_change_is_kept(void) {
    // +-20 rpm of true hunting: its own sd is 14.1.
    Rig r; r.from = 2;
    auto e = engine(650, 120, 4, 30);
    r.run(22, [&](double t, double th) { return e(t, th) + 20 * sin(PI2 * 0.3 * t); });
    TEST_ASSERT_FLOAT_WITHIN(1.5, 14.1, r.sd());
}

static void test_follows_revs_faster_than_before(void) {
    Rig up; up.from = 3;
    up.run(4.5, [](double t, double) { return t < 3 ? 700 : fmin(2500, 700 + 4500 * (t - 3)); });
    TEST_ASSERT_TRUE(up.err < up.oerr / 2);
    Rig down; down.from = 3;
    down.run(5, [](double t, double) { return t < 3 ? 2500 : fmax(700, 2500 - 1800 * (t - 3)); });
    TEST_ASSERT_TRUE(down.err < down.oerr / 2);
    TEST_ASSERT_EQUAL_INT(0, down.nans);
}

static void test_reads_from_the_second_pulse_when_cranking(void) {
    Rig r;
    r.run(1.5, engine(200, 60, 4, 0), [&](double, double) {
        if (r.firstAt > 0) TEST_ASSERT_FLOAT_WITHIN(75, 200, r.value);
    });
    TEST_ASSERT_TRUE(r.firstAt > 0 && r.firstAt < 0.09);  // pulses are 13-24 ms apart
}

static void test_cranking_reads_no_later_than_before(void) {
    // From a stop, over every phase of the 50 ms read against the first pulse.
    for (int k = 0; k < 26; k++) {
        Rig r; double old = -1, now = -1, start = 3.0 + k * 0.002;
        auto e = engine(200, 60, 4, 0);
        r.run(4, [&](double t, double th) { return t < start ? 0.0 : e(t, th); },
              [&](double t, double) {
            if (t < start) return;
            if (old < 0 && r.old > 0) old = t;
            if (now < 0 && r.value > 0) now = t;
        });
        TEST_ASSERT_TRUE(now > 0 && old > 0 && now <= old);
    }
}

static void test_cut_signal_falls_to_min_then_zero_without_bouncing(void) {
    Rig r; float last = 1e9;
    r.run(6, [](double t, double) { return t < 3 ? 650.0 : 0.0; }, [&](double t, double) {
        if (t < 3) return;
        TEST_ASSERT_TRUE(r.value <= last + 0.01f); last = r.value;
        if (t > 3.2 && t < 4.9) TEST_ASSERT_EQUAL_FLOAT(100, r.value);
        if (t > 5.1) TEST_ASSERT_EQUAL_FLOAT(0, r.value);
    });
    TEST_ASSERT_EQUAL_INT(0, r.nans);
}

static void test_engine_coasting_to_a_stop_does_not_stick(void) {
    Rig r; float last = 1e9; double under = -1;
    r.run(8, [](double t, double) { return t < 3 ? 650.0 : fmax(0, 650 * (1 - (t - 3) / 0.5)); },
          [&](double t, double) {
        if (t < 3) return;
        char m[60]; snprintf(m, sizeof m, "t+%.2f value %.0f last %.0f", t - 3, r.value, last);
        if (!isnan(r.value)) {
            TEST_ASSERT_TRUE_MESSAGE(r.value <= last + 5, m);
            last = r.value;
        }
        if (under < 0 && !(r.value > 200)) under = t - 3;
    });
    TEST_ASSERT_TRUE(under > 0 && under < 0.7);
    TEST_ASSERT_EQUAL_FLOAT(0, r.value);
}

static void test_missed_pulses_do_not_drop_the_window(void) {
    Rig r; r.dropEvery = 50; r.from = 2;
    r.run(12, engine(650, 60, 4, 10));
    TEST_ASSERT_TRUE(r.sd() < r.oldSd() / 2);
    TEST_ASSERT_FLOAT_WITHIN(650 * 0.03, 650, r.mean());
    TEST_ASSERT_EQUAL_INT(0, r.nans);
}

static void test_restart_after_a_stop_begins_clean(void) {
    Rig r;
    r.run(10, [](double t, double) { return t > 3 && t < 7 ? 0.0 : 800.0; }, [&](double t, double) {
        if (t > 5.2 && t < 7) TEST_ASSERT_EQUAL_FLOAT(0, r.value);
        if (t > 7.1) TEST_ASSERT_FLOAT_WITHIN(5, 800, r.value);
    });
    TEST_ASSERT_EQUAL_INT(0, r.nans);
}

static void test_micros_rollover(void) {
    Rig r; r.t0 = 0xFFFFFFFFu - 3000000u; rpmWindowReset(r.w, 18, r.t0); r.from = 1;   // wraps at 3 s
    r.run(6, engine(650, 60, 4, 10));
    TEST_ASSERT_TRUE(r.sd() < 1.0);
    TEST_ASSERT_EQUAL_INT(0, r.nans);
}

static void test_stopped_window_stays_stopped_when_micros_wraps(void) {
    Rig r;
    r.run(6, [](double t, double) { return t < 2 ? 650.0 : 0.0; });
    uint32_t last = (uint32_t)(2e6);
    r.read(last + 100);   // 71.6 min later the clock is back at the last pulse
    TEST_ASSERT_EQUAL_FLOAT(0, r.value);
}

static void test_calibration_change_while_running(void) {
    Rig r;
    r.run(3, engine(650, 0, 4, 0));
    r.factor = 12.0f;                       // 18 real pulses read as 1.5 turns
    r.from = 3.3;
    r.run(6, engine(650, 0, 4, 0), [&](double, double) { TEST_ASSERT_TRUE(r.value > 600); });
    TEST_ASSERT_FLOAT_WITHIN(1.5, 975, r.mean());
}

static void test_out_of_range_is_nan(void) {
    Rig r; r.maxRpm = 3000;
    r.run(2, engine(4000, 0, 4, 0));
    TEST_ASSERT_TRUE(isnan(r.value));
    r.run(4, engine(2000, 0, 4, 0));        // and it recovers
    TEST_ASSERT_FLOAT_WITHIN(2, 2000, r.value);
}

static void test_pulses_per_turn(void) {
    TEST_ASSERT_EQUAL_UINT16(18, rpmPulsesPerTurn(18.0f));
    TEST_ASSERT_EQUAL_UINT16(17, rpmPulsesPerTurn(16.8f));
    TEST_ASSERT_EQUAL_UINT16(1, rpmPulsesPerTurn(0.0f));
    TEST_ASSERT_EQUAL_UINT16(1, rpmPulsesPerTurn(NAN));
    TEST_ASSERT_EQUAL_UINT16(65535, rpmPulsesPerTurn(1e9f));
}

static void test_boot_reading_is_unknown_until_pulse_or_timeout(void) {
    Rig still; still.value = NAN;
    still.run(3, [](double, double) { return 0.0; }, [&](double t, double) {
        if (t < 1.99) TEST_ASSERT_TRUE(isnan(still.value));
        if (t > 2.06) TEST_ASSERT_EQUAL_FLOAT(0, still.value);
    });
    Rig hot; hot.value = NAN;   // rebooted with the engine running: never 0
    hot.run(3, engine(650, 60, 4, 0), [&](double, double) {
        TEST_ASSERT_TRUE(isnan(hot.value) || hot.value > 500);
    });
    TEST_ASSERT_TRUE(hot.value > 500);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_steady_speeds_are_exact);
    RUN_TEST(test_idle_is_steady_whatever_the_engine);
    RUN_TEST(test_wrong_pulley_ratio_still_beats_the_old_reading);
    RUN_TEST(test_real_slow_change_is_kept);
    RUN_TEST(test_follows_revs_faster_than_before);
    RUN_TEST(test_reads_from_the_second_pulse_when_cranking);
    RUN_TEST(test_cranking_reads_no_later_than_before);
    RUN_TEST(test_cut_signal_falls_to_min_then_zero_without_bouncing);
    RUN_TEST(test_engine_coasting_to_a_stop_does_not_stick);
    RUN_TEST(test_missed_pulses_do_not_drop_the_window);
    RUN_TEST(test_restart_after_a_stop_begins_clean);
    RUN_TEST(test_micros_rollover);
    RUN_TEST(test_stopped_window_stays_stopped_when_micros_wraps);
    RUN_TEST(test_calibration_change_while_running);
    RUN_TEST(test_out_of_range_is_nan);
    RUN_TEST(test_boot_reading_is_unknown_until_pulse_or_timeout);
    RUN_TEST(test_pulses_per_turn);
    return UNITY_END();
}
