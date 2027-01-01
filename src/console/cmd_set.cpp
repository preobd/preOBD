/*
 * cmd_set.cpp - SET command (configure inputs)
 */

#include "../config.h"

#include "command_handlers.h"
#include "command_table.h"
#include "command_helpers.h"
#include "../inputs/input_manager.h"
#include "input_display.h"
#include "../inputs/input.h"
#include "../inputs/calibration_apply.h"
#include "../inputs/measurement_compat.h"
#include "../sensors/can_sensor_library/obd_output_pids.h"
#include "../version.h"
#include "../core/system_mode.h"
#include "../config/system_config.h"
#include "../config/json_config.h"
#include "../core/message_api.h"
#include "../core/log_filter.h"
#include "../core/log_tags.h"
#include "../sensors/units_registry.h"
#include "../sensors/application_presets.h"
#include "../sensors/sensor_library.h"
#include "../core/platform.h"
#include "../config/json_registry.h"
#include "../buses/bus_manager.h"
#include "../hal/bus_defaults.h"
#include "../buses/serial_manager.h"
#include "../buses/pinctrl/pin_registry.h"
#include "../outputs/table/output_base.h"
#include "../outputs/table/output_table.h"
#include "../outputs/formats/obd_query.h"
#include "../outputs/display/display_manager.h"
#include "../rules/rules_engine.h"    // rulesParseWarnToken (#428)
#include "../rules/rules_manager.h"   // §11.5 seed default Rule from application
#if INCLUDE_ELM327
#include "../outputs/formats/output_elm327.h"
#endif
#if INCLUDE_TEST_MODE
#include "../sensors/simulate/test_mode.h"
#endif
#if INCLUDE_CAN
#include "../sensors/can/readers/can_scan.h"
#include "../sensors/can_sensor_library/standard_pids.h"
#endif
#include <string.h>
#include <ctype.h>

// CLI handlers are cold — keep them in flash, not Teensy ITCM (RAM1).
// FLASHMEM is a Teensy core macro — no-op elsewhere.
#ifndef FLASHMEM
#define FLASHMEM
#endif

//=============================================================================
// SET command — leaves and dispatch
//
// cmd_set parses <pin> once, then dispatches on <field> to one of these leaf
// handlers. Pin is threaded through because parsePin() for the keywords "CAN"
// and "I2C" allocates virtual slots via internal counters and is not
// idempotent — the leaves cannot safely re-parse it.
//=============================================================================

typedef int (*SetFieldHandler)(uint8_t pin, int argc, const char* const* argv);
struct SetField {
    const char* token;
    SetFieldHandler handler;
    const char* help;          // PROGMEM-resident one-line help; nullptr to hide
};

// Calibration-profile leaf signature. Reached via `SET <pin> CAL <profile>` so
// the leaf needs to know where its own arguments start in argv (argStart=4
// for the canonical shape: argv[0]=SET, argv[1]=<pin>, argv[2]=CAL,
// argv[3]=<profile>, argv[4..]=profile args). Centralising this offset means
// the leaf bodies stay free of magic indices.
typedef int (*CalProfileHandler)(uint8_t pin, int argc, const char* const* argv,
                                  int argStart);
struct CalProfile {
    const char* token;          // PROGMEM-resident profile keyword
    CalProfileHandler handler;
    const char* help;           // PROGMEM-resident multi-line help (nullptr ok)
    uint8_t type;               // CalibrationType the profile writes; CAL_NONE = any (BIAS, PRESET)
};

#if INCLUDE_RULES_ENGINE
// App CHANGED under existing Rule(s): their thresholds are now stale.
// Re-seed them from the new application's defaults, or warn if the new
// app has none (the old thresholds would otherwise silently mis-alarm).
static FLASHMEM void reseedRulesOnChange(uint8_t pin) {
    uint8_t n = rulesReseedRulesForInput(pin, millis());
    if (n > 0) {
        msg.control.print(FTXT("  Application changed - re-seeded "));
        msg.control.print(n);
        msg.control.println(FTXT(" Rule(s) from new defaults (RULE LIST to view)"));
    } else {
        msg.control.println(FTXT("  WARNING: existing Rule(s) on this input keep their old"));
        msg.control.println(FTXT("  thresholds (new application has no default band) - review"));
        msg.control.println(FTXT("  with RULE LIST, then RULE RESET / RULE DEL as needed"));
    }
}

// After setInputApplication(): seed the input's default Rule from the app
// template on a fresh input, re-seed on an application CHANGE, keep a
// customized Rule when the same app is re-applied (§11.5). Shared by
// `SET <pin> APPLICATION` and the combined `SET <pin> <app> <sensor>` form,
// which used to skip it and left the input with no default alarm (#487).
static FLASHMEM void seedRulesForApplication(uint8_t pin, uint8_t appIndex, uint8_t oldApp) {
    if (!rulesRuleExistsForInput(pin)) {
        // Fresh input: seed a canonical default Rule from the app template (§11.5).
        uint8_t ruleId = rulesSeedRuleForInput(pin, appIndex, millis());
        if (ruleId != RULES_ID_NONE) {
            msg.control.print(FTXT("  Seeded Rule #"));
            msg.control.print(ruleId);
            msg.control.println(FTXT(" from application defaults (RULE LIST to view)"));
        } else if (rulesRuleFreeSlot() < 0 || rulesRuleAllocId() == RULES_ID_NONE) {
            // Distinguish the genuine table/id-space-full case from the benign
            // "this application has no default alarm band" (the other reason
            // seeding returns NONE). With caps at the 254-id ceiling this is
            // effectively unreachable, but the original silent-drop bug (#296)
            // is exactly this path — surface it loudly rather than leave the
            // input unmonitored without a word.
            msg.control.println(FTXT("  WARNING: Rule table full — input configured WITHOUT an alarm"));
            msg.control.println(FTXT("  (free a Rule with RULE DEL, then SET <pin> ALARM <min> <max>)"));
        }
    } else if (appIndex != oldApp) {
        reseedRulesOnChange(pin);
    }
    // else: same app re-applied — preserve existing Rule (§11.5).
}
#endif

#if INCLUDE_CAN
// "0x0C": HEX prints lowercase on Teensy
static void printPidHex(uint8_t pid) {
    msg.control.print(FTXT("0x"));
    for (int8_t shift = 4; shift >= 0; shift -= 4) {
        uint8_t d = (pid >> shift) & 0x0F;
        msg.control.print((char)(d < 10 ? '0' + d : 'A' + d - 10));
    }
}

// Why a CAN import may not carry `app` (pidAdmitsApplication(), #640). One
// short line on every board: the mega2560's near PROGMEM has no room for a
// line per verdict. "ERROR: PID " is the SET CAN literal, merged on AVR.
//   ERROR: PID 0x0C can't carry OIL_PRESSURE
// A custom CAN ID or a dropped decode names the pin: its PID isn't the reason.
//   ERROR: CAN:3 can't carry COOLANT_TEMP
static FLASHMEM void printCanAppRefusal(PidAppVerdict v, const char* pinArg, const Input& in, uint8_t app) {
    if (v == PID_APP_NOT_STANDARD) {
        msg.control.print(FTXT("ERROR: "));
        msg.control.print(pinArg);
    } else {
        msg.control.print(FTXT("ERROR: PID "));
        printPidHex(in.customCalibration.can.source_pid);
    }
    msg.control.print(FTXT(" can't carry "));
    msg.control.println((const __FlashStringHelper*)getApplicationNameByIndex(app));
}

// SET CAN:n APPLICATION <application|NONE> on a CAN import (#640): the
// application only. The sensor, decode, names, units and OBD PID stay. Rules:
// existing ones re-seed on a change, none is seeded (SET CAN arms no alarm,
// the user is asked, #636).
static FLASHMEM int set_can_import_application(uint8_t pin, const Input& in, uint8_t appIndex,
                                               const char* const* argv) {
    const uint8_t oldApp = in.applicationIndex;
    const PidAppVerdict v = setCanImportApplication(pin, appIndex);
    if (v != PID_APP_OK) {
        printCanAppRefusal(v, argv[1], in, appIndex);
        return 1;
    }
    printInputFieldSet(argv[1], F("application"), argv[3]);
#if INCLUDE_RULES_ENGINE
    if (canImportRuleAction(rulesRuleExistsForInput(pin), appIndex, oldApp) == CAN_RULES_RESEED) {
        reseedRulesOnChange(pin);
    }
#else
    (void)oldApp;
#endif
    return 0;
}
#endif

// SET <pin> APPLICATION <application>
static int set_application(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: APPLICATION requires an application name"));
        msg.control.println(FTXT("  Hint: Use 'LIST APPLICATIONS' to see valid options"));
        return 1;
    }
    uint8_t appIndex = getApplicationIndexByName(argv[3]);
#if INCLUDE_CAN
    // A CAN import changes only its application (#640), and may go back to NONE
    Input* canIn = getInputByPin(pin);
    if (canIn != nullptr && !isCanImportInput(*canIn)) canIn = nullptr;
    if (canIn != nullptr && (appIndex != 0 || strcasecmp(argv[3], "NONE") == 0)) {
        return set_can_import_application(pin, *canIn, appIndex, argv);
    }
#endif
    if (appIndex == 0) {
        msg.control.print(FTXT("ERROR: Unknown application '"));
        msg.control.print(argv[3]);
        msg.control.println(FTXT("'"));
        msg.control.println(FTXT("  Hint: Use 'LIST APPLICATIONS' to see valid options"));
        return 1;
    }
#if INCLUDE_RULES_ENGINE
    // Capture the prior application so we can tell a fresh assignment from a
    // CHANGE — re-applying the SAME app preserves a customized Rule (§11.5), but
    // changing the measurement type invalidates the old thresholds.
    Input* prev = getInputByPin(pin);
    const uint8_t oldApp = prev ? prev->applicationIndex : 0;
#endif
    if (setInputApplication(pin, appIndex)) {
        printInputFieldSet(argv[1], F("application"), argv[3]);
#if INCLUDE_RULES_ENGINE
        seedRulesForApplication(pin, appIndex, oldApp);
#endif
        return 0;
    }
    return 1;
}

// SET <pin> SENSOR <category> <preset>  (two-layer syntax)
// SET <pin> SENSOR <sensor>             (legacy flat syntax)
static int set_sensor(uint8_t pin, int argc, const char* const* argv) {
    // Even CAN_IMPORT: setInputSensor() clears the CAN decode (#640)
    if (isCanPin(pin)) {
        printCanPinRefusal();
        return 1;
    }
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: SENSOR requires arguments"));
        msg.control.println(FTXT("  Usage: SET <pin> SENSOR <category> <preset>"));
        msg.control.println(FTXT("     or: SET <pin> SENSOR <sensor_name>"));
        msg.control.println(FTXT("  Hint: Use 'LIST SENSORS' to see categories"));
        return 1;
    }

    uint8_t sensorIndex = 0;

    // Try two-layer syntax: SET <pin> SENSOR <category> <preset>
    if (argc >= 5) {
        SensorCategory cat = getCategoryByName(argv[3]);
        if (cat < CAT_COUNT) {
            sensorIndex = getSensorIndexByCategoryAndName(cat, argv[4]);
            if (sensorIndex == 0) {
                msg.control.print(FTXT("ERROR: Unknown sensor '"));
                msg.control.print(argv[4]);
                msg.control.print(FTXT("' in category '"));
                msg.control.print(argv[3]);
                msg.control.println(FTXT("'"));
                msg.control.print(FTXT("  Hint: Use 'LIST SENSORS "));
                msg.control.print(argv[3]);
                msg.control.println(FTXT("' to see valid options"));
                return 1;
            }
        }
    }

    // Fall back to legacy flat syntax: SET <pin> SENSOR <sensor>
    if (sensorIndex == 0) {
        sensorIndex = getSensorIndexByName(argv[3]);
    }

    if (sensorIndex == 0) {
        // Check if argv[3] is a category name (user forgot preset)
        SensorCategory cat = getCategoryByName(argv[3]);
        if (cat < CAT_COUNT) {
            msg.control.print(FTXT("ERROR: Missing preset. Usage: SET "));
            msg.control.print(argv[1]);
            msg.control.print(FTXT(" SENSOR "));
            msg.control.print(argv[3]);
            msg.control.println(FTXT(" <preset>"));
            msg.control.print(FTXT("  Hint: Use 'LIST SENSORS "));
            msg.control.print(argv[3]);
            msg.control.println(FTXT("' to see available presets"));
        } else {
            msg.control.print(FTXT("ERROR: Unknown sensor or category '"));
            msg.control.print(argv[3]);
            msg.control.println(FTXT("'"));
            msg.control.println(FTXT("  Hint: Use 'LIST SENSORS' to see categories"));
        }
        return 1;
    }

    if (setInputSensor(pin, sensorIndex)) {
        // getSensorNameByIndex returns a PROGMEM-resident string (see
        // sensor_helpers.h: READ_SENSOR_NAME does pgm_read_ptr on a flash
        // pointer), so the __FlashStringHelper* cast prints correctly on AVR.
        const char* sensorName = getSensorNameByIndex(sensorIndex);
        if (sensorName) {
            printInputFieldSet(argv[1], F("sensor"),
                               (const __FlashStringHelper*)sensorName);
        } else {
            printInputFieldSet(argv[1], F("sensor"), argv[argc >= 5 ? 4 : 3]);
        }
        return 0;
    }
    return 1;
}

// SET <pin> NAME <full_name>
// 32-char display label. Routes through requireInput so an unconfigured pin
// produces the standard error (resolves #205 — silent failure on unknown pin).
static int set_name(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: NAME requires a name string"));
        return 1;
    }
    if (!requireInput(pin)) return 1;
    setInputDisplayName(pin, argv[3]);
    printInputFieldSet(argv[1], F("name"), argv[3]);
    return 0;
}

// SET <pin> ABBR <abbreviation>
// 8-char display abbreviation. Routes through requireInput (#205).
static int set_abbr(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: ABBR requires an abbreviation string"));
        return 1;
    }
    if (!requireInput(pin)) return 1;
    setInputAbbr(pin, argv[3]);
    printInputFieldSet(argv[1], F("abbreviation"), argv[3]);
    return 0;
}

// SET <pin> INPUT ENABLE|DISABLE
static int set_input(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: INPUT requires ENABLE or DISABLE"));
        return 1;
    }
    bool enable;
    if (streq_P(argv[3], PSTR("ENABLE"))) {
        enable = true;
    } else if (streq_P(argv[3], PSTR("DISABLE"))) {
        enable = false;
    } else {
        msg.control.println(FTXT("ERROR: INPUT requires ENABLE or DISABLE"));
        return 1;
    }
    if (!requireInput(pin)) return 1;
    enableInput(pin, enable);
    printInputFlag(argv[1], F("input"), enable);
    return 0;
}

// SET <pin> DISPLAY ENABLE|DISABLE
static int set_display(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: DISPLAY requires ENABLE or DISABLE"));
        return 1;
    }
    if (streq_P(argv[3], PSTR("ENABLE"))) {
        if (enableInputDisplay(pin, true)) {
            printInputFlag(argv[1], F("display"), true);
            return 0;
        }
        return 1;
    }
    if (streq_P(argv[3], PSTR("DISABLE"))) {
        if (enableInputDisplay(pin, false)) {
            printInputFlag(argv[1], F("display"), false);
            return 0;
        }
        return 1;
    }
    msg.control.println(FTXT("ERROR: DISPLAY requires ENABLE or DISABLE"));
    return 1;
}

// SET <pin> UNITS <units>
static int set_units(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: UNITS requires a unit name"));
        return 1;
    }
    Input* input = requireInput(pin);
    if (!input) return 1;
    // Strict lookup: getUnitsIndexByName() maps a typo to CELSIUS (#458).
    uint8_t unitsIndex = findUnitsIndexByName(argv[3]);
    if (unitsIndex == UNITS_NOT_FOUND) {
        msg.control.print(FTXT("ERROR: Unknown units '"));
        msg.control.print(argv[3]);
        msg.control.println(FTXT("'"));
        msg.control.println(FTXT("  Hint: LIST UNITS JSON shows every unit and what it measures"));
        return 1;
    }
    MeasurementType want = inputMeasurementTypeOf(*input);
    if (!setInputUnits(pin, unitsIndex)) {
        MeasurementType got = (MeasurementType)pgm_read_byte(&UNITS_REGISTRY[unitsIndex].measurementType);
        msg.control.print(FTXT("ERROR: "));
        msg.control.print(argv[3]);
        msg.control.print(FTXT(" is a "));
        msg.control.print(measurementTypeName(got));
        msg.control.print(FTXT(" unit; this input measures "));
        msg.control.println(measurementTypeName(want));
        return 1;
    }
    printInputFieldSet(argv[1], F("units"), argv[3]);
    return 0;
}

#if INCLUDE_RULES_ENGINE
// One WARN value token, shared by the SET <pin> ALARM WARN facade below.
// Parse one WARN token via the shared rulesParseWarnToken(); on a bad token
// print the error and return false (#428 — a typo used to become SET 0). Same
// wording as cmd_rule.cpp's copy so both surfaces read identically.
static FLASHMEM bool parseWarnToken(const char* tok, RuleWarnMode& mode, float& val) {
    if (rulesParseWarnToken(tok, mode, val)) return true;
    msg.control.print(FTXT("ERROR: WARN value not a number (or NONE/AUTO): "));
    msg.control.println(tok);
    return false;
}

// Side-specific WARN validation error, mirroring cmd_rule.cpp's checkWarnSide
// wording exactly (the operator sees the same message from either surface).
static FLASHMEM void printWarnSideError(uint8_t condition, bool hiSide, float limitLo, float limitHi,
                                          float warnLo, float warnHi) {
    if (condition == RULE_ABOVE) {
        msg.control.println(FTXT("ERROR: WARN must be below the ABOVE limit"));
    } else if (condition == RULE_BELOW) {
        msg.control.println(FTXT("ERROR: WARN must be above the BELOW limit"));
    } else if (condition == RULE_OUTSIDE_BAND) {
        const float warnVal = hiSide ? warnHi : warnLo;
        const bool inBand = (limitLo < warnVal) && (warnVal < limitHi);
        if (!inBand) {
            msg.control.println(FTXT("ERROR: WARN must be inside the OUTSIDE band"));
        } else {
            msg.control.println(FTXT("ERROR: WARN lo must be < hi"));
        }
    } else {
        msg.control.println(FTXT("ERROR: WARN not supported for this rule's condition"));
    }
}
#endif

// SET <pin> ALARM <min> <max> | DISABLE
// Facade over the input's canonical alarm Rule (severity ALARM, §11.5): upserts
// one input-keyed Rule, preserving its id and any Action links. This is the
// per-input alarm surface the webapp and CLI expose, in three shapes (#312):
//   SET <pin> ALARM <min> <max>   band    → OUTSIDE_BAND
//   SET <pin> ALARM MIN <v>       floor   → BELOW  (alarm when value < v)
//   SET <pin> ALARM MAX <v>       ceiling → ABOVE  (alarm when value > v)
// The general engine is still reachable via RULE ADD for WARNING/INFO/NONE Rules.
static int set_alarm(uint8_t pin, int argc, const char* const* argv) {
#if !INCLUDE_RULES_ENGINE
    (void)pin; (void)argc; (void)argv;
    msg.control.println(FTXT("ERROR: alarms require the rules engine (not built into this firmware)"));
    return 1;
#else
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: usage: SET <pin> ALARM <min> <max> | MIN <v> | MAX <v> | WARN <lo> [<hi>] | DISABLE"));
        return 1;
    }
    if (getInputByPin(pin) == nullptr) {
        msg.control.println(FTXT("ERROR: no input configured on that pin (SET its APPLICATION first)"));
        return 1;
    }

    // SET <pin> ALARM WARN <lo|NONE|AUTO> [<hi|NONE|AUTO>] — edit the warn tier
    // of the input's canonical alarm Rule. Matched BEFORE the MIN/MAX/numeric
    // band branches below (else atof("WARN") silently parses as a band edge,
    // #425 amendment A8).
    if (streq_P(argv[3], PSTR("WARN"))) {
        int alarmSlot = rulesAlarmRuleSlotForInput(pin);
        if (alarmSlot < 0) {
            msg.control.println(FTXT("ERROR: no alarm Rule on this input (set one with SET <pin> ALARM <min> <max> | MIN <v> | MAX <v>)"));
            return 1;
        }
        const Rule existing = rules[alarmSlot];  // copy: for the error report after a rejected write
        const bool needsHi = (existing.condition == RULE_OUTSIDE_BAND);
        if (argc < 5) {
            msg.control.println(needsHi ? F("ERROR: WARN needs <lo> <hi>") : F("ERROR: WARN needs <lo>"));
            return 1;
        }
        RuleWarnMode loMode, hiMode = RULE_WARN_AUTO;
        float lo, hi = 0.0f;
        if (!parseWarnToken(argv[4], loMode, lo)) return 1;
        if (needsHi) {
            if (argc < 6) {
                msg.control.println(FTXT("ERROR: WARN needs <lo> <hi>"));
                return 1;
            }
            if (!parseWarnToken(argv[5], hiMode, hi)) return 1;
        }
        // Fixed arity on both shapes — a trailing token is a typo, not something
        // to swallow silently.
        const int expectedArgc = needsHi ? 6 : 5;
        if (argc > expectedArgc) {
            msg.control.print(FTXT("ERROR: unexpected token: "));
            msg.control.println(argv[expectedArgc]);
            return 1;
        }
        uint8_t badSide = 0xFF;
        if (!rulesSetAlarmWarnForInput(pin, loMode, lo, hiMode, hi, &badSide)) {
            if (badSide == 0xFF) {
                msg.control.println(FTXT("ERROR: no alarm Rule on this input (set one with SET <pin> ALARM <min> <max> | MIN <v> | MAX <v>)"));
            } else {
                printWarnSideError(existing.condition, badSide == 1, existing.limitLo, existing.limitHi, lo, hi);
            }
            return 1;
        }
        msg.control.println(FTXT("Alarm warn updated. SAVE to persist."));
        return 0;
    }

    // SET <pin> ALARM DISABLE|OFF — remove the input's alarm Rule.
    if (streq_P(argv[3], PSTR("DISABLE")) || streq_P(argv[3], PSTR("OFF"))) {
        uint8_t released = 0;
        if (rulesRemoveAlarmRuleForInput(pin, &released)) {
            msg.control.println(FTXT("Alarm removed (Rule deleted). SAVE to persist."));
            // Clearing an alarm doesn't look like an action command, so say it
            // out loud when it just dropped a relay someone was holding (#329).
            if (released) {
                msg.control.print(FTXT("  NOTE: released "));
                msg.control.print(released);
                msg.control.println(FTXT(" driven action(s) that followed it; they are now OFF"));
            }
        } else {
            msg.control.println(FTXT("No alarm Rule on that input - nothing to remove."));
        }
        return 0;
    }

    // Resolve the shape: one-sided MIN/MAX keyword, or a two-number band.
    uint8_t condition;
    float lo, hi = 0.0f;
    const bool isMin = streq_P(argv[3], PSTR("MIN"));
    const bool isMax = streq_P(argv[3], PSTR("MAX"));
    if (isMin || isMax) {
        // SET <pin> ALARM MIN|MAX <v> — one-sided floor/ceiling.
        if (argc < 5) {
            msg.control.println(FTXT("ERROR: ALARM MIN|MAX needs a value"));
            return 1;
        }
        condition = isMin ? RULE_BELOW : RULE_ABOVE;  // floor→BELOW, ceiling→ABOVE
        if (!readNumbers(&argv[4], 1, &lo)) return 1;
    } else {
        // SET <pin> ALARM <min> <max> — two-sided band.
        if (argc < 5) {
            msg.control.println(FTXT("ERROR: ALARM needs <min> <max> (or MIN <v> | MAX <v> | DISABLE)"));
            return 1;
        }
        condition = RULE_OUTSIDE_BAND;
        float band[2];
        if (!readNumbers(&argv[3], 2, band)) return 1;
        lo = band[0];
        hi = band[1];
        if (!(lo < hi)) {
            msg.control.println(FTXT("ERROR: ALARM band requires min < max (use MIN/MAX for one-sided)"));
            return 1;
        }
    }

    bool created = (rulesAlarmRuleSlotForInput(pin) < 0);
    uint8_t warnReset = 0;
    uint8_t id = rulesSetAlarmRuleForInput(pin, condition, lo, hi, millis(), &warnReset);
    if (id == RULES_ID_NONE) {
        msg.control.print(FTXT("ERROR: rule table full ("));
        msg.control.print(MAX_RULES);
        msg.control.println(FTXT(") - free a Rule (RULE LIST / RULE DEL) and retry"));
        return 1;
    }
    msg.control.print(FTXT("Alarm Rule #"));
    msg.control.print(id);
    msg.control.println(created ? F(" created. SAVE to persist.")
                                : F(" updated. SAVE to persist."));
    // A limit/shape move can strand a SET warn edge on the wrong side of the
    // new limit, or (shape change) leave a warn setting on a side the new shape
    // doesn't have — applyAlarmShape() degrades/clears it rather than blocking
    // the edit (#425 amendment A7, #427). Say so, or the operator's earlier
    // explicit warn edge just vanishes with no explanation. Sides are named as
    // the operator set them (min/max), not by storage slot.
    if (warnReset & RULE_WARN_RESET_MIN) {
        msg.control.println(FTXT("  NOTE: warn min reset to AUTO (limit moved past it)"));
    }
    if (warnReset & RULE_WARN_RESET_MAX) {
        msg.control.println(FTXT("  NOTE: warn max reset to AUTO (limit moved past it)"));
    }
    if (warnReset & RULE_WARN_DROPPED_MIN) {
        msg.control.println(FTXT("  NOTE: warn min cleared (a MAX-only alarm has no lower side)"));
    }
    if (warnReset & RULE_WARN_DROPPED_MAX) {
        msg.control.println(FTXT("  NOTE: warn max cleared (a MIN-only alarm has no upper side)"));
    }
    return 0;
#endif
}

// SET <pin> DIVIDER <ratio>
// Voltage divider ratio at the ADC pin (V_at_pin / V_at_sensor).
static int set_divider(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: DIVIDER requires a ratio (e.g. 0.6 for 2.2k/3.3k)"));
        return 1;
    }
    float ratio;
    if (!readNumbers(&argv[3], 1, &ratio)) return 1;
    if (ratio <= 0.0f || ratio > 1.0f) {
        msg.control.println(FTXT("ERROR: Divider ratio must be > 0.0 and <= 1.0"));
        return 1;
    }
    Input* input = requireInput(pin);
    if (!input) return 1;
    // A ratio the read path never applies would be accepted and silently do
    // nothing. 1.0 ("no divider") is always allowed so any input can be cleared.
    if (ratio != 1.0f && !inputHonorsDivider(input)) {
        msg.control.println(FTXT("ERROR: DIVIDER only applies to linear voltage-output sensors"));
        msg.control.println(FTXT("  This input's sensor ignores it (resistive, thermistor or VOLTAGE_DIVIDER)"));
        return 1;
    }
    // A custom linear calibration's voltages are sensor-side and judged
    // against SYSTEM_VOLTAGE / ratio (#467): a larger ratio must not leave the
    // curve above what the pin can see.
    if (!calLinearFitsRatio(input, ratio)) {
        msg.control.print(FTXT("ERROR: This input's calibration reaches "));
        msg.control.print(input->customCalibration.pressureLinear.voltage_max);
        msg.control.println(FTXT("V, which this ratio can't read"));
        msg.control.println(FTXT("  Change the calibration first (SET <pin> CAL ...)"));
        return 1;
    }
    input->divider_ratio = ratio;
    printInputFieldSet(argv[1], F("divider ratio"), ratio, 3);
    return 0;
}

// SET <pin> ROUTE ALL|<id> ENABLE|DISABLE (#612): which outputs this input is
// sent to, one route bit per output id (OUTPUT LIST). Replaces SET <pin> OUTPUT.
static int set_route(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 5) {
        msg.control.println(FTXT("ERROR: ROUTE requires an output and ENABLE or DISABLE"));
        msg.control.println(FTXT("  Usage: SET <pin> ROUTE <id|ALL> <ENABLE|DISABLE>   (ids: OUTPUT LIST)"));
        return 1;
    }
    bool enable;
    if (streq_P(argv[4], PSTR("ENABLE"))) {
        enable = true;
    } else if (streq_P(argv[4], PSTR("DISABLE"))) {
        enable = false;
    } else {
        msg.control.println(FTXT("ERROR: Expected ENABLE or DISABLE"));
        return 1;
    }
    Input* input = requireInput(pin);
    if (!input) return 1;

    if (streq_P(argv[3], PSTR("ALL"))) {
        input->routeMask = enable ? ROUTE_MASK_ALL : 0x00;
        printInputFlag(argv[1], F("routes to every output"), enable);
        return 0;
    }

    const char* tok = argv[3];
    const bool digit = isdigit((unsigned char)tok[0]) && tok[1] == '\0';
    const uint8_t id = digit ? (uint8_t)(tok[0] - '0') : OUT_ID_NONE;
    if (id == OUT_ID_NONE || !outputExists(id)) {
        msg.control.print(FTXT("ERROR: No output '"));
        msg.control.print(tok);
        msg.control.println(FTXT("'"));
        msg.control.println(FTXT("  OUTPUT LIST shows the outputs and their ids"));
        return 1;
    }
    setInputRoute(pin, id, enable);
    msg.control.print(FTXT("Input "));
    msg.control.print(argv[1]);
    msg.control.print(enable ? F(" routed to output ") : F(" no longer routed to output "));
    msg.control.print(id);
    msg.control.print(FTXT(" ("));
    printOutputLabel(id);
    msg.control.println(FTXT(")"));
    printSaveReminder();
    return 0;
}

// SET <pin> CAL PRESET — clear custom calibration, restore preset.
// Same backend as `CLEAR <pin> CALIBRATION`.
static int set_cal_preset(uint8_t pin, int argc, const char* const* argv,
                          int argStart) {
    (void)argc; (void)argStart;
    if (!clearInputCalibration(pin)) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }
    msg.control.print(FTXT("Cleared custom calibration for pin "));
    msg.control.println(argv[1]);
    msg.control.println(FTXT("Using preset calibration from sensor library"));
    printSaveReminder();
    return 0;
}

// SET <pin> CAL RPM <poles> <ratio> [<mult>] <timeout> <min> <max>
static int set_cal_rpm(uint8_t pin, int argc, const char* const* argv,
                       int argStart) {
    // 5 params -> argc == argStart+5; 6 params (with custom mult) -> argStart+6.
    if (argc != argStart + 5 && argc != argStart + 6) {
        msg.control.println(FTXT("ERROR: RPM requires 5 or 6 parameters"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL RPM <poles> <ratio> <timeout> <min> <max>"));
        msg.control.println(FTXT("     or: SET <pin> CAL RPM <poles> <ratio> <mult> <timeout> <min> <max>"));
        msg.control.println(FTXT("  Example: SET 5 CAL RPM 12 3.0 2000 100 8000"));
        msg.control.println(FTXT("       or: SET 5 CAL RPM 12 3.0 1.02 2000 100 8000"));
        return 1;
    }

    Input* input = requireInput(pin);
    if (!input) return 1;

    const bool hasCustomMult = (argc == argStart + 6);
    const char* const* limits = &argv[argStart + (hasCustomMult ? 3 : 2)];  // timeout, min, max
    uint32_t poles32, timeout_ms, min_rpm, max_rpm;
    float ratios[2] = {0.0f, 1.0f};  // pulley ratio, multiplier
    if (!readWhole(argv[argStart], 0xFFFF, &poles32) ||
        !readNumbers(&argv[argStart + 1], hasCustomMult ? 2 : 1, ratios) ||
        !readWhole(limits[0], 0xFFFF, &timeout_ms) ||
        !readWhole(limits[1], 0xFFFF, &min_rpm) ||
        !readWhole(limits[2], 0xFFFF, &max_rpm)) return 1;
    const byte poles = poles32 > 255 ? 255 : (byte)poles32;  // too many either way
    const float pulley_ratio = ratios[0], calibration_mult = ratios[1];

    CalApplyStatus st = applyCalRpm(input, poles, pulley_ratio, calibration_mult,
                                    timeout_ms, min_rpm, max_rpm);
    switch (st) {
        case CAL_APPLY_OK:
            break;
        case CAL_APPLY_ERR_POLES:
            msg.control.println(FTXT("ERROR: Poles must be between 2 and 32"));
            return 1;
        case CAL_APPLY_ERR_PULLEY_RATIO:
            msg.control.println(FTXT("ERROR: Pulley ratio must be between 0.5 and 10.0"));
            return 1;
        case CAL_APPLY_ERR_CAL_MULT:
            msg.control.println(FTXT("ERROR: Calibration multiplier must be between 0.5 and 2.0"));
            return 1;
        case CAL_APPLY_ERR_TIMEOUT:
            msg.control.println(FTXT("ERROR: Timeout must be between 100 and 10000 ms"));
            return 1;
        default:
            msg.control.println(FTXT("ERROR: min_rpm must be less than max_rpm"));
            return 1;
    }

    msg.control.print(FTXT("RPM calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  Poles: "));
    msg.control.println(poles);
    msg.control.print(FTXT("  Pulley Ratio: "));
    msg.control.print(pulley_ratio, 2);
    msg.control.println(FTXT(":1"));
    msg.control.print(FTXT("  Calibration Mult: "));
    msg.control.println(calibration_mult, 4);
    msg.control.print(FTXT("  Timeout: "));
    msg.control.print(timeout_ms);
    msg.control.println(FTXT(" ms"));
    msg.control.print(FTXT("  Valid Range: "));
    msg.control.print(min_rpm);
    msg.control.print(FTXT("-"));
    msg.control.print(max_rpm);
    msg.control.println(FTXT(" RPM"));
    float effective_ppr = (poles / 2.0) * pulley_ratio * calibration_mult;
    msg.control.print(FTXT("  Effective: "));
    msg.control.print(effective_ppr, 2);
    msg.control.println(FTXT(" pulses/engine-rev"));
    printSaveReminder();
    return 0;
}

// SET <pin> CAL COIL <sparks> [<timeout> <min> <max>]   (#816)
static int set_cal_coil(uint8_t pin, int argc, const char* const* argv,
                        int argStart) {
    if (argc != argStart + 1 && argc != argStart + 4) {
        msg.control.println(FTXT("ERROR: COIL requires 1 or 4 parameters"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL COIL <sparks> [<timeout> <min> <max>]"));
        msg.control.println(FTXT("  <sparks> in two engine turns: the cylinder count, for one coil or a tach output"));
        msg.control.println(FTXT("  Example: SET 5 CAL COIL 4"));
        return 1;
    }

    Input* input = requireInput(pin);
    if (!input) return 1;

    uint32_t v[4];
    SensorInfo info;
    CoilCalibration def;
    loadSensorInfo(getSensorByIndex(input->sensorIndex), &info);  // set_cal() checked it is a coil sensor
    memcpy_P(&def, info.defaultCalibration, sizeof(def));
    v[1] = def.timeout_ms;
    v[2] = def.min_rpm;
    v[3] = def.max_rpm;
    for (uint8_t i = 0; i < argc - argStart; i++) {
        if (!readWhole(argv[argStart + i], i ? 0xFFFF : 255, &v[i])) return 1;
    }

    switch (applyCalCoil(input, (uint8_t)v[0], (uint16_t)v[1], (uint16_t)v[2], (uint16_t)v[3])) {
        case CAL_APPLY_OK:
            break;
        case CAL_APPLY_ERR_SPARKS:
            msg.control.println(FTXT("ERROR: Sparks per two turns must be between 1 and 16"));
            return 1;
        case CAL_APPLY_ERR_TIMEOUT:
            msg.control.println(FTXT("ERROR: Timeout must be between 100 and 10000 ms"));
            return 1;
        default:
            msg.control.println(FTXT("ERROR: min_rpm must be less than max_rpm"));
            return 1;
    }

    msg.control.print(FTXT("Coil RPM calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  Sparks per 2 turns: "));
    msg.control.println(v[0]);
    msg.control.print(FTXT("  Timeout: "));
    msg.control.print(v[1]);
    msg.control.println(FTXT(" ms"));
    msg.control.print(FTXT("  Valid Range: "));
    msg.control.print(v[2]);
    msg.control.print(FTXT("-"));
    msg.control.print(v[3]);
    msg.control.println(FTXT(" RPM"));
    printSaveReminder();
    return 0;
}

// SET <pin> CAL SPEED <ppr> <tire_circ_mm> <ratio> [<mult>] <timeout> <max_speed>
static int set_cal_speed(uint8_t pin, int argc, const char* const* argv,
                         int argStart) {
    // 5 params -> argc == argStart+5; 6 params (with custom mult) -> argStart+6.
    if (argc != argStart + 5 && argc != argStart + 6) {
        msg.control.println(FTXT("ERROR: SPEED requires 5 or 6 parameters"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL SPEED <ppr> <tire_circ> <ratio> <timeout> <max_speed>"));
        msg.control.println(FTXT("     or: SET <pin> CAL SPEED <ppr> <tire_circ> <ratio> <mult> <timeout> <max_speed>"));
        msg.control.println(FTXT("  Example: SET 2 CAL SPEED 100 2008 3.73 2000 300"));
        msg.control.println(FTXT("       or: SET 2 CAL SPEED 100 2008 3.73 1.05 2000 300"));
        return 1;
    }

    Input* input = requireInput(pin);
    if (!input) return 1;

    const bool hasCustomMult = (argc == argStart + 6);
    const char* const* limits = &argv[argStart + (hasCustomMult ? 4 : 3)];  // timeout, max speed
    uint32_t pulses32, tire_circumference_mm, timeout_ms, max_speed_kph;
    float ratios[2] = {0.0f, 1.0f};  // final drive ratio, multiplier
    if (!readWhole(argv[argStart], 0xFFFF, &pulses32) ||
        !readWhole(argv[argStart + 1], 0xFFFF, &tire_circumference_mm) ||
        !readNumbers(&argv[argStart + 2], hasCustomMult ? 2 : 1, ratios) ||
        !readWhole(limits[0], 0xFFFF, &timeout_ms) ||
        !readWhole(limits[1], 0xFFFF, &max_speed_kph)) return 1;
    const uint8_t pulses_per_rev = pulses32 > 255 ? 255 : (uint8_t)pulses32;  // too many either way
    const float final_drive_ratio = ratios[0], calibration_mult = ratios[1];

    CalApplyStatus st = applyCalSpeed(input, pulses_per_rev, tire_circumference_mm,
                                      final_drive_ratio, calibration_mult, timeout_ms,
                                      max_speed_kph);
    switch (st) {
        case CAL_APPLY_OK:
            break;
        case CAL_APPLY_ERR_SPEED_PPR:
            msg.control.println(FTXT("ERROR: Pulses per rev must be between 1 and 250"));
            return 1;
        case CAL_APPLY_ERR_SPEED_TIRE:
            msg.control.println(FTXT("ERROR: Tire circumference must be between 500 and 5000 mm"));
            return 1;
        case CAL_APPLY_ERR_SPEED_RATIO:
            msg.control.println(FTXT("ERROR: Drive ratio must be between 0.5 and 10.0"));
            return 1;
        case CAL_APPLY_ERR_SPEED_MULT:
            msg.control.println(FTXT("ERROR: Calibration multiplier must be between 0.5 and 2.0"));
            return 1;
        case CAL_APPLY_ERR_SPEED_TIMEOUT:
            msg.control.println(FTXT("ERROR: Timeout must be between 100 and 10000 ms"));
            return 1;
        default:
            msg.control.println(FTXT("ERROR: Max speed must be between 50 and 500 km/h"));
            return 1;
    }

    msg.control.print(FTXT("Speed calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  Pulses/Rev: "));
    msg.control.println(pulses_per_rev);
    msg.control.print(FTXT("  Tire Circumference: "));
    msg.control.print(tire_circumference_mm);
    msg.control.println(FTXT(" mm"));
    msg.control.print(FTXT("  Drive Ratio: "));
    msg.control.print(final_drive_ratio, 2);
    msg.control.println(FTXT(":1"));
    msg.control.print(FTXT("  Calibration Mult: "));
    msg.control.println(calibration_mult, 4);
    msg.control.print(FTXT("  Timeout: "));
    msg.control.print(timeout_ms);
    msg.control.println(FTXT(" ms"));
    msg.control.print(FTXT("  Max Speed: "));
    msg.control.print(max_speed_kph);
    msg.control.println(FTXT(" km/h"));
    printSaveReminder();
    return 0;
}

// SET <pin> OBD_PID <0xNN|N>
static int set_obd_pid(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: OBD_PID requires 1 parameter"));
        msg.control.println(FTXT("  Usage: SET <pin> OBD_PID <0xNN|N>"));
        msg.control.println(FTXT("  0x00 removes this input from the OBD-II output table"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    uint16_t pidVal;
    if (!parsePidLiteral(argv[3], &pidVal)) {
        msg.control.println(FTXT("ERROR: OBD_PID requires a numeric or 0xNN hex PID"));
        return 1;
    }
    if (pidVal > 0xFF) {
        msg.control.println(FTXT("ERROR: PID must be between 0x00 and 0xFF"));
        return 1;
    }
    uint8_t pid = (uint8_t)pidVal;

    // A J1979 or preOBD-block PID carries one quantity with a fixed layout
    // (obd_output_pids.h, #516): a scanner would decode the wrong thing
    ObdOutputPid spec;
    if (pid != 0 && obdOutputSpec(pid, spec) &&
        !obdSpecAccepts(spec, (MeasurementType)input->measurementType)) {
        msg.control.print(FTXT("ERROR: PID 0x"));
        if (pid < 0x10) msg.control.print('0');
        msg.control.print(pid, HEX);
        msg.control.print(FTXT(" carries "));
        msg.control.print(measurementTypeName(spec.measurementType));
        msg.control.print(FTXT("; this input measures "));
        msg.control.println(measurementTypeName((MeasurementType)input->measurementType));
        return 1;
    }

    // The table's reply length for a table-defined PID; otherwise the input's
    // own (at least 1, so an unset length doesn't silently drop the PID)
    uint8_t length = pid != 0 ? obdLengthFor(pid, input->obd2length) : input->obd2length;

    setInputOBD(pin, pid, length);
    obdQuery_buildLookupTable();

    msg.control.print(FTXT("OBD PID set for pin "));
    msg.control.print(argv[1]);
    msg.control.print(FTXT(": 0x"));
    if (pid < 0x10) msg.control.print('0');
    msg.control.print(pid, HEX);
    msg.control.print(FTXT(", length "));
    msg.control.println(length);
    printSaveReminder();
    return 0;
}

// SET <pin> OBD_LENGTH <1-5>
static int set_obd_length(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: OBD_LENGTH requires 1 parameter"));
        msg.control.println(FTXT("  Usage: SET <pin> OBD_LENGTH <1-5>"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    // A table-defined PID has a fixed length (0x70 boost is 10 bytes): keep
    // it, whatever is asked. Clients re-send the length they read back, so
    // this must not be an error.
    ObdOutputPid spec;
    uint32_t length;
    if (!readWhole(argv[3], 255, &length)) return 1;
    if (input->obd2pid != 0 && obdOutputSpec(input->obd2pid, spec)) {
        length = spec.length;
    } else if (length < 1 || length > 5) {
        msg.control.println(FTXT("ERROR: OBD_LENGTH must be between 1 and 5"));
        return 1;
    }

    setInputOBD(pin, input->obd2pid, (uint8_t)length);
    obdQuery_buildLookupTable();

    msg.control.print(FTXT("OBD response length set for pin "));
    msg.control.print(argv[1]);
    msg.control.print(FTXT(": "));
    msg.control.println(length);
    printSaveReminder();
    return 0;
}

#if INCLUDE_CAN
// SET <pin> CAN_TIMEOUT <ms>
static int set_can_timeout(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: CAN_TIMEOUT requires 1 parameter"));
        msg.control.println(FTXT("  Usage: SET <pin> CAN_TIMEOUT <ms>"));
        msg.control.println(FTXT("  Example: SET CAN:0 CAN_TIMEOUT 500"));
        msg.control.println(FTXT("  Range: 100-30000 ms (default 2000)"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }
    if (input->calibrationType != CAL_CAN_IMPORT) {
        msg.control.println(FTXT("ERROR: CAN_TIMEOUT only applies to CAN-imported sensors"));
        return 1;
    }

    uint32_t timeout_ms;
    if (!readWhole(argv[3], 0xFFFF, &timeout_ms)) return 1;
    if (timeout_ms < 100 || timeout_ms > 30000) {
        msg.control.println(FTXT("ERROR: Timeout must be between 100 and 30000 ms"));
        return 1;
    }

    if (!input->flags.useCustomCalibration) {
        memcpy_P(&input->customCalibration.can, input->presetCalibration, sizeof(input->customCalibration.can));
        input->flags.useCustomCalibration = true;
    }
    input->customCalibration.can.timeout_ms = (uint16_t)timeout_ms;

    msg.control.print(FTXT("CAN timeout set for pin "));
    msg.control.print(argv[1]);
    msg.control.print(FTXT(": "));
    msg.control.print(timeout_ms);
    msg.control.println(FTXT(" ms"));
    printSaveReminder();
    return 0;
}
#endif // INCLUDE_CAN

// SET <pin> CAL PRESSURE_LINEAR <vmin> <vmax> <pmin> <pmax>
static int set_cal_pressure_linear(uint8_t pin, int argc, const char* const* argv,
                                   int argStart) {
    if (argc < argStart + 4) {
        msg.control.println(FTXT("ERROR: PRESSURE_LINEAR requires 4 parameters"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL PRESSURE_LINEAR <vmin> <vmax> <pmin> <pmax>"));
        msg.control.println(FTXT("  Example: SET A1 CAL PRESSURE_LINEAR 0.5 4.5 0.0 7.0"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    float v[4];
    if (!readNumbers(&argv[argStart], 4, v)) return 1;
    const float vmin = v[0], vmax = v[1], pmin = v[2], pmax = v[3];

    CalApplyStatus st = applyCalLinear(input, vmin, vmax, pmin, pmax);
    switch (st) {
        case CAL_APPLY_OK:
            break;
        case CAL_APPLY_ERR_VOLTAGE_ORDER:
            msg.control.println(FTXT("ERROR: vmin must be less than vmax"));
            return 1;
        case CAL_APPLY_ERR_VOLTAGE_RANGE:
            msg.control.print(FTXT("ERROR: Voltage range must be 0.0-"));
            msg.control.print(calLinearMaxSensorVolts(input));
            msg.control.println(FTXT("V at the sensor on this input"));
            msg.control.println(FTXT("  (behind a divider, SET <pin> DIVIDER first)"));
            return 1;
        case CAL_APPLY_ERR_OUTPUT_ORDER:
            msg.control.println(FTXT("ERROR: pmin must be less than pmax"));
            return 1;
        default:
            msg.control.println(FTXT("ERROR: invalid linear calibration"));
            return 1;
    }

    msg.control.print(FTXT("Pressure Linear calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  Voltage Range: "));
    msg.control.print(vmin, 2);
    msg.control.print(FTXT("-"));
    msg.control.print(vmax, 2);
    msg.control.println(FTXT(" V"));
    msg.control.print(FTXT("  Pressure Range: "));
    msg.control.print(pmin, 2);
    msg.control.print(FTXT("-"));
    msg.control.print(pmax, 2);
    msg.control.println(FTXT(" bar"));
    printSaveReminder();
    return 0;
}

// SET <pin> CAL BIAS <resistor>
// Generic bias resistor — works with Steinhart-Hart, Lookup, Beta, Pressure Polynomial
static int set_cal_bias(uint8_t pin, int argc, const char* const* argv,
                        int argStart) {
    if (argc < argStart + 1) {
        msg.control.println(FTXT("ERROR: BIAS requires a resistor value"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    float bias;
    if (!readNumbers(&argv[argStart], 1, &bias)) return 1;

    CalApplyStatus st = applyCalBias(input, bias);
    switch (st) {
        case CAL_APPLY_OK:
            break;
        case CAL_APPLY_ERR_BIAS_TYPE:
            msg.control.print(FTXT("ERROR: Calibration type "));
            msg.control.print(input->calibrationType);
            msg.control.println(FTXT(" does not use bias resistor"));
            msg.control.println(FTXT("  BIAS works with: Steinhart-Hart, Beta, Table, Pressure Polynomial"));
            return 1;
        default:
            // 10Ω to 10MΩ covers all practical thermistor / pressure sensor bias resistors.
            msg.control.print(FTXT("ERROR: Bias resistor ("));
            msg.control.print(bias, 1);
            msg.control.println(FTXT("Ω) must be between 10Ω and 10MΩ"));
            return 1;
    }

    msg.control.print(FTXT("Bias resistor set for pin "));
    msg.control.print(argv[1]);
    msg.control.print(FTXT(": "));
    msg.control.print(bias, 1);
    msg.control.println(FTXT(" Ω"));
    printSaveReminder();
    return 0;
}

// SET <pin> CAL STEINHART <bias_r> <a> <b> <c>
static int set_cal_steinhart(uint8_t pin, int argc, const char* const* argv,
                             int argStart) {
    if (argc < argStart + 4) {
        msg.control.println(FTXT("ERROR: STEINHART requires 4 parameters"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL STEINHART <bias_r> <a> <b> <c>"));
        msg.control.println(FTXT("  Example: SET A0 CAL STEINHART 10000 0.001129 0.0002341 0.00000008775"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    float v[4];
    if (!readNumbers(&argv[argStart], 4, v)) return 1;
    const float bias_r = v[0], a = v[1], b = v[2], c = v[3];

    if (a == 0 || b == 0 || c == 0) {
        msg.control.println(FTXT("WARNING: Zero coefficient detected - may indicate error"));
    }

    if (applyCalSteinhart(input, bias_r, a, b, c) != CAL_APPLY_OK) {
        msg.control.println(FTXT("ERROR: bias_r must be > 0"));
        return 1;
    }

    msg.control.print(FTXT("Steinhart-Hart calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  Bias Resistor: "));
    msg.control.print(bias_r, 1);
    msg.control.println(FTXT(" Ω"));
    msg.control.print(FTXT("  A: "));
    msg.control.println(a, 10);
    msg.control.print(FTXT("  B: "));
    msg.control.println(b, 10);
    msg.control.print(FTXT("  C: "));
    msg.control.println(c, 10);
    printSaveReminder();
    return 0;
}

// SET <pin> CAL BETA <bias_r> <beta> <r0> <t0>
static int set_cal_beta(uint8_t pin, int argc, const char* const* argv,
                        int argStart) {
    if (argc < argStart + 4) {
        msg.control.println(FTXT("ERROR: BETA requires 4 parameters"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL BETA <bias_r> <beta> <r0> <t0>"));
        msg.control.println(FTXT("  Example: SET A0 CAL BETA 10000 3950 10000 25"));
        msg.control.println(FTXT("  Where: bias_r=bias resistor (Ω), beta=β coefficient (K),"));
        msg.control.println(FTXT("         r0=ref resistance (Ω), t0=ref temp (°C, typically 25)"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    float v[4];
    if (!readNumbers(&argv[argStart], 4, v)) return 1;
    const float bias_r = v[0], beta = v[1], r0 = v[2], t0 = v[3];

    if (beta < 1000 || beta > 10000) {
        msg.control.println(FTXT("WARNING: Beta typically 2000-6000K. Value may be incorrect."));
    }
    if (t0 < -40 || t0 > 150) {
        msg.control.println(FTXT("WARNING: t0 typically 25°C. Value may be incorrect."));
    }

    CalApplyStatus st = applyCalBeta(input, bias_r, beta, r0, t0);
    if (st == CAL_APPLY_ERR_BIAS_POSITIVE) {
        msg.control.println(FTXT("ERROR: bias_r must be > 0"));
        return 1;
    }
    if (st != CAL_APPLY_OK) {
        msg.control.println(FTXT("ERROR: r0 must be > 0"));
        return 1;
    }

    msg.control.print(FTXT("Beta calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  Bias Resistor: "));
    msg.control.print(bias_r, 1);
    msg.control.println(FTXT(" Ω"));
    msg.control.print(FTXT("  Beta: "));
    msg.control.print(beta, 1);
    msg.control.println(FTXT(" K"));
    msg.control.print(FTXT("  R0: "));
    msg.control.print(r0, 1);
    msg.control.println(FTXT(" Ω"));
    msg.control.print(FTXT("  T0: "));
    msg.control.print(t0, 1);
    msg.control.println(FTXT(" °C"));
    printSaveReminder();
    return 0;
}

// SET <pin> CAL PRESSURE_POLY <bias_r> <a> <b> <c>
static int set_cal_pressure_poly(uint8_t pin, int argc, const char* const* argv,
                                 int argStart) {
    if (argc < argStart + 4) {
        msg.control.println(FTXT("ERROR: PRESSURE_POLY requires 4 parameters"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL PRESSURE_POLY <bias_r> <a> <b> <c>"));
        msg.control.println(FTXT("  Example: SET A1 CAL PRESSURE_POLY 184 -6.75e-4 2.54e-6 1.87e-9"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    float v[4];
    if (!readNumbers(&argv[argStart], 4, v)) return 1;
    const float bias_r = v[0], a = v[1], b = v[2], c = v[3];

    if (applyCalPressurePoly(input, bias_r, a, b, c) != CAL_APPLY_OK) {
        msg.control.println(FTXT("ERROR: bias_r must be > 0"));
        return 1;
    }

    msg.control.print(FTXT("Pressure Polynomial calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  Bias Resistor: "));
    msg.control.print(bias_r, 1);
    msg.control.println(FTXT(" Ω"));
    msg.control.print(FTXT("  A: "));
    msg.control.println(a, 10);
    msg.control.print(FTXT("  B: "));
    msg.control.println(b, 10);
    msg.control.print(FTXT("  C: "));
    msg.control.println(c, 10);
    printSaveReminder();
    return 0;
}

// SET <pin> CAL VOLTAGE_DIVIDER <r1> <r2> [<correction> [<offset>]]
// Battery / voltage-divider inputs (#478): until now only reachable through a
// JSON import, so a Mega (no JSON) was stuck on the preset 100k/6.8k.
static FLASHMEM int set_cal_voltage_divider(uint8_t pin, int argc, const char* const* argv,
                                            int argStart) {
    if (argc < argStart + 2 || argc > argStart + 4) {
        msg.control.println(FTXT("ERROR: VOLTAGE_DIVIDER requires <r1> <r2> [<correction> [<offset>]]"));
        msg.control.println(FTXT("  Example: SET A9 CAL VOLTAGE_DIVIDER 100000 6800 1.02"));
        return 1;
    }

    Input* input = getInputByPin(pin);
    if (!input || !input->flags.isEnabled) {
        msg.control.println(FTXT("ERROR: Input not configured"));
        return 1;
    }

    float v[4] = {0.0f, 0.0f, 1.0f, 0.0f};
    const int given = argc - argStart;
    if (!readNumbers(&argv[argStart], given > 4 ? 4 : (uint8_t)given, v)) return 1;
    const float r1 = v[0], r2 = v[1], correction = v[2], offset = v[3];

    switch (applyCalVoltageDivider(input, r1, r2, correction, offset)) {
        case CAL_APPLY_OK:
            break;
        case CAL_APPLY_ERR_DIVIDER_R:
            msg.control.println(FTXT("ERROR: r1 must be 0-10M and r2 above 0 up to 10M (ohms)"));
            return 1;
        case CAL_APPLY_ERR_DIVIDER_SCALE:
            msg.control.println(FTXT("ERROR: correction must be 0.1-10 and offset -10 to 10 V"));
            return 1;
        default:
            msg.control.println(FTXT("ERROR: invalid voltage divider calibration"));
            return 1;
    }

    msg.control.print(FTXT("Voltage divider calibration set for pin "));
    msg.control.println(argv[1]);
    msg.control.print(FTXT("  R1: "));
    msg.control.print(r1, 1);
    msg.control.print(FTXT(" Ω  R2: "));
    msg.control.print(r2, 1);
    msg.control.println(FTXT(" Ω"));
    msg.control.print(FTXT("  Correction: "));
    msg.control.print(correction, 3);
    msg.control.print(FTXT("  Offset: "));
    msg.control.print(offset, 3);
    msg.control.println(FTXT(" V"));
    printSaveReminder();
    return 0;
}

//=============================================================================
// CAL profiles — sub-table reached via SET <pin> CAL <profile> ...
//=============================================================================

static const char PSTR_CAL_STEINHART[]       PROGMEM = "STEINHART";
static const char PSTR_CAL_BETA[]            PROGMEM = "BETA";
static const char PSTR_CAL_PRESSURE_LINEAR[] PROGMEM = "PRESSURE_LINEAR";
static const char PSTR_CAL_PRESSURE_POLY[]   PROGMEM = "PRESSURE_POLY";
static const char PSTR_CAL_RPM[]             PROGMEM = "RPM";
static const char PSTR_CAL_COIL[]            PROGMEM = "COIL";
static const char PSTR_CAL_SPEED[]           PROGMEM = "SPEED";
static const char PSTR_CAL_VOLTAGE_DIVIDER[] PROGMEM = "VOLTAGE_DIVIDER";
static const char PSTR_CAL_BIAS[]            PROGMEM = "BIAS";
static const char PSTR_CAL_PRESET[]          PROGMEM = "PRESET";

static const char PSTR_HELP_CAL_STEINHART[] PROGMEM =
    "  SET <pin> CAL STEINHART <bias> <a> <b> <c>      Steinhart-Hart thermistor";
static const char PSTR_HELP_CAL_BETA[] PROGMEM =
    "  SET <pin> CAL BETA <bias> <beta> <r0> <t0>      Beta-equation thermistor";
static const char PSTR_HELP_CAL_PRESSURE_LINEAR[] PROGMEM =
    "  SET <pin> CAL PRESSURE_LINEAR <vmin> <vmax> <pmin> <pmax>";
static const char PSTR_HELP_CAL_PRESSURE_POLY[] PROGMEM =
    "  SET <pin> CAL PRESSURE_POLY <bias> <a> <b> <c>  VDO polynomial pressure";
static const char PSTR_HELP_CAL_RPM[] PROGMEM =
    "  SET <pin> CAL RPM <poles> <ratio> [<mult>] <timeout> <min> <max>";
static const char PSTR_HELP_CAL_COIL[] PROGMEM =
    "  SET <pin> CAL COIL <sparks> [<timeout> <min> <max>]  sparks per 2 turns = cylinders";
static const char PSTR_HELP_CAL_SPEED[] PROGMEM =
    "  SET <pin> CAL SPEED <ppr> <tire_circ> <ratio> [<mult>] <timeout> <max>";
static const char PSTR_HELP_CAL_VOLTAGE_DIVIDER[] PROGMEM =
    "  SET <pin> CAL VOLTAGE_DIVIDER <r1> <r2> [<corr> [<offset>]]";
static const char PSTR_HELP_CAL_BIAS[] PROGMEM =
    "  SET <pin> CAL BIAS <resistor>                   Bias resistor (Ω)";
static const char PSTR_HELP_CAL_PRESET[] PROGMEM =
    "  SET <pin> CAL PRESET                            Clear custom, restore preset";

static const CalProfile CAL_PROFILES[] PROGMEM = {
    { PSTR_CAL_STEINHART,       set_cal_steinhart,       PSTR_HELP_CAL_STEINHART, CAL_THERMISTOR_STEINHART },
    { PSTR_CAL_BETA,            set_cal_beta,            PSTR_HELP_CAL_BETA, CAL_THERMISTOR_BETA },
    { PSTR_CAL_PRESSURE_LINEAR, set_cal_pressure_linear, PSTR_HELP_CAL_PRESSURE_LINEAR, CAL_LINEAR },
    { PSTR_CAL_PRESSURE_POLY,   set_cal_pressure_poly,   PSTR_HELP_CAL_PRESSURE_POLY, CAL_PRESSURE_POLYNOMIAL },
    { PSTR_CAL_RPM,             set_cal_rpm,             PSTR_HELP_CAL_RPM, CAL_RPM },
    { PSTR_CAL_COIL,            set_cal_coil,            PSTR_HELP_CAL_COIL, CAL_COIL },
    { PSTR_CAL_SPEED,           set_cal_speed,           PSTR_HELP_CAL_SPEED, CAL_SPEED },
    { PSTR_CAL_VOLTAGE_DIVIDER, set_cal_voltage_divider, PSTR_HELP_CAL_VOLTAGE_DIVIDER, CAL_VOLTAGE_DIVIDER },
    { PSTR_CAL_BIAS,            set_cal_bias,            PSTR_HELP_CAL_BIAS, CAL_NONE },
    { PSTR_CAL_PRESET,          set_cal_preset,          PSTR_HELP_CAL_PRESET, CAL_NONE },
};
static const uint8_t NUM_CAL_PROFILES = sizeof(CAL_PROFILES) / sizeof(CalProfile);

// SET <pin> CAL <profile> [<args>]
// Top-level dispatcher into CAL_PROFILES. Reads token at argv[3], calls the
// matched leaf with argStart=4 so the leaf's args land at argv[4..].
static int set_cal(uint8_t pin, int argc, const char* const* argv) {
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: CAL requires a profile keyword"));
        msg.control.println(FTXT("  Usage: SET <pin> CAL <profile> [<args>]"));
        msg.control.println(FTXT("  Profiles: STEINHART, BETA, PRESSURE_LINEAR, PRESSURE_POLY,"));
        msg.control.println(FTXT("            RPM, COIL, SPEED, VOLTAGE_DIVIDER, BIAS, PRESET"));
        return 1;
    }
    const char* profile = argv[3];
    for (uint8_t i = 0; i < NUM_CAL_PROFILES; i++) {
        const char* token = (const char*)pgm_read_ptr(&CAL_PROFILES[i].token);
        if (streq_P(profile, token)) {
            // #460: a typed profile must be what this input's sensor reads. The
            // core refuses it too (calibration_apply); this gives the CLI one
            // message for every profile instead of eight.
            const uint8_t want = pgm_read_byte(&CAL_PROFILES[i].type);
            Input* input = getInputByPin(pin);
            if (want != CAL_NONE && input != nullptr && !inputAcceptsCalibration(input, (CalibrationType)want)) {
                msg.control.print(FTXT("ERROR: "));
                msg.control.print(profile);
                msg.control.print(FTXT(" calibration doesn't apply to "));
                const SensorInfo* flash = getSensorByIndex(input->sensorIndex);
                if (flash != nullptr) {
                    SensorInfo info;
                    loadSensorInfo(flash, &info);
                    msg.control.println(info.name);
                } else {
                    msg.control.println(FTXT("this input's sensor"));
                }
                msg.control.println(FTXT("  Each sensor reads one calibration type; change the sensor instead"));
                return 1;
            }
            CalProfileHandler h = (CalProfileHandler)pgm_read_ptr(&CAL_PROFILES[i].handler);
            return h(pin, argc, argv, 4);
        }
    }
    msg.control.print(FTXT("ERROR: Unknown CAL profile '"));
    msg.control.print(profile);
    msg.control.println(FTXT("'"));
    msg.control.println(FTXT("  Type 'HELP SET' to see CAL profiles"));
    return 1;
}

// SET field tokens — PROGMEM string literals so the dispatch table itself
// can live in flash on AVR (saves ~70 bytes RAM on mega2560).
static const char PSTR_SET_APPLICATION[]     PROGMEM = "APPLICATION";
static const char PSTR_SET_SENSOR[]          PROGMEM = "SENSOR";
static const char PSTR_SET_NAME[]            PROGMEM = "NAME";
static const char PSTR_SET_ABBR[]            PROGMEM = "ABBR";
static const char PSTR_SET_INPUT[]           PROGMEM = "INPUT";
static const char PSTR_SET_DISPLAY[]         PROGMEM = "DISPLAY";
static const char PSTR_SET_UNITS[]           PROGMEM = "UNITS";
static const char PSTR_SET_ALARM[]           PROGMEM = "ALARM";
static const char PSTR_SET_DIVIDER[]         PROGMEM = "DIVIDER";
static const char PSTR_SET_ROUTE[]           PROGMEM = "ROUTE";
static const char PSTR_SET_CAL[]             PROGMEM = "CAL";
static const char PSTR_SET_OBD_PID[]         PROGMEM = "OBD_PID";
static const char PSTR_SET_OBD_LENGTH[]      PROGMEM = "OBD_LENGTH";
#if INCLUDE_CAN
static const char PSTR_SET_CAN_TIMEOUT[]     PROGMEM = "CAN_TIMEOUT";
#endif

// Each help block is printed verbatim by printHelpSet: it bakes in the
// "SET <pin> <field>" prefix and may span multiple lines so leaves with
// sub-forms (ALARM, OUTPUT, CAL) can document every supported shape.
static const char PSTR_HELP_SET_APPLICATION[] PROGMEM =
    "  SET <pin> APPLICATION <app>   Set measurement type (CHT, OIL_PRESSURE, ...)";
static const char PSTR_HELP_SET_SENSOR[] PROGMEM =
    "  SET <pin> SENSOR <sensor>     Set hardware sensor (e.g. MAX6675, VDO_120C)";
static const char PSTR_HELP_SET_NAME[] PROGMEM =
    "  SET <pin> NAME <name>         Set full display label (32 chars)";
static const char PSTR_HELP_SET_ABBR[] PROGMEM =
    "  SET <pin> ABBR <abbr>         Set abbreviated label (8 chars)";
static const char PSTR_HELP_SET_INPUT[] PROGMEM =
    "  SET <pin> INPUT ENABLE|DISABLE  Enable or disable this input";
static const char PSTR_HELP_SET_DISPLAY[] PROGMEM =
    "  SET <pin> DISPLAY ENABLE|DISABLE  Toggle LCD display for this input";
static const char PSTR_HELP_SET_UNITS[] PROGMEM =
    "  SET <pin> UNITS <units>       Override display units";
static const char PSTR_HELP_SET_ALARM[] PROGMEM =
    "  SET <pin> ALARM <min> <max>   Set the input's alarm band (rules-engine Rule)\n"
    "  SET <pin> ALARM MIN|MAX <v>   One-sided floor/ceiling alarm\n"
    "  SET <pin> ALARM WARN <lo|NONE|AUTO> [<hi|NONE|AUTO>]  Set the approach-warning edge(s)\n"
    "  SET <pin> ALARM DISABLE       Remove the input's alarm Rule\n"
    "  (INFO/WARNING-severity alarms: RULE ADD <pin> ABOVE|BELOW ... ; status: RULE LIST)";
static const char PSTR_HELP_SET_DIVIDER[] PROGMEM =
    "  SET <pin> DIVIDER <ratio>     Set voltage divider ratio (0-1)";
static const char PSTR_HELP_SET_ROUTE[] PROGMEM =
    "  SET <pin> ROUTE <id> ENABLE|DISABLE  send this input to output <id> or not (OUTPUT LIST)\n"
    "  SET <pin> ROUTE ALL ENABLE|DISABLE";
// SET <pin> CAL — the help block lists every profile so HELP SET stays a
// single source of truth. PROGMEM-resident multi-line string built from the
// per-profile help fields would require runtime concat; since the profile
// list is stable, it's cheaper and clearer to enumerate here. printHelpSet
// also walks CAL_PROFILES below so this stays in sync.
static const char PSTR_HELP_SET_CAL[] PROGMEM =
    "  SET <pin> CAL <profile> [<args>]  Custom calibration (see profiles below)";
static const char PSTR_HELP_SET_OBD_PID[] PROGMEM =
    "  SET <pin> OBD_PID <0xNN>      OBD-II Mode 01 PID this input reports as (0x00 = none)";
static const char PSTR_HELP_SET_OBD_LENGTH[] PROGMEM =
    "  SET <pin> OBD_LENGTH <1-5>    OBD-II response data length in bytes";
#if INCLUDE_CAN
static const char PSTR_HELP_SET_CAN_TIMEOUT[] PROGMEM =
    "  SET <pin> CAN_TIMEOUT <ms>    CAN-imported sensor timeout (100-30000)";
#endif

// SET field dispatch table — PROGMEM-resident on AVR; access via pgm_read_ptr.
static const SetField SET_FIELDS[] PROGMEM = {
    { PSTR_SET_APPLICATION,     set_application,     PSTR_HELP_SET_APPLICATION     },
    { PSTR_SET_SENSOR,          set_sensor,          PSTR_HELP_SET_SENSOR          },
    { PSTR_SET_NAME,            set_name,            PSTR_HELP_SET_NAME            },
    { PSTR_SET_ABBR,            set_abbr,            PSTR_HELP_SET_ABBR            },
    { PSTR_SET_INPUT,           set_input,           PSTR_HELP_SET_INPUT           },
    { PSTR_SET_DISPLAY,         set_display,         PSTR_HELP_SET_DISPLAY         },
    { PSTR_SET_UNITS,           set_units,           PSTR_HELP_SET_UNITS           },
    { PSTR_SET_ALARM,           set_alarm,           PSTR_HELP_SET_ALARM           },
    { PSTR_SET_DIVIDER,         set_divider,         PSTR_HELP_SET_DIVIDER         },
    { PSTR_SET_ROUTE,           set_route,           PSTR_HELP_SET_ROUTE           },
    { PSTR_SET_CAL,             set_cal,             PSTR_HELP_SET_CAL             },
    { PSTR_SET_OBD_PID,         set_obd_pid,         PSTR_HELP_SET_OBD_PID         },
    { PSTR_SET_OBD_LENGTH,      set_obd_length,      PSTR_HELP_SET_OBD_LENGTH      },
#if INCLUDE_CAN
    { PSTR_SET_CAN_TIMEOUT,     set_can_timeout,     PSTR_HELP_SET_CAN_TIMEOUT     },
#endif
};
static const uint8_t NUM_SET_FIELDS = sizeof(SET_FIELDS) / sizeof(SetField);

void printHelpSet() {
    msg.control.println();
    msg.control.println(FTXT("=== SET Commands ==="));
    msg.control.println(FTXT("Configure input pins (application, sensor, names, units, alarms, calibration)"));
    msg.control.println();
    msg.control.println(FTXT("  SET <pin> <app> <sensor>      Combined config (e.g. SET 6 CHT MAX6675)"));
    // Each entry's help string is printed verbatim — bakes in the "SET <pin>
    // <field>" prefix and may span multiple lines for sub-form leaves.
    for (uint8_t i = 0; i < NUM_SET_FIELDS; i++) {
        const char* help = (const char*)pgm_read_ptr(&SET_FIELDS[i].help);
        if (!help) continue;
        msg.control.println((const __FlashStringHelper*)help);
    }
    // Enumerate the CAL sub-table so HELP SET shows every calibration profile
    // without forcing the user into a separate HELP step.
    msg.control.println(FTXT("CAL profiles:"));
    for (uint8_t i = 0; i < NUM_CAL_PROFILES; i++) {
        const char* help = (const char*)pgm_read_ptr(&CAL_PROFILES[i].help);
        if (!help) continue;
        msg.control.println((const __FlashStringHelper*)help);
    }
    msg.control.println();
}

#if INCLUDE_CAN
// SET CAN messages (#535). Named PROGMEM arrays, not F(): F() is a bare cast
// on Teensy 4, so its literals sit in RAM1.
static const char PSTR_SET_CAN_USAGE[] PROGMEM =
    "ERROR: Usage: SET CAN <pid> [ecu] [SENSOR <n>]\n"
    "  ecu is the ECU's response ID, 0x7E8-0x7EF (default 0x7E8)\n"
    "  n picks a value of a multi-sensor PID, e.g. SET CAN 0x78 SENSOR 2";
static const char PSTR_SET_CAN_NO_TABLE[] PROGMEM =
    " is not in the PID table, so its sensors are unknown\n"
    "  Set dataOffset through a JSON import instead";
static const char PSTR_SET_CAN_ONE_VALUE[] PROGMEM = " has one value: leave out SENSOR";
static const char PSTR_SET_CAN_HAS_SENSORS[] PROGMEM = " has sensors 1-";
static const char PSTR_SET_CAN_HINT[] PROGMEM = "  This PID has sensors 1-";
static const char PSTR_SET_CAN_HINT_END[] PROGMEM = ": add SENSOR <n> for another";

#endif

int cmd_set(int argc, const char* const* argv) {
    // SET <pin> <field> <value>
    // Also supports combined syntax: SET <pin> <application> <sensor>

    if (argc < 3) {
        msg.control.println(FTXT("ERROR: Invalid SET syntax"));
        msg.control.println(FTXT("  Usage: SET <pin> <field> <value>"));
        msg.control.println(FTXT("  Example: SET A0 APPLICATION CHT"));
        msg.control.println(FTXT("  Or combined: SET 7 EGT MAX31855"));
        return 1;
    }

    // Parse pin (allocates virtual slot for "CAN" / "I2C" — must only happen once)
    bool pinValid = false;
    uint8_t pin = parsePin(argv[1], &pinValid);
    if (!pinValid) return 1;

    const char* field = argv[2];

    // Try combined syntax: SET <pin> <application> <sensor>
    // Example: SET 6 CHT MAX6675
    if (argc == 4) {
        uint8_t appIndex = getApplicationIndexByName(field);
        uint8_t sensorIndex = getSensorIndexByName(argv[3]);

        // If both lookups succeed, treat as combined command
        if (appIndex != 0 && sensorIndex != 0) {
            // A CAN:n pin takes neither (#640)
            if (isCanPin(pin)) {
                printCanPinRefusal();
                return 1;
            }
            // Check sensor/application measurement type compatibility. This is
            // a courtesy message only -- the real gate is inside
            // setInputApplication()/setInputSensor() below (#383), which is
            // what also covers the two-step `SET <pin> APPLICATION ...` then
            // `SET <pin> SENSOR ...` form and JSON import. Route through the
            // same predicate so this message can never disagree with the
            // enforcement point.
            if (!sensorMatchesApplication(sensorIndex, appIndex)) {
                const SensorInfo* sensorInfo = getSensorByIndex(sensorIndex);
                const ApplicationPreset* appPreset = getApplicationByIndex(appIndex);
                MeasurementType sensorMeasType = sensorInfo
                    ? (MeasurementType)pgm_read_byte(&sensorInfo->measurementType)
                    : MEASURE_TEMPERATURE;
                MeasurementType appMeasType = appPreset
                    ? (MeasurementType)pgm_read_byte(&appPreset->expectedMeasurementType)
                    : MEASURE_TEMPERATURE;

                msg.control.print(FTXT("ERROR: Sensor/application type mismatch - "));
                msg.control.print(argv[3]);
                msg.control.print(FTXT(" measures "));
                msg.control.print(measurementTypeName(sensorMeasType));
                msg.control.print(FTXT(" but "));
                msg.control.print(field);
                msg.control.print(FTXT(" expects "));
                msg.control.print(measurementTypeName(appMeasType));
                msg.control.println();
                return 1;
            }

#if INCLUDE_RULES_ENGINE
            const Input* prev = getInputByPin(pin);
            const uint8_t oldApp = prev ? prev->applicationIndex : 0;
#endif
            // The application with this sensor, in one all-or-nothing step: the
            // preset's default sensor never goes in first, so one that can't
            // read this pin (an analog sender on a pin with no ADC, #740)
            // doesn't refuse a sensor that can.
            if (setInputApplication(pin, appIndex, sensorIndex)) {
                msg.control.print(FTXT("Input "));
                msg.control.print(argv[1]);
                msg.control.print(FTXT(" configured as "));
                msg.control.print(field);
                msg.control.print(FTXT(" with "));
                msg.control.println(argv[3]);
                printSaveReminder();
#if INCLUDE_RULES_ENGINE
                // Same seeding as SET <pin> APPLICATION (#487): this form used
                // to leave the input with no default alarm.
                seedRulesForApplication(pin, appIndex, oldApp);
#endif
                return 0;
            }
            return 1;
        }
    }

    // SET CAN <pid> [ecu] [SENSOR <n>]  -  Import CAN sensor by PID (ecu:
    // response ID, default 0x7E8; n: which value of a multi-sensor PID, #535)
    // Example: SET CAN 0x0C  (imports Engine RPM from OBD-II)
    //          SET CAN 0x78 SENSOR 3  (EGT bank 1 sensor 3)
    // This automatically assigns the next available CAN virtual pin (CAN:0, CAN:1, etc.)
#if INCLUDE_CAN
    // Bare "CAN" (no :N suffix) is *only* valid as the import prelude — there's
    // no other operation that takes a freshly-allocated virtual pin and a
    // non-PID arg. So if argv[2] isn't a PID literal, this is a typo and we
    // error here rather than falling through to field dispatch (which would
    // run set_application/set_sensor/etc. against the freshly-allocated CAN
    // pin and produce a different phantom — the original issue, but with a
    // different shape).
    //
    // Use SET CAN:N <field> ... to configure an existing CAN sensor.
    uint16_t pidVal = 0;
    if (streq_P(argv[1], PSTR("CAN")) && argc >= 3 && !parsePidLiteral(argv[2], &pidVal)) {
        msg.control.println(FTXT("ERROR: 'SET CAN <pid>' requires a numeric or 0xNN hex PID"));
        msg.control.println(FTXT("  Use 'SET CAN:N <field> ...' to configure an existing CAN sensor"));
        return 1;
    }
    if (streq_P(argv[1], PSTR("CAN")) && argc >= 3) {
        if (pidVal > 0xFF) {
            msg.control.println(FTXT("ERROR: PID must be between 0x00 and 0xFF"));
            return 1;
        }
        const uint8_t pid = (uint8_t)pidVal;

        // Optional ECU response ID (#511): SCAN PIDS lists each ECU's PIDs,
        // and one only a second ECU (0x7E9 transmission, ...) answers must be
        // requested from and read on that ECU's ID. Default: engine, 0x7E8.
        uint16_t ecuId = 0x7E8;
        uint8_t sensor = 1;
        bool sensorGiven = false;
        {
            int a = 3;
            bool ok = true;
            if (argc > a && !streq_P(argv[a], PSTR("SENSOR"))) {
                char* end = nullptr;
                unsigned long id = strtoul(argv[a], &end, 0);
                ok = end != argv[a] && *end == '\0' && id >= 0x7E8 && id <= 0x7EF;
                ecuId = (uint16_t)id;
                a++;
            }
            if (ok && argc > a) {
                // Multi-sensor PIDs (0x78 EGT 1-4, ...), #535
                ok = argc == a + 2 && streq_P(argv[a], PSTR("SENSOR"));
                if (ok) {
                    char* end = nullptr;
                    unsigned long n = strtoul(argv[a + 1], &end, 10);
                    ok = end != argv[a + 1] && *end == '\0' && n >= 1 && n <= 9;
                    sensor = (uint8_t)n;
                    sensorGiven = true;
                }
            }
            if (!ok) {
                msg.control.println((const __FlashStringHelper*)PSTR_SET_CAN_USAGE);
                return 1;
            }
        }

        // pin was already allocated by parsePin("CAN") at the top of cmd_set
        uint8_t virtualPin = pin;

        // Lookup standard PID info. The table is PROGMEM: copy the row to RAM
        // (reading its fields through the flash pointer returned garbage on
        // AVR, #496). Its name/abbr/units pointers stay PROGMEM addresses.
        const StandardPIDInfo* pidRow = lookupStandardPID(pid);
        StandardPIDInfo pidBuf;
        if (pidRow) memcpy_P(&pidBuf, pidRow, sizeof(pidBuf));
        const StandardPIDInfo* pidInfo = pidRow ? &pidBuf : nullptr;

        // Sensor 2+ of a multi-sensor PID: same decode, another position and
        // name. Checked before the slot is created, so a refusal leaves nothing.
        const uint8_t sensors = pidInfo ? standardPIDSensorCount(pid) : 0;
        if (pidInfo && sensor > 1 && sensor <= sensors) {
            // Sensor n's position and name in place of sensor 1's
            StandardPIDSensor sensorBuf;
            memcpy_P(&sensorBuf, lookupStandardPIDSensor(pid, sensor), sizeof(sensorBuf));
            pidBuf.data_offset = sensorBuf.data_offset;
            pidBuf.name = sensorBuf.name;
            pidBuf.abbr = sensorBuf.abbr;
            pidBuf.support_bit = sensorBuf.support_bit;
        } else if (sensor > 1) {
            msg.control.print(FTXT("ERROR: PID "));
            printPidHex(pid);
            if (!pidInfo) {
                msg.control.println((const __FlashStringHelper*)PSTR_SET_CAN_NO_TABLE);
            } else if (sensors == 1) {
                msg.control.println((const __FlashStringHelper*)PSTR_SET_CAN_ONE_VALUE);
            } else {
                msg.control.print((const __FlashStringHelper*)PSTR_SET_CAN_HAS_SENSORS);
                msg.control.println(sensors);
            }
            return 1;
        }

        // Configure as CAN_IMPORT sensor
        uint8_t canSensorIndex = getSensorIndexByName("CAN_IMPORT");
        if (canSensorIndex == 0) {
            msg.control.println(FTXT("ERROR: CAN_IMPORT sensor not found in library"));
            return 1;
        }

        // Slot + sensor + the defaults every new input gets (outputs, display):
        // allocateInputSlot() alone left routeMask 0, so a SET CAN input
        // reached no output and never displayed (#501)
        Input* input = createCanImportInput(virtualPin);
        if (!input) {
            msg.control.println(FTXT("ERROR: Failed to create CAN input"));
            return 1;
        }

        // Configure CAN calibration
        if (pidInfo) {
            // Use standard PID info for automatic configuration
            input->customCalibration.can.source_can_id = ecuId;
            input->customCalibration.can.source_pid = pid;
            // A multi-sensor PID (0x66, 0x67) leads with a sensor-support byte
            input->customCalibration.can.data_offset = pidInfo->data_offset;
            input->customCalibration.can.data_length = pidInfo->data_length;
            input->customCalibration.can.is_big_endian = true;
            // The table is in each PID's J1979 unit (kPa, min); the input
            // stores its base unit (bar, s) and displays in the row's unit,
            // both through the units registry (#496, #509)
            float scale = pidInfo->scale_factor, off = pidInfo->offset;
            uint8_t u = defaultUnitsForMeasurement(pidInfo->measurementType);
            standardPidToBase(*pidInfo, scale, off, u);   // test_standard_pids: never false
            // Display units only (the conversion above is to base units):
            // a new CAN input starts in SYSTEM UNITS like any other
            u = preferredUnitsFor(pidInfo->measurementType, u);
            input->customCalibration.can.scale_factor = scale;
            input->customCalibration.can.offset = off;
            input->customCalibration.can.timeout_ms = CAN_DEFAULT_TIMEOUT_MS;
            input->flags.useCustomCalibration = true;

            // Measurement type and units from the standard PID table (#496):
            // the CAN_IMPORT preset left every PID labelled CELSIUS.
            input->measurementType = pidInfo->measurementType;
            input->unitsIndex = u;
            // The PID's application (#636), so layouts that pick inputs by
            // application (PREOBD) carry it. Set directly, not through
            // setInputApplication(): that would swap in the preset's sensor,
            // OBD PID and alarm range. No Rule is seeded: with CAN the user
            // is asked (the app's wizard), or sets one with SET CAN:n ALARM.
            input->applicationIndex = importApplicationForPid(pid);

            // Set display name from standard table
            strncpy_P(input->displayName, pidInfo->name, sizeof(input->displayName) - 1);
            input->displayName[sizeof(input->displayName) - 1] = '\0';
            strncpy_P(input->abbrName, pidInfo->abbr, sizeof(input->abbrName) - 1);
            input->abbrName[sizeof(input->abbrName) - 1] = '\0';

            msg.control.print(FTXT("✓ Imported CAN sensor CAN:"));
            msg.control.print(virtualPin - 0xC0);
            msg.control.print(FTXT(" - PID "));
            printPidHex(pid);
            msg.control.print(FTXT(" ("));
            msg.control.print(input->displayName);
            msg.control.println(FTXT(")"));
            if (sensors > 1 && !sensorGiven) {
                msg.control.print((const __FlashStringHelper*)PSTR_SET_CAN_HINT);
                msg.control.print(sensors);
                msg.control.println((const __FlashStringHelper*)PSTR_SET_CAN_HINT_END);
            }
        } else {
            // Unknown PID - use default calibration
            input->customCalibration.can.source_can_id = ecuId;
            input->customCalibration.can.source_pid = pid;
            input->customCalibration.can.data_offset = 0;
            input->customCalibration.can.data_length = 1;
            input->customCalibration.can.is_big_endian = true;
            input->customCalibration.can.scale_factor = 1.0;
            input->customCalibration.can.offset = 0.0;
            input->customCalibration.can.timeout_ms = CAN_DEFAULT_TIMEOUT_MS;
            input->flags.useCustomCalibration = true;

            sprintf(input->displayName, "CAN PID 0x%02X", pid);
            sprintf(input->abbrName, "C%02X", pid);

            msg.control.print(FTXT("✓ Imported CAN sensor CAN:"));
            msg.control.print(virtualPin - 0xC0);
            msg.control.print(FTXT(" - PID "));
            printPidHex(pid);
            msg.control.println(FTXT(" (unknown PID - using defaults)"));
            msg.control.println(FTXT("  Hint: Use 'SET CAN:0 ...' commands to customize"));
        }

        if (ecuId != 0x7E8) {
            // By hand: HEX prints lowercase on Teensy, and a printf format
            // string would sit in RAM on AVR
            msg.control.print(FTXT("  from ECU 0x7E"));
            uint8_t d = ecuId & 0x0F;
            msg.control.println((char)(d < 10 ? '0' + d : 'A' + d - 10));
        }

        input->flags.isEnabled = true;
        return 0;
    }
#endif // INCLUDE_CAN

    // Field dispatch — try the leaves above. SET_FIELDS lives in PROGMEM on
    // AVR, so read entries via pgm_read_ptr; on Teensy/ESP32 PROGMEM is a no-op
    // and pgm_read_ptr is a plain dereference.
    for (uint8_t i = 0; i < NUM_SET_FIELDS; i++) {
        const char* token = (const char*)pgm_read_ptr(&SET_FIELDS[i].token);
        if (streq_P(field, token)) {
            SetFieldHandler h = (SetFieldHandler)pgm_read_ptr(&SET_FIELDS[i].handler);
            return h(pin, argc, argv);
        }
    }

    // Unknown field
    msg.control.print(FTXT("ERROR: Unknown SET field '"));
    msg.control.print(field);
    msg.control.println(FTXT("'"));
    msg.control.println(FTXT("  Type 'HELP SET' for usage information"));
    return 1;
}

#if INCLUDE_SELFTEST
// Validate every SET_FIELDS entry, then every CAL_PROFILES entry. Reads through
// pgm_read_ptr — the same path the dispatcher takes — so a regression that
// breaks PROGMEM access fails this check immediately.
int selftestSetTable() {
    int failures = 0;
    for (uint8_t i = 0; i < NUM_SET_FIELDS; i++) {
        const char*     tok = (const char*)pgm_read_ptr(&SET_FIELDS[i].token);
        SetFieldHandler h   = (SetFieldHandler)pgm_read_ptr(&SET_FIELDS[i].handler);
        failures += validateDispatchEntry(F("SET"), i, tok, (const void*)h, true);
    }
    for (uint8_t i = 0; i < NUM_CAL_PROFILES; i++) {
        const char*       tok = (const char*)pgm_read_ptr(&CAL_PROFILES[i].token);
        CalProfileHandler h   = (CalProfileHandler)pgm_read_ptr(&CAL_PROFILES[i].handler);
        failures += validateDispatchEntry(F("SET CAL"), i, tok, (const void*)h, true);
    }
    return failures;
}
#endif // INCLUDE_SELFTEST
