// #733 bench: the W-phase pulses of an engine, 18 per crank turn (12 poles,
// 3:1), out of pin 20 at 3.3 V. The speed changes within each cycle as a real
// engine's does. Replaces the Teensy's firmware and leaves its EEPROM alone.
//
// USB serial, one command a line, each answered with "OK":
//   E <rpm> <fire> <cylinders> <uneven>   run: +-fire on each firing stroke,
//                                         +-uneven between the cylinders
//   R <rpm> <ms>     change the mean speed to <rpm> over <ms>
//   P <pulses>       pulses in one turn (18); others act as a wrong pulley ratio
//   X                stop at once
#include <Arduino.h>

static const int OUT = 20;
static float mean = 0, fire = 0, uneven = 0, ppr = 18;
static int cyl = 4;
static float from = 0, to = 0;
static uint32_t rampStart = 0, rampMs = 0;
static double theta = 0;       // crank turns, 0-2
static uint32_t nextCycles = 0;
static bool on = false;

static float rpmNow() {
    if (rampMs) {
        uint32_t t = millis() - rampStart;
        if (t >= rampMs) { mean = to; rampMs = 0; }
        else mean = from + (to - from) * t / rampMs;
    }
    const float a = 6.2831853f * (float)theta;
    return mean + fire * sinf(a * cyl / 2) + uneven * sinf(a / 2) + uneven * 0.5f * sinf(a);
}

static void command(char* s) {
    float a = 0, b = 0, c = 4, d = 0;
    int n = sscanf(s + 1, "%f %f %f %f", &a, &b, &c, &d);
    switch (s[0]) {
        case 'E':
            mean = a; fire = b; cyl = (int)c; uneven = d; rampMs = 0;
            if (!on) nextCycles = ARM_DWT_CYCCNT;
            on = mean > 0;
            break;
        case 'R': from = mean; to = a; rampStart = millis(); rampMs = n > 1 ? (uint32_t)b : 1; break;
        case 'P': ppr = a; break;
        case 'X': on = false; digitalWriteFast(OUT, LOW); break;
        default: Serial.println("ERR"); return;
    }
    Serial.println("OK");
}

void setup() {
    pinMode(OUT, OUTPUT);
    digitalWriteFast(OUT, LOW);
    Serial.begin(115200);
}

void loop() {
    static char line[48]; static uint8_t len = 0;
    static uint32_t fall = 0; static bool high = false;
    if (on && (int32_t)(ARM_DWT_CYCCNT - nextCycles) >= 0) {
        digitalWriteFast(OUT, HIGH);
        high = true;
        float r = rpmNow();
        if (r < 5) { on = false; digitalWriteFast(OUT, LOW); high = false; }
        else {
            uint32_t period = (uint32_t)(60.0f / (r * ppr) * F_CPU_ACTUAL);
            fall = nextCycles + period / 2;
            nextCycles += period;
            theta += 1.0 / ppr;
            if (theta >= 2) theta -= 2;
        }
    }
    if (high && (int32_t)(ARM_DWT_CYCCNT - fall) >= 0) { digitalWriteFast(OUT, LOW); high = false; }
    if (Serial.available()) {
        char ch = Serial.read();
        if (ch == '\n' || ch == '\r') { line[len] = 0; if (len) command(line); len = 0; }
        else if (len < sizeof line - 1) line[len++] = ch;
    }
}
