/*
 * cmd_action.cpp - ACTION command (control engine: actuators driven by Rules)
 *
 * Manages the persisted Action table (actions[]). Actions are managed by stable
 * id, with an optional operator label (§11.8). v1 implements ACT_RELAY (a generic
 * GPIO actuator, the relay successor); other types are reserved.
 *
 *   ACTION ADD RELAY <target> [FAILSAFE ON|OFF] [INVERT]
 *   ACTION <id> RULE <ruleId|NONE>     membership := exactly that Rule (or none)
 *   ACTION <id> RULE ADD <ruleId>      add a member Rule (OR-driven, #343)
 *   ACTION <id> RULE REMOVE <ruleId>   drop one member Rule
 *   ACTION <id> NAME [text]            set operator label (e.g. "Cooling Fan"); no text = clear
 *   ACTION <id> ON|OFF                 drive by hand: manual latch on an unlinked
 *                                      action, operator override on a rule-driven
 *                                      one (outranks the rule AND the failsafe)
 *   ACTION <id> AUTO                   release an operator override
 *   ACTION LIST | ACTION <id> | ACTION DEL <id>
 */

#include "../config.h"
#include "../rules/rules_types.h"  // defines INCLUDE_RULES_ENGINE before the guard

#if INCLUDE_RULES_ENGINE

#include "command_handlers.h"
#include "command_helpers.h"
#include "../inputs/input_manager.h"
#include "../core/system_mode.h"
#include "../config/system_config.h"
#include "../core/message_api.h"
#include "../buses/pinctrl/pin_registry.h"
#include "../buses/pinctrl/pin_owner.h"
#include "../rules/rules_manager.h"
#include "../buses/pinctrl/board_pins.h"   // boardHasPin
#include "../core/config_generation.h"

// CLI handlers are cold — keep them in flash, not Teensy ITCM (RAM1).
#ifndef FLASHMEM
#define FLASHMEM
#endif

static FLASHMEM const char* actionTypeName(uint8_t t) {
    switch (t) {
        case ACT_RELAY:   return "RELAY";
        case ACT_BEEPER:  return "BEEPER";
        case ACT_LED:     return "LED";
        case ACT_DISPLAY: return "DISPLAY";
        default:          return "?";
    }
}

static FLASHMEM void printActionRow(int i) {
    const Action& a = actions[i];
    msg.control.print(FTXT("  #"));
    msg.control.print(a.id);
    if (a.name[0] != '\0') {
        msg.control.print(FTXT(" \""));
        msg.control.print(a.name);
        msg.control.print('"');
    }
    msg.control.print(FTXT("  "));
    msg.control.print(actionTypeName(a.type));
    msg.control.print(FTXT(" pin"));
    msg.control.print(a.target);
    if (a.behavior & ACT_BEHAVIOR_INVERT) msg.control.print(FTXT(" INV"));
    msg.control.print(FTXT("  src="));
    const uint8_t members = rulesActionRuleCount(i);
    if (members == 0) {
        msg.control.print(FTXT("manual"));
    } else {
        // Every member, comma-separated ("rule#2,#5" reads as the OR it is) — the
        // operator must be able to see at a glance everything that can fire this
        // actuator, not just the first one (#343).
        msg.control.print(FTXT("rule#"));
        for (uint8_t m = 0; m < members; m++) {
            if (m > 0) { msg.control.print(FTXT(",#")); }
            msg.control.print(rulesActionRuleAt(i, m));
        }
        if (members > 1) msg.control.print(FTXT(" (any)"));
        ActionOverride ovr = rulesActionOverride(i);
        if (ovr != ACT_OVR_AUTO) {
            msg.control.print(FTXT(" (OVERRIDE "));
            msg.control.print(ovr == ACT_OVR_FORCE_ON ? F("ON") : F("OFF"));
            // Never let a force held against a dead sensor look ordinary (#329).
            if (rulesActionSourceFaulted(i)) msg.control.print(FTXT(" - source faulted"));
            msg.control.print(')');
        }
    }
    if (a.type == ACT_RELAY) {
        msg.control.print(FTXT("  failsafe="));
        msg.control.print(a.failsafe == ACT_FAILSAFE_ON ? F("ON") : F("OFF"));
    }
    msg.control.print(FTXT("  -> "));
    msg.control.print(rulesActionState(i) ? F("ON") : F("OFF"));
    // ON only because the failsafe holds it, for a dead sensor or one with no
    // trusted reading yet (#669). Without this a fan reads ON for no visible
    // reason through a warmup of up to a minute. Same test as the action
    // frame's failsafe bit (#672).
    if (rulesActionFailsafeHeld(i))
        msg.control.print(FTXT("  FAILSAFE"));
    rulesPrintNotDriven(i);
    msg.control.println();
}

static FLASHMEM void printAllActions() {
    uint8_t n = rulesActionCount();
    msg.control.print(FTXT("Actions ("));
    msg.control.print(n);
    msg.control.print('/');
    msg.control.print(MAX_ACTIONS);
    msg.control.println(FTXT("):"));
    if (n == 0) {
        msg.control.println(FTXT("  (none configured)"));
        return;
    }
    for (int i = 0; i < MAX_ACTIONS; i++) {
        if (actions[i].id != RULES_ID_NONE) printActionRow(i);
    }
}

static FLASHMEM int actionAdd(int argc, const char* const* argv) {
    // ACTION ADD RELAY <target> [FAILSAFE ON|OFF] [INVERT]
    if (argc < 4) {
        msg.control.println(FTXT("ERROR: usage: ACTION ADD RELAY <target> [FAILSAFE ON|OFF] [INVERT]"));
        return 1;
    }
    if (!streq_P(argv[2], PSTR("RELAY"))) {
        msg.control.println(FTXT("ERROR: v1 supports RELAY only (BEEPER/LED/DISPLAY reserved)"));
        return 1;
    }

    bool validPin = false;
    uint8_t target = parsePin(argv[3], &validPin);
    if (!validPin) return 1;   // parsePin() said why
    // A relay needs a real GPIO: parsePin() also accepts virtual pins (I2C, CAN)
    if (!boardHasPin(target)) {
        msg.control.println(FTXT("ERROR: invalid target pin"));
        return 1;
    }

    // Pin-conflict check, routed through the one predicate (#384): it covers
    // the registry (buses, system pins, RGB output, other actions) AND
    // configured inputs (which aren't in the registry — they self-track).
    if (pinsConflict(&target, 1, PIN_RANK_ACTION, "Action output")) {
        return 1;
    }

    uint8_t behavior = 0;
    uint8_t failsafe = ACT_FAILSAFE_OFF;
    for (int i = 4; i < argc; i++) {
        if (streq_P(argv[i], PSTR("FAILSAFE")) && (i + 1) < argc) {
            i++;
            if (streq_P(argv[i], PSTR("ON")))       failsafe = ACT_FAILSAFE_ON;
            else if (streq_P(argv[i], PSTR("OFF")))  failsafe = ACT_FAILSAFE_OFF;
            else { msg.control.println(FTXT("ERROR: FAILSAFE requires ON or OFF")); return 1; }
        } else if (streq_P(argv[i], PSTR("INVERT"))) {
            behavior |= ACT_BEHAVIOR_INVERT;
        } else {
            msg.control.print(FTXT("ERROR: unexpected token: "));
            msg.control.println(argv[i]);
            return 1;
        }
    }

    int slot = rulesActionFreeSlot();
    uint8_t id = rulesActionAllocId();
    if (slot < 0 || id == RULES_ID_NONE) {
        msg.control.print(FTXT("ERROR: action table full ("));
        msg.control.print(MAX_ACTIONS);
        msg.control.println(FTXT(")"));
        return 1;
    }

    Action& a = actions[slot];
    a.id = id;
    a.type = ACT_RELAY;
    a.target = target;
    a.ruleRef = RULES_ID_NONE;   // manual-only until linked
    rulesActionForgetLinks(id);  // ids are reusable — never inherit a dead action's members
    a.behavior = behavior;
    a.failsafe = failsafe;
    memset(a.name, 0, sizeof(a.name));  // unnamed; a reused slot may hold a stale label
    // The "added" line goes first: it is the reply's first "Action #", which
    // the app reads as the new id; the sync may report other slots.
    rulesPrintActionId(id);
    msg.control.println(FTXT(" added (manual). Link with ACTION <id> RULE <ruleId>. SAVE to persist."));
    rulesSyncActionPins(isInConfigMode());   // claim, then configure the pin (§12.5)
    return 0;
}

// Report the membership left behind by a link change, so the operator sees the
// resulting OR set rather than just the record they touched.
static FLASHMEM void printMembership(int slot) {
    const uint8_t n = rulesActionRuleCount(slot);
    msg.control.print(FTXT("  now driven by "));
    if (n == 0) {
        msg.control.println(FTXT("nothing (manual)"));
        return;
    }
    for (uint8_t m = 0; m < n; m++) {
        if (m > 0) msg.control.print(FTXT(" OR "));
        msg.control.print(FTXT("rule#"));
        msg.control.print(rulesActionRuleAt(slot, m));
    }
    msg.control.println();
}

static FLASHMEM int actionLink(uint8_t id, const char* ruleArg) {
    int slot = rulesActionSlot(id);
    if (slot < 0) {
        msg.control.print(FTXT("ERROR: no action #"));
        msg.control.println(id);
        return 1;
    }
    // NB: the drive is released only on the paths that actually change the link
    // (below), never up here. A rejected relink must leave every bit of state
    // untouched — silently dropping a live operator force on a command that
    // errored out is its own hazard, and the override is meant to be sticky
    // until explicitly released (#329).
    if (streq_P(ruleArg, PSTR("NONE"))) {
        const bool wasDriven = rulesActionClearRules(id);
        msg.control.print(FTXT("Action #"));
        msg.control.print(id);
        msg.control.println(FTXT(" unlinked from every rule (manual). SAVE to persist."));
        if (wasDriven) msg.control.println(FTXT("  (released; the action is now OFF until you drive it)"));
        return 0;
    }
    uint8_t ruleId;
    if (!parseRecordId(ruleArg, &ruleId)) return refuseRuleId(ruleArg);
    if (rulesRuleSlot(ruleId) < 0) {
        msg.control.print(FTXT("ERROR: no rule #"));
        msg.control.println(ruleId);
        return 1;
    }
    // A force — or a manual latch armed while this action was still unlinked —
    // applies to what was driving it before, not to the rule it now follows. Left
    // in place, the latch goes dormant and snaps the pin ON the next time the link
    // goes away (#294); releasing both here is what actually closes that (#329).
    // rulesActionSetRule() does that release, and replaces the WHOLE membership:
    // `RULE <id>` means "exactly this one" (use RULE ADD to keep the others).
    const bool hadOthers = rulesActionRuleCount(slot) > 1;
    bool wasDriven = false;
    rulesActionSetRule(id, ruleId, &wasDriven);
    msg.control.print(FTXT("Action #"));
    msg.control.print(id);
    msg.control.print(FTXT(" linked to rule #"));
    msg.control.print(ruleId);
    msg.control.println(FTXT(". SAVE to persist."));
    if (hadOthers) msg.control.println(FTXT("  (other member rules dropped; use RULE ADD to keep them)"));
    // Gate on the RELEASE, not on the override alone: the latch is released too,
    // so an action being held ON by hand drops OFF here — exactly the silent
    // de-energizing #329 added reporting for.
    if (wasDriven) msg.control.println(FTXT("  (previous manual/override state released; the action is now OFF)"));
    return 0;
}

// ACTION <id> RULE ADD|REMOVE <ruleId> — edit ONE membership, leaving the rest.
static FLASHMEM int actionLinkEdit(uint8_t id, bool add, const char* ruleArg) {
    int slot = rulesActionSlot(id);
    if (slot < 0) {
        msg.control.print(FTXT("ERROR: no action #"));
        msg.control.println(id);
        return 1;
    }
    uint8_t ruleId;
    if (!parseRecordId(ruleArg, &ruleId)) return refuseRuleId(ruleArg);
    if (rulesRuleSlot(ruleId) < 0) {
        msg.control.print(FTXT("ERROR: no rule #"));
        msg.control.println(ruleId);
        return 1;
    }
    bool wasDriven = false;
    if (add) {
        if (rulesActionHasRule(slot, ruleId)) {
            msg.control.print(FTXT("Action #"));
            msg.control.print(id);
            msg.control.print(FTXT(" already follows rule #"));
            msg.control.println(ruleId);
            return 0;
        }
        if (!rulesActionAddRule(id, ruleId, &wasDriven)) {
            msg.control.print(FTXT("ERROR: rule-link table full ("));
            msg.control.print(MAX_ACTION_LINKS);
            msg.control.println(FTXT("); remove a membership first"));
            return 1;
        }
        msg.control.print(FTXT("Action #"));
        msg.control.print(id);
        msg.control.print(FTXT(" also follows rule #"));
        msg.control.print(ruleId);
        msg.control.println(FTXT(". SAVE to persist."));
    } else {
        if (!rulesActionRemoveRule(id, ruleId, &wasDriven)) {
            msg.control.print(FTXT("ERROR: action #"));
            msg.control.print(id);
            msg.control.print(FTXT(" does not follow rule #"));
            msg.control.println(ruleId);
            return 1;
        }
        msg.control.print(FTXT("Action #"));
        msg.control.print(id);
        msg.control.print(FTXT(" no longer follows rule #"));
        msg.control.print(ruleId);
        msg.control.println(FTXT(". SAVE to persist."));
    }
    printMembership(slot);
    // Every membership change releases the drive (#294/#329) — but only SAY so
    // when something was actually released, or the common (already-AUTO, no latch)
    // case reports a state change that never happened.
    if (wasDriven) msg.control.println(FTXT("  (action released to AUTO and starts OFF)"));
    return 0;
}

static FLASHMEM int actionManual(uint8_t id, bool on) {
    int slot = rulesActionSlot(id);
    if (slot < 0) {
        msg.control.print(FTXT("ERROR: no action #"));
        msg.control.println(id);
        return 1;
    }
    // On an unlinked action this is the manual latch; on a rule-driven one it is an
    // operator override that outranks both the rule and the failsafe (#329). The
    // override is a DISTINCT field from the manual latch, which is what keeps the
    // #294 bug class away: unlinking later leaves AUTO, not a stale armed latch.
    const uint8_t members = rulesActionRuleCount(slot);
    const bool ruleDriven = (members > 0);
    if (!rulesActionCommand(id, on)) {
        // §12.5: its pin is held by something else (SYSTEM PINS says what)
        msg.control.println(FTXT("ERROR: not driven"));
        return 1;
    }
    msg.control.print(FTXT("Action #"));
    msg.control.print(id);
    if (ruleDriven) {
        msg.control.print(FTXT(" OVERRIDE "));
        msg.control.print(on ? F("ON") : F("OFF"));
        msg.control.print(members > 1 ? F(" (rules held; release with ACTION <id> AUTO)")
                                      : F(" (rule held; release with ACTION <id> AUTO)"));
        msg.control.println();
        if (rulesActionSourceFaulted(slot)) {
            msg.control.println(FTXT("  NOTE: source is faulted - the failsafe is being overridden"));
        }
    } else {
        msg.control.print(FTXT(" manual "));
        msg.control.println(on ? F("ON") : F("OFF"));
    }
    return 0;
}

static FLASHMEM int actionAuto(uint8_t id) {
    int slot = rulesActionSlot(id);
    if (slot < 0) {
        msg.control.print(FTXT("ERROR: no action #"));
        msg.control.println(id);
        return 1;
    }
    const bool wasOverridden = (rulesActionOverride(slot) != ACT_OVR_AUTO);
    rulesActionSetOverride(id, ACT_OVR_AUTO);
    msg.control.print(FTXT("Action #"));
    msg.control.print(id);
    if (!wasOverridden) {
        msg.control.println(FTXT(" was not overridden (already AUTO)"));
    } else if (rulesActionRuleCount(slot) == 0) {
        // Defensive: nothing sets an override on an unlinked action today (the
        // router sends those to the manual latch), and a link change releases it.
        msg.control.println(FTXT(" override released (action is manual)"));
    } else {
        msg.control.println(FTXT(" override released"));
        printMembership(slot);
    }
    return 0;
}

// `name == nullptr` / "" clears the label back to unnamed. There is no way to
// spell an empty string as a CLI token — the console's tokenizer
// (cli_tokenize.h) collapses `""` to no token at all — so the ARGUMENT-LESS
// form is the clear form (#336).
// The reference webapp is fixed by this alone (`saveActionForm` already sends
// `NAME ""`, which arrives here as argc == 3). The mobile app is NOT: it routes
// a name-clear to DEL+ADD because no clear form existed, so it needs an app-side
// change to use this — tracked separately in the app repo.
static FLASHMEM int actionSetName(uint8_t id, const char* name) {
    const bool clearing = (name == nullptr || name[0] == '\0');
    if (!rulesActionSetName(id, name)) {
        msg.control.print(FTXT("ERROR: no action #"));
        msg.control.println(id);
        return 1;
    }
    msg.control.print(FTXT("Action #"));
    msg.control.print(id);
    if (clearing) {
        msg.control.println(FTXT(" label cleared. SAVE to persist."));
        return 0;
    }
    msg.control.print(FTXT(" named \""));
    msg.control.print(name);
    msg.control.println(FTXT("\". SAVE to persist."));
    return 0;
}

static FLASHMEM int actionDel(uint8_t id) {
    int slot = rulesActionSlot(id);
    if (slot < 0) {
        msg.control.print(FTXT("ERROR: no action #"));
        msg.control.println(id);
        return 1;
    }
    // The pin it held is switched OFF (INVERT respected, #293), returned to
    // INPUT and released (§12.5, #648); one it didn't hold is not touched.
    const bool relay = (actions[slot].type == ACT_RELAY);
    const uint8_t target = actions[slot].target;
    bool held = false;
    rulesActionDelete(id, &held);
    rulesPrintActionId(id);
    msg.control.println(FTXT(" deleted. SAVE to persist."));
    if (relay && held) {
        msg.control.print(FTXT("  pin "));
        msg.control.print(target);
        msg.control.println(FTXT(" off, released"));
    }
    return 0;
}

FLASHMEM int cmd_action(int argc, const char* const* argv) {
    if (argc < 2) {
        msg.control.println(FTXT("ERROR: ACTION requires a subcommand"));
        msg.control.println(FTXT("  Usage: ACTION LIST | ADD RELAY <target> ... | <id> RULE <ruleId|NONE|ADD <r>|REMOVE <r>> | <id> NAME [text] | <id> ON|OFF|AUTO | DEL <id>"));
        return 1;
    }

    if (streq_P(argv[1], PSTR("LIST"))) {
        printAllActions();
        return 0;
    }

    const bool structural = streq_P(argv[1], PSTR("ADD")) || streq_P(argv[1], PSTR("DEL"));
    if (structural && isInRunMode()) {
        msg.control.print(FTXT("ERROR: ACTION "));
        msg.control.print(argv[1]);
        msg.control.println(FTXT(" is config-only; enter CONFIG mode first"));
        return 1;
    }
    if (structural) configGenerationBump();   // past the CONFIG gate (#455)

    if (streq_P(argv[1], PSTR("ADD"))) return actionAdd(argc, argv);
    if (streq_P(argv[1], PSTR("DEL"))) {
        if (argc < 3) { msg.control.println(FTXT("ERROR: DEL requires an action id")); return 1; }
        uint8_t delId;
        if (!parseRecordId(argv[2], &delId)) {
            msg.control.print(FTXT("ERROR: '"));
            msg.control.print(argv[2]);
            msg.control.println(FTXT("' is not an action id. ACTION LIST shows them"));
            return 1;
        }
        return actionDel(delId);
    }

    // ACTION <id> <verb> ...
    uint8_t id;
    const int slot = parseRecordId(argv[1], &id) ? rulesActionSlot(id) : -1;
    if (slot < 0) {
        msg.control.print(FTXT("ERROR: unknown action id or subcommand: "));
        msg.control.println(argv[1]);
        return 1;
    }

    if (argc < 3) {           // ACTION <id> — detail
        printActionRow(slot);
        return 0;
    }

    if (streq_P(argv[2], PSTR("RULE"))) {       // link/unlink — config-only
        if (isInRunMode()) {
            msg.control.println(FTXT("ERROR: ACTION <id> RULE is config-only; enter CONFIG mode first"));
            return 1;
        }
        configGenerationBump();
        if (argc < 4) {
            msg.control.println(FTXT("ERROR: usage: ACTION <id> RULE <ruleId|NONE|ADD <ruleId>|REMOVE <ruleId>>"));
            return 1;
        }
        // ADD/REMOVE edit one membership; a bare id REPLACES the whole set.
        if (streq_P(argv[3], PSTR("ADD")) || streq_P(argv[3], PSTR("REMOVE"))) {
            if (argc < 5) { msg.control.println(FTXT("ERROR: usage: ACTION <id> RULE ADD|REMOVE <ruleId>")); return 1; }
            return actionLinkEdit(id, streq_P(argv[3], PSTR("ADD")), argv[4]);
        }
        return actionLink(id, argv[3]);
    }
    if (streq_P(argv[2], PSTR("NAME"))) {       // operator label — config-only
        if (isInRunMode()) {
            msg.control.println(FTXT("ERROR: ACTION <id> NAME is config-only; enter CONFIG mode first"));
            return 1;
        }
        configGenerationBump();
        // Bare `ACTION <id> NAME` clears the label — the only reachable spelling
        // of "unnamed", since `""` never survives tokenization (#336).
        return actionSetName(id, (argc >= 4) ? argv[3] : "");
    }
    if (streq_P(argv[2], PSTR("ON")))   return actionManual(id, true);   // RUN-allowed
    if (streq_P(argv[2], PSTR("OFF")))  return actionManual(id, false);  // RUN-allowed
    if (streq_P(argv[2], PSTR("AUTO"))) return actionAuto(id);           // RUN-allowed

    msg.control.print(FTXT("ERROR: unknown ACTION verb: "));
    msg.control.println(argv[2]);
    return 1;
}

#endif // INCLUDE_RULES_ENGINE
