// Native unit test: control-engine Rule/Action <-> JSON leaf converters
// (src/rules/rules_json.cpp). These are pure (no global state), so the full
// export -> serialize -> parse -> import round-trip runs deterministically on
// the host. Covers field fidelity, enum string mapping, the manual-Action
// "rule" omission, default fill-in, and validation rejection.
#include <unity.h>
#include <Arduino.h>
#include <ArduinoJson.h>

// rulesImportRule() calls rulesNormalizeWarn() (#425, slice B) to degrade an
// illegal SET warn side to AUTO rather than reject the record — pull in the
// engine .cpp too, same include-the-source-directly pattern as rules_json.cpp
// itself, so the round-trip test link stays self-contained.
#include "../../src/rules/rules_engine.cpp"
#include "../../src/rules/rules_json.cpp"

void setUp(void) {}
void tearDown(void) {}

// --- helpers ------------------------------------------------------------

static Rule makeRule(uint8_t cond, float lo, float hi, uint8_t sev) {
    Rule r{};
    r.id = 3;
    r.sourceInput = 14;
    r.condition = cond;
    r.severity = sev;
    r.flags = RULE_FLAG_ENABLED;
    r.limitLo = lo;
    r.limitHi = hi;
    r.hysteresis = 2.5f;
    r.warmupMs = 60000;
    r.debounceMs = 5000;
    return r;
}

static Action makeAction(uint8_t type, uint8_t target, uint8_t ruleRef) {
    Action a{};
    a.id = 1;
    a.type = type;
    a.target = target;
    a.ruleRef = ruleRef;
    a.behavior = ACT_BEHAVIOR_INVERT;
    a.failsafe = ACT_FAILSAFE_ON;
    return a;
}

// Full round-trip through a serialized string (catches anything export emits
// that import can't read back, and vice versa).
static Rule roundTripRule(const Rule& in, bool* ok = nullptr) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportRule(o, in);
    char buf[512];
    serializeJson(doc, buf, sizeof(buf));
    JsonDocument doc2;
    deserializeJson(doc2, buf);
    Rule out{};
    bool r = rulesImportRule(doc2.as<JsonObjectConst>(), out);
    if (ok) *ok = r;
    return out;
}

static Action roundTripAction(const Action& in, bool* ok = nullptr) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportAction(o, in);
    char buf[512];
    serializeJson(doc, buf, sizeof(buf));
    JsonDocument doc2;
    deserializeJson(doc2, buf);
    Action out{};
    bool r = rulesImportAction(doc2.as<JsonObjectConst>(), out);
    if (ok) *ok = r;
    return out;
}

// --- Rule round-trips ---------------------------------------------------

// #130: a limit that isn't a short decimal survives export bit for bit. 80 psi
// is stored as 5.5157957 bar; at ArduinoJson's 6 digits it dumped as 5.51580,
// and a client sending that back wrote a different float.
static void test_rule_limits_keep_every_bit(void) {
    Rule in{};
    in.id = 3;
    in.sourceInput = 14;
    in.condition = RULE_OUTSIDE_BAND;
    in.severity = RULE_SEV_ALARM;
    in.limitLo = 1.0f / 3.0f;
    in.limitHi = 80.0f / 14.5038f;
    in.hysteresis = 0.1f;
    in.flags = RULE_FLAG_ENABLED;
    bool ok = false;
    Rule out = roundTripRule(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_MEMORY(&in.limitLo, &out.limitLo, sizeof(float));
    TEST_ASSERT_EQUAL_MEMORY(&in.limitHi, &out.limitHi, sizeof(float));
    TEST_ASSERT_EQUAL_MEMORY(&in.hysteresis, &out.hysteresis, sizeof(float));
}

static void test_rule_outside_band_roundtrip(void) {
    Rule in = makeRule(RULE_OUTSIDE_BAND, -1.0f, 100.0f, RULE_SEV_ALARM);
    bool ok = false;
    Rule out = roundTripRule(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(in.id, out.id);
    TEST_ASSERT_EQUAL_UINT8(in.sourceInput, out.sourceInput);
    TEST_ASSERT_EQUAL_UINT8(RULE_OUTSIDE_BAND, out.condition);
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_ALARM, out.severity);
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, out.limitLo);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, out.limitHi);
    TEST_ASSERT_EQUAL_FLOAT(2.5f, out.hysteresis);
    TEST_ASSERT_EQUAL_UINT16(60000, out.warmupMs);
    TEST_ASSERT_EQUAL_UINT16(5000, out.debounceMs);
    TEST_ASSERT_EQUAL_UINT8(RULE_FLAG_ENABLED, out.flags & RULE_FLAG_ENABLED);
}

static void test_rule_above_roundtrip(void) {
    Rule in = makeRule(RULE_ABOVE, 240.0f, 0.0f, RULE_SEV_WARNING);
    bool ok = false;
    Rule out = roundTripRule(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(RULE_ABOVE, out.condition);
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_WARNING, out.severity);
    TEST_ASSERT_EQUAL_FLOAT(240.0f, out.limitLo);
}

// A one-sided per-input alarm (Min-only floor → BELOW, Max-only ceiling → ABOVE)
// at ALARM severity is exactly what the SET <pin> ALARM MIN|MAX facade now
// persists (#312). Guard that this shape survives the save/restore round-trip:
// condition + limitLo preserved, limitHi irrelevant (single limit lives in Lo).
static void test_rule_one_sided_alarm_roundtrip(void) {
    // Ceiling (SET <pin> ALARM MAX 250 → ABOVE / ALARM)
    Rule ceil = makeRule(RULE_ABOVE, 250.0f, 0.0f, RULE_SEV_ALARM);
    bool ok = false;
    Rule out = roundTripRule(ceil, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(RULE_ABOVE, out.condition);
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_ALARM, out.severity);
    TEST_ASSERT_EQUAL_FLOAT(250.0f, out.limitLo);

    // Floor (SET <pin> ALARM MIN 0.5 → BELOW / ALARM)
    Rule floor = makeRule(RULE_BELOW, 0.5f, 0.0f, RULE_SEV_ALARM);
    ok = false;
    out = roundTripRule(floor, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(RULE_BELOW, out.condition);
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_ALARM, out.severity);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, out.limitLo);
}

static void test_rule_disabled_flag_roundtrip(void) {
    Rule in = makeRule(RULE_BELOW, 5.0f, 0.0f, RULE_SEV_NONE);
    in.flags = 0;  // disabled
    bool ok = false;
    Rule out = roundTripRule(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(0, out.flags & RULE_FLAG_ENABLED);
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_NONE, out.severity);
}

static void test_rule_export_enum_strings(void) {
    Rule in = makeRule(RULE_OUTSIDE_BAND, -1.0f, 100.0f, RULE_SEV_ALARM);
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportRule(o, in);
    TEST_ASSERT_EQUAL_STRING("OUTSIDE", o["condition"]);
    TEST_ASSERT_EQUAL_STRING("ALARM", o["severity"]);
    TEST_ASSERT_TRUE(o["enabled"].as<bool>());
}

// INFO severity survives export/import as its own token (#308).
static void test_rule_info_roundtrip(void) {
    Rule in = makeRule(RULE_ABOVE, 180.0f, 0.0f, RULE_SEV_INFO);
    bool ok = false;
    Rule out = roundTripRule(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_INFO, out.severity);

    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportRule(o, in);
    TEST_ASSERT_EQUAL_STRING("INFO", o["severity"]);
}

// --- Rule validation / defaults ----------------------------------------

static void test_rule_import_missing_id_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["input"] = 14;
    o["condition"] = "ABOVE";
    Rule out{};
    TEST_ASSERT_FALSE(rulesImportRule(doc.as<JsonObjectConst>(), out));
}

static void test_rule_import_missing_condition_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 1;
    o["input"] = 14;
    Rule out{};
    TEST_ASSERT_FALSE(rulesImportRule(doc.as<JsonObjectConst>(), out));
}

static void test_rule_import_bad_condition_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 1;
    o["input"] = 14;
    o["condition"] = "SIDEWAYS";
    Rule out{};
    TEST_ASSERT_FALSE(rulesImportRule(doc.as<JsonObjectConst>(), out));
}

static void test_rule_import_sentinel_id_rejected(void) {
    // RULES_ID_NONE (0xFF) is the empty-slot sentinel; a record carrying it
    // would silently vanish from later exports.
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = RULES_ID_NONE;
    o["input"] = 14;
    o["condition"] = "ABOVE";
    Rule out{};
    TEST_ASSERT_FALSE(rulesImportRule(doc.as<JsonObjectConst>(), out));
}

static void test_rule_import_outside_missing_hi_rejected(void) {
    // OUTSIDE with no limitHi -> zero/inverted band -> reject (not silent 0.0).
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 1;
    o["input"] = 14;
    o["condition"] = "OUTSIDE";
    o["limitLo"] = 10.0f;
    Rule out{};
    TEST_ASSERT_FALSE(rulesImportRule(doc.as<JsonObjectConst>(), out));
}

static void test_rule_import_outside_inverted_band_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 1;
    o["input"] = 14;
    o["condition"] = "OUTSIDE";
    o["limitLo"] = 100.0f;
    o["limitHi"] = 10.0f;   // hi < lo
    Rule out{};
    TEST_ASSERT_FALSE(rulesImportRule(doc.as<JsonObjectConst>(), out));
}

static void test_rule_import_outside_hysteresis_wider_than_band_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 1;
    o["input"] = 14;
    o["condition"] = "OUTSIDE";
    o["limitLo"] = 10.0f;
    o["limitHi"] = 20.0f;
    o["hysteresis"] = 5.0f;   // 2*5 >= 10: the clear insets cross, never clears (#669)
    Rule out{};
    TEST_ASSERT_FALSE(rulesImportRule(doc.as<JsonObjectConst>(), out));
    o["hysteresis"] = 4.9f;   // just inside: accepted
    TEST_ASSERT_TRUE(rulesImportRule(doc.as<JsonObjectConst>(), out));
}

static void test_action_import_sentinel_id_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = RULES_ID_NONE;
    o["type"] = "RELAY";
    o["target"] = 13;
    Action out{};
    TEST_ASSERT_FALSE(rulesImportAction(doc.as<JsonObjectConst>(), out));
}

static void test_rule_import_defaults(void) {
    // Minimal record: severity, hysteresis, timings, enabled all defaulted.
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 7;
    o["input"] = 20;
    o["condition"] = "below";  // case-insensitive
    o["limitLo"] = 9.5f;
    Rule out{};
    TEST_ASSERT_TRUE(rulesImportRule(doc.as<JsonObjectConst>(), out));
    TEST_ASSERT_EQUAL_UINT8(RULE_BELOW, out.condition);
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_NONE, out.severity);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, out.hysteresis);
    TEST_ASSERT_EQUAL_UINT16(RULE_DEFAULT_WARMUP_MS, out.warmupMs);
    TEST_ASSERT_EQUAL_UINT16(RULE_DEFAULT_DEBOUNCE_MS, out.debounceMs);
    TEST_ASSERT_EQUAL_UINT8(RULE_FLAG_ENABLED, out.flags & RULE_FLAG_ENABLED);
}

// --- Warn tri-state (#425, slice B) --------------------------------------

// SET on both sides of an OUTSIDE_BAND ALARM rule round-trips as numbers, and
// the export omits nothing (both keys present since both are SET).
static void test_rule_warn_outside_both_set_roundtrip(void) {
    Rule in = makeRule(RULE_OUTSIDE_BAND, 0.0f, 100.0f, RULE_SEV_ALARM);
    ruleSetWarnMode(in, false, RULE_WARN_SET);
    in.warnLo = 10.0f;
    ruleSetWarnMode(in, true, RULE_WARN_SET);
    in.warnHi = 90.0f;
    bool ok = false;
    Rule out = roundTripRule(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_SET, ruleWarnMode(out, false));
    TEST_ASSERT_EQUAL_FLOAT(10.0f, out.warnLo);
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_SET, ruleWarnMode(out, true));
    TEST_ASSERT_EQUAL_FLOAT(90.0f, out.warnHi);
}

// NONE on one side, AUTO (untouched) on the other: NONE must round-trip as an
// explicit JSON null, not just "absent" — that's the distinction the whole
// containsKey()-vs-isNull() tri-state exists to preserve.
static void test_rule_warn_none_vs_auto_roundtrip(void) {
    Rule in = makeRule(RULE_ABOVE, 240.0f, 0.0f, RULE_SEV_ALARM);
    ruleSetWarnMode(in, false, RULE_WARN_NONE);
    bool ok = false;
    Rule out = roundTripRule(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_NONE, ruleWarnMode(out, false));
}

// AUTO (the default / untouched mode) means the "warnLo" key is ABSENT from
// the export entirely, not present-with-a-value — exercised directly on the
// JsonObject rather than through the string round-trip, since a serialized
// absent key and a present-null key are otherwise indistinguishable to a
// casual read of the buffer.
static void test_rule_warn_auto_key_absent_on_export(void) {
    Rule in = makeRule(RULE_ABOVE, 240.0f, 0.0f, RULE_SEV_ALARM);  // AUTO by construction
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportRule(o, in);
    TEST_ASSERT_FALSE(o["warnLo"].is<float>());
    TEST_ASSERT_FALSE(o.containsKey("warnLo"));
}

// NONE exports as a present JSON null (distinguishable from "absent" = AUTO).
static void test_rule_warn_none_key_present_null_on_export(void) {
    Rule in = makeRule(RULE_BELOW, 5.0f, 0.0f, RULE_SEV_ALARM);
    ruleSetWarnMode(in, false, RULE_WARN_NONE);
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportRule(o, in);
    TEST_ASSERT_TRUE(o.containsKey("warnLo"));
    TEST_ASSERT_TRUE(o["warnLo"].isNull());
}

// A one-sided (ABOVE/BELOW) rule never emits warnHi, even if the caller
// somehow left the hi-side mode bits SET — there is no hi side for the shape.
static void test_rule_warn_hi_omitted_for_one_sided(void) {
    Rule in = makeRule(RULE_ABOVE, 240.0f, 0.0f, RULE_SEV_ALARM);
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportRule(o, in);
    TEST_ASSERT_FALSE(o.containsKey("warnHi"));
}

// Non-ALARM severity with a warn key present: the record is still imported
// (warn is never grounds for rejection outright — only rulesNormalizeWarn's
// per-side degrade is), but the key is ignored — modes stay AUTO.
static void test_rule_warn_non_alarm_severity_ignores_keys(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 4;
    o["input"] = 9;
    o["condition"] = "ABOVE";
    o["severity"] = "WARNING";
    o["limitLo"] = 100.0f;
    o["warnLo"] = 90.0f;
    Rule out{};
    TEST_ASSERT_TRUE(rulesImportRule(doc.as<JsonObjectConst>(), out));
    TEST_ASSERT_EQUAL_UINT8(RULE_SEV_WARNING, out.severity);
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_AUTO, ruleWarnMode(out, false));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, out.warnLo);
}

// warnHi on an ABOVE/BELOW record is ignored (no hi side to hold it) rather
// than rejecting the whole record.
static void test_rule_warn_hi_ignored_on_one_sided_import(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 5;
    o["input"] = 9;
    o["condition"] = "BELOW";
    o["severity"] = "ALARM";
    o["limitLo"] = 5.0f;
    o["warnHi"] = 3.0f;  // nonsensical for BELOW — must be ignored, not rejected
    Rule out{};
    TEST_ASSERT_TRUE(rulesImportRule(doc.as<JsonObjectConst>(), out));
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_AUTO, ruleWarnMode(out, true));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, out.warnHi);
}

// An illegal SET side (warnLo on the wrong side of the ABOVE limit) is
// DEGRADED to AUTO by rulesNormalizeWarn(), not rejected — the record (and
// its trip point + any relay links) is never lost over a bad warn edge
// (#425 amendment A3).
static void test_rule_warn_invalid_set_degrades_not_rejects(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 6;
    o["input"] = 9;
    o["condition"] = "ABOVE";
    o["severity"] = "ALARM";
    o["limitLo"] = 100.0f;
    o["warnLo"] = 150.0f;  // must be BELOW 100 for ABOVE — illegal
    Rule out{};
    TEST_ASSERT_TRUE(rulesImportRule(doc.as<JsonObjectConst>(), out));
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_AUTO, ruleWarnMode(out, false));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, out.warnLo);
}

// A legacy (pre-#425) record with no warn keys at all imports as AUTO on
// both sides, byte-for-byte the same as today's un-annotated behaviour.
static void test_rule_warn_legacy_record_imports_auto(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 8;
    o["input"] = 9;
    o["condition"] = "OUTSIDE";
    o["severity"] = "ALARM";
    o["limitLo"] = 0.0f;
    o["limitHi"] = 100.0f;
    Rule out{};
    TEST_ASSERT_TRUE(rulesImportRule(doc.as<JsonObjectConst>(), out));
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_AUTO, ruleWarnMode(out, false));
    TEST_ASSERT_EQUAL_UINT8(RULE_WARN_AUTO, ruleWarnMode(out, true));
}

// --- Action round-trips -------------------------------------------------

static void test_action_linked_roundtrip(void) {
    Action in = makeAction(ACT_RELAY, 13, 3);  // linked to rule #3
    bool ok = false;
    Action out = roundTripAction(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(in.id, out.id);
    TEST_ASSERT_EQUAL_UINT8(ACT_RELAY, out.type);
    TEST_ASSERT_EQUAL_UINT8(13, out.target);
    TEST_ASSERT_EQUAL_UINT8(3, out.ruleRef);
    TEST_ASSERT_EQUAL_UINT8(ACT_BEHAVIOR_INVERT, out.behavior & ACT_BEHAVIOR_INVERT);
    TEST_ASSERT_EQUAL_UINT8(ACT_FAILSAFE_ON, out.failsafe);
}

static void test_action_manual_omits_rule(void) {
    Action in = makeAction(ACT_RELAY, 5, RULES_ID_NONE);  // manual
    in.behavior = 0;
    in.failsafe = ACT_FAILSAFE_OFF;
    // Export must NOT emit a "rule" key for a manual action.
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportAction(o, in);
    TEST_ASSERT_TRUE(o["rule"].isNull());
    // ...and import maps the absence back to manual.
    bool ok = false;
    Action out = roundTripAction(in, &ok);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT8(RULES_ID_NONE, out.ruleRef);
    TEST_ASSERT_EQUAL_UINT8(0, out.behavior & ACT_BEHAVIOR_INVERT);
    TEST_ASSERT_EQUAL_UINT8(ACT_FAILSAFE_OFF, out.failsafe);
}

static void test_action_import_missing_type_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 1;
    o["target"] = 13;
    Action out{};
    TEST_ASSERT_FALSE(rulesImportAction(doc.as<JsonObjectConst>(), out));
}

static void test_action_import_bad_type_rejected(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 1;
    o["type"] = "SERVO";
    o["target"] = 13;
    Action out{};
    TEST_ASSERT_FALSE(rulesImportAction(doc.as<JsonObjectConst>(), out));
}

static void test_action_failsafe_defaults_off(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 2;
    o["type"] = "relay";   // case-insensitive
    o["target"] = 8;
    Action out{};
    TEST_ASSERT_TRUE(rulesImportAction(doc.as<JsonObjectConst>(), out));
    TEST_ASSERT_EQUAL_UINT8(ACT_FAILSAFE_OFF, out.failsafe);
    TEST_ASSERT_EQUAL_UINT8(RULES_ID_NONE, out.ruleRef);
}


// --- Multi-rule membership (#343) ---------------------------------------

// A multi-member Action exports "rules" AND keeps "rule" = rules[0], so a reader
// that predates the key still sees a working single link rather than a manual
// action. Import hands the caller members 2..N to link separately.
static void test_action_multi_rule_roundtrip(void) {
    Action in = makeAction(ACT_RELAY, 13, 3);
    const uint8_t membersIn[] = {3, 7, 11};

    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportAction(o, in, membersIn, 3);
    TEST_ASSERT_EQUAL_UINT8(3, o["rule"].as<uint8_t>());
    TEST_ASSERT_EQUAL_INT(3, (int)o["rules"].as<JsonArrayConst>().size());

    char buf[512];
    serializeJson(doc, buf, sizeof(buf));
    JsonDocument doc2;
    deserializeJson(doc2, buf);

    Action out{};
    uint8_t extra[8] = {0};
    uint8_t nExtra = 0;
    TEST_ASSERT_TRUE(rulesImportAction(doc2.as<JsonObjectConst>(), out, extra, 8, &nExtra));
    TEST_ASSERT_EQUAL_UINT8(3, out.ruleRef);   // first member stays inline
    TEST_ASSERT_EQUAL_UINT8(2, nExtra);
    TEST_ASSERT_EQUAL_UINT8(7, extra[0]);
    TEST_ASSERT_EQUAL_UINT8(11, extra[1]);
}

// A single-member Action stays on the old shape — no "rules" key at all.
static void test_action_single_member_omits_rules_array(void) {
    Action in = makeAction(ACT_RELAY, 13, 3);
    const uint8_t membersIn[] = {3};
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    rulesExportAction(o, in, membersIn, 1);
    TEST_ASSERT_TRUE(o["rules"].isNull());
    TEST_ASSERT_EQUAL_UINT8(3, o["rule"].as<uint8_t>());
}

// A pre-#343 config (only "rule") still imports as a one-member action.
static void test_action_legacy_rule_key_still_imports(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 4; o["type"] = "RELAY"; o["target"] = 9; o["rule"] = 6;
    Action out{};
    uint8_t extra[4] = {0};
    uint8_t nExtra = 99;
    TEST_ASSERT_TRUE(rulesImportAction(doc.as<JsonObjectConst>(), out, extra, 4, &nExtra));
    TEST_ASSERT_EQUAL_UINT8(6, out.ruleRef);
    TEST_ASSERT_EQUAL_UINT8(0, nExtra);
}

// An empty "rules" array is manual-only, and the 0xFF sentinel is never a member.
static void test_action_rules_array_edge_cases(void) {
    JsonDocument doc;
    JsonObject o = doc.to<JsonObject>();
    o["id"] = 4; o["type"] = "RELAY"; o["target"] = 9;
    o["rules"].to<JsonArray>();
    Action out{};
    TEST_ASSERT_TRUE(rulesImportAction(doc.as<JsonObjectConst>(), out));
    TEST_ASSERT_EQUAL_UINT8(RULES_ID_NONE, out.ruleRef);

    JsonDocument doc2;
    JsonObject o2 = doc2.to<JsonObject>();
    o2["id"] = 4; o2["type"] = "RELAY"; o2["target"] = 9;
    JsonArray arr = o2["rules"].to<JsonArray>();
    arr.add(RULES_ID_NONE);
    arr.add(2);
    Action out2{};
    TEST_ASSERT_TRUE(rulesImportAction(doc2.as<JsonObjectConst>(), out2));
    TEST_ASSERT_EQUAL_UINT8(2, out2.ruleRef);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_rule_outside_band_roundtrip);
    RUN_TEST(test_rule_above_roundtrip);
    RUN_TEST(test_rule_one_sided_alarm_roundtrip);
    RUN_TEST(test_rule_disabled_flag_roundtrip);
    RUN_TEST(test_rule_export_enum_strings);
    RUN_TEST(test_rule_info_roundtrip);
    RUN_TEST(test_rule_import_missing_id_rejected);
    RUN_TEST(test_rule_import_missing_condition_rejected);
    RUN_TEST(test_rule_import_bad_condition_rejected);
    RUN_TEST(test_rule_import_sentinel_id_rejected);
    RUN_TEST(test_rule_import_outside_missing_hi_rejected);
    RUN_TEST(test_rule_import_outside_inverted_band_rejected);
    RUN_TEST(test_rule_import_outside_hysteresis_wider_than_band_rejected);
    RUN_TEST(test_action_import_sentinel_id_rejected);
    RUN_TEST(test_rule_import_defaults);
    RUN_TEST(test_rule_warn_outside_both_set_roundtrip);
    RUN_TEST(test_rule_warn_none_vs_auto_roundtrip);
    RUN_TEST(test_rule_warn_auto_key_absent_on_export);
    RUN_TEST(test_rule_warn_none_key_present_null_on_export);
    RUN_TEST(test_rule_warn_hi_omitted_for_one_sided);
    RUN_TEST(test_rule_warn_non_alarm_severity_ignores_keys);
    RUN_TEST(test_rule_warn_hi_ignored_on_one_sided_import);
    RUN_TEST(test_rule_warn_invalid_set_degrades_not_rejects);
    RUN_TEST(test_rule_warn_legacy_record_imports_auto);
    RUN_TEST(test_action_linked_roundtrip);
    RUN_TEST(test_action_manual_omits_rule);
    RUN_TEST(test_action_import_missing_type_rejected);
    RUN_TEST(test_action_import_bad_type_rejected);
    RUN_TEST(test_action_failsafe_defaults_off);
    RUN_TEST(test_action_multi_rule_roundtrip);
    RUN_TEST(test_action_single_member_omits_rules_array);
    RUN_TEST(test_action_legacy_rule_key_still_imports);
    RUN_TEST(test_action_rules_array_edge_cases);
    RUN_TEST(test_rule_limits_keep_every_bit);
    return UNITY_END();
}
