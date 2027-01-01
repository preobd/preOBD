/*
 * pins_json.cpp - see pins_json.h
 */
#include "pins_json.h"

#if SUPPORTS_JSON_EXPORT

#include <ArduinoJson.h>
#include "../config.h"
#include "../buses/bus_manager.h"      // storedBusHoldsPin
#include "../buses/pinctrl/board_pins.h"
#include "../buses/pinctrl/bus_pin_roles.h"
#include "../buses/pinctrl/pin_registry.h"
#include "../core/watchdog.h"   // WatchdogKickingPrint
#include "../inputs/input.h"
#include "../inputs/input_manager.h"
#include "../rules/rules_types.h"      // actions[]

#ifndef FLASHMEM   // Teensy-only attribute: cold code in flash, not RAM1
#define FLASHMEM
#endif

#ifdef BOARD_CAUTION_PINS
struct CautionPin { uint8_t pin; const char* why; };
static const CautionPin kCautionPins[] = { BOARD_CAUTION_PINS };
#endif

static FLASHMEM const char* cautionFor(uint8_t pin) {
#ifdef BOARD_CAUTION_PINS
    for (const CautionPin& c : kCautionPins) {
        if (c.pin == pin) return c.why;
    }
#endif
    (void)pin;
    return nullptr;
}

// The relay action set to this pin. Asked only of a pin nothing holds, so the
// action isn't driving it: its claim was refused earlier (§12.5).
static FLASHMEM const Action* undrivenActionOn(uint8_t pin) {
    for (int i = 0; i < MAX_ACTIONS; i++) {
        const Action& a = actions[i];
        if (a.id != RULES_ID_NONE && a.type == ACT_RELAY && a.target == pin) return &a;
    }
    return nullptr;
}

FLASHMEM void writePinsJson(Print& out) {
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (uint8_t pin = 0; pin < PIN_CAN_BASE; pin++) {   // virtual pins start there
        if (!boardHasDigitalPin(pin)) continue;
        JsonObject obj = arr.add<JsonObject>();
        obj["pin"] = pin;
        char label[6];
        const int8_t analog = analogIndexForPin(pin);
        if (analog >= 0) snprintf(label, sizeof(label), "A%d", analog);
        else             snprintf(label, sizeof(label), "%u", (unsigned)pin);
        obj["label"] = label;   // char*, so copied into the document

        // Every board with JSON reads flash as ordinary memory
        const char* role = reinterpret_cast<const char*>(busPinRole(pin));
        const Input* input = getInputByPin(pin);
        const char* pendingBus = nullptr;
        if (input) {
            obj["state"] = "input";
            obj["by"] = input->displayName;
        } else if (getPinUsage(pin) != PIN_UNUSED) {
            const char* by = getPinDescription(pin);
            obj["state"] = "in_use";
            obj["by"] = by ? by : getPinUsageTypeName(getPinUsage(pin));
        } else if (storedBusHoldsPin(pin, nullptr, &pendingBus)) {
            obj["state"] = "in_use";   // a bus selected and not started yet
            obj["by"] = pendingBus;
        } else if (const Action* action = undrivenActionOn(pin)) {
            // Free now, but the action takes it at the next sync or boot
            char by[28];
            snprintf(by, sizeof(by), "Action #%u (not driven)", (unsigned)action->id);
            obj["state"] = "in_use";
            obj["by"] = by;
        } else {
            obj["state"] = "open";
        }
        if (role) obj["busRole"] = role;
        if (const char* why = cautionFor(pin)) obj["caution"] = why;
    }
    WatchdogKickingPrint wdOut(out);
    serializeJson(doc, wdOut);
}

#endif // SUPPORTS_JSON_EXPORT
