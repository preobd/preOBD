#!/usr/bin/env python3
"""
check_docs.py - keep the Markdown docs honest about the serial CLI.

Scans README.md and docs/**/*.md for serial commands, sensor names and
application names, and checks them against the firmware source:

  - top-level commands          <- COMMANDS[] in src/console/command_table.cpp
  - second tokens (SYSTEM DUMP, BUS I2C, RULE ADD, ...)
                                <- PSTR("...") tokens in each command's handler
  - SET <pin> <field>           <- PSTR_SET_* in src/console/cmd_set.cpp
  - SET <pin> CAL <profile>     <- PSTR_CAL_* in src/console/cmd_set.cpp, and the
                                   profile must match the sensor's calibration type
  - sensor / application names  <- src/sensors/sensor_library/sensors/*.h and
                                   src/sensors/application_presets.cpp, including
                                   the sensor-measures-what-the-application-expects check
  - retired commands            <- RELAY (deprecated), SELFTEST (now SYSTEM DIAG INTEGRITY),
                                   and removed multi-word forms (RETIRED_FORMS: BUS CAN INPUT, ...)

It also checks webapp/sensors.html, the part lookup page: every sensor in the
library is listed, with the same name and description, and no part number is
listed twice.

Everything is derived from the source each run, so the checker itself can't
drift from the firmware. It's a text scan, not a parser: it only looks at
code blocks and inline `code` that start with a known command word.

Suppress a finding by putting  <!-- docs-check: ignore -->  on the line
before a code block (skips the block) or at the end of a prose line.

Usage:
    python3 tools/check_docs.py              # check, exit 1 on problems
    python3 tools/check_docs.py FILE.md ...  # check specific files
"""

import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IGNORE = "docs-check: ignore"


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return f.read()


def pstr_defs(text):
    """static const char NAME[] PROGMEM = "VALUE";  ->  {NAME: VALUE}"""
    return dict(re.findall(r'static const char (\w+)\[\]\s+PROGMEM\s*=\s*"([^"]*)"', text))


def function_body(text, signature):
    """Text of the function whose definition starts with `signature`."""
    start = text.find(signature)
    if start < 0:
        return ""
    brace = text.find("{", start)
    depth = 0
    for i in range(brace, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[brace:i]
    return text[brace:]


def upper_tokens(text):
    return {t for t in re.findall(r'PSTR\("([A-Z0-9_]+)"\)', text)}


# ----------------------------------------------------------------------------
# Firmware catalog
# ----------------------------------------------------------------------------

def load_catalog():
    cat = {}
    table = read("src/console/command_table.cpp")
    cat["commands"] = set(re.findall(r'\{"([A-Z?]+)",\s*cmd_\w+', table))

    # Second tokens: every uppercase PSTR token in the handler (a superset of
    # the real verbs, which is fine — it catches verbs that don't exist).
    subs = {}
    for name, src in [
        ("LIST", ("src/console/command_table.cpp", "int cmd_list(")),
        ("DISPLAY", ("src/console/command_table.cpp", "int cmd_display(")),
        ("TRANSPORT", ("src/console/command_table.cpp", "int cmd_transport(")),
        ("TEST", ("src/console/command_table.cpp", "int cmd_test(")),
        ("LOG", ("src/console/command_table.cpp", "int cmd_log(")),
        ("JSON", ("src/console/command_table.cpp", "int cmd_json(")),
        ("SCAN", ("src/console/command_table.cpp", "int cmd_scan(")),
    ]:
        subs[name] = upper_tokens(function_body(read(src[0]), src[1]))
    for name, path in [("OUTPUT", "src/console/cmd_output.cpp"),   # LIST, ADD, DEL, <id> (#612)
                       ("RULE", "src/console/cmd_rule.cpp"),
                       ("ACTION", "src/console/cmd_action.cpp"),
                       ("ALARM", "src/console/cmd_alarm.cpp")]:
        subs[name] = upper_tokens(read(path)) | {"#"}
    subs["SYSTEM"] = {v for k, v in pstr_defs(read("src/console/cmd_system.cpp")).items()
                      if k.startswith("PSTR_SYS_")}
    bus = read("src/console/cmd_bus.cpp")
    subs["BUS"] = {v for k, v in pstr_defs(bus).items() if k.startswith("PSTR_BUS_")} \
        | {"I2C", "SPI", "CAN", "SERIAL"}
    subs["TEST"] |= {"#"}
    # TRANSPORT <plane> ...: plane names come from parsePlane(), not the handler.
    helpers = read("src/console/command_helpers.cpp")
    subs["TRANSPORT"] |= set(re.findall(r'"([A-Z]+)"', function_body(helpers, "MessagePlane parsePlane(")))
    cat["subs"] = subs

    setsrc = read("src/console/cmd_set.cpp")
    defs = pstr_defs(setsrc)
    cat["set_fields"] = {v for k, v in defs.items() if k.startswith("PSTR_SET_")}
    calmap = dict(re.findall(r'\{\s*(PSTR_CAL_\w+),\s*set_cal_\w+,\s*\w+,\s*(CAL_\w+)\s*\}', setsrc))
    cat["cal_profiles"] = {defs[k]: v for k, v in calmap.items()}

    # calt: the calibration types SET <pin> CAL accepts for the sensor. Its own,
    # or either NTC method for a sensor read by readThermistorNtc (the same rule
    # as inputAcceptsCalibration()).
    sensors, calt = {}, {}
    for path in glob.glob(os.path.join(ROOT, "src/sensors/sensor_library/sensors/*.h")):
        text = open(path, encoding="utf-8").read()
        names = pstr_defs(text)
        for m in re.finditer(r'X_SENSOR\((PSTR_\w+),(.*?)\\\s*\n\s*(MEASURE_\w+),\s*(CAL_\w+)', text, re.S):
            if m.group(1) in names:
                name = names[m.group(1)]
                sensors[name] = m.group(3)
                calt[name] = {m.group(4)}
                if "readThermistorNtc" in m.group(2):
                    calt[name] |= {"CAL_THERMISTOR_BETA", "CAL_THERMISTOR_STEINHART"}
    cat["sensors"], cat["sensor_cal"] = sensors, calt

    apps_src = read("src/sensors/application_presets.cpp")
    names = pstr_defs(apps_src)
    cat["apps"] = {names[m.group(1)]: m.group(2) for m in re.finditer(
        r'\.name = (PSTR_\w+),.*?\.expectedMeasurementType = (MEASURE_\w+)', apps_src, re.S)}

    cats = pstr_defs(read("src/sensors/sensor_library/sensor_categories.cpp"))
    cat["categories"] = {v for k, v in cats.items()
                         if k.startswith("PSTR_CAT_") and not k.endswith("_LABEL")} \
        | {"NTC", "TC", "RPM", "SPEED"}  # aliases in sensor_categories.h
    return cat


# ----------------------------------------------------------------------------
# Checks
# ----------------------------------------------------------------------------

# Words that have appeared in the docs as if they were top-level commands.
FORMER_COMMANDS = {"DUMP", "RESET", "RELOAD", "ENABLE", "DISABLE", "SHOW"}
PLACEHOLDER = re.compile(r'^[<\[].*|.*\.\.\.$|^\.\.\.$')
RETIRED = {"RELAY": "RELAY is deprecated; use RULE / ACTION",
           "SELFTEST": "SELFTEST was retired; use SYSTEM DIAG INTEGRITY"}
# Multi-word forms removed with no alias (#612 phase 2a). check_command only
# checks two words, so these are matched on the whole command.
RETIRED_FORMS = [
    (re.compile(r'^BUS CAN (INPUT|OUTPUT)\b', re.I),
     "BUS CAN INPUT/OUTPUT were removed; use BUS CAN <bus> ENABLE|LISTEN|DISABLE, BUS CAN <bus> INPUT, OUTPUT ADD OBD CAN<n>"),
    (re.compile(r'^BUS CAN (BAUDRATE|NONE)\b', re.I),
     "BUS CAN BAUDRATE/NONE were removed; use BUS CAN <bus> BAUDRATE / BUS CAN <bus> DISABLE"),
    (re.compile(r'^BUS CAN CAN[1-3]$', re.I),
     "BUS CAN <bus> alone no longer selects a bus; use BUS CAN <bus> ENABLE"),
    (re.compile(r'^BUS SERIAL \S+ ELM327\b', re.I),
     "BUS SERIAL <n> ELM327 was removed; use OUTPUT ADD ELM327 SERIAL<n>"),
    # #612 phase 2b-1: the router's planes became the console and the log
    (re.compile(r'^TRANSPORT\b'),   # case-sensitive: `transport` is also a JSON key
     "TRANSPORT was retired; use CONSOLE TRANSPORT / LOG TRANSPORT (CONSOLE STATUS shows both)"),
    (re.compile(r'^LOG LEVEL (CONTROL|DATA)\b', re.I),
     "LOG LEVEL CONTROL|DATA were removed; use LOG LEVEL CONSOLE|DEBUG"),
]
VENDOR = re.compile(r'\b(?:VDO|SMITHS|SW|ACDELCO|AC_DELCO|BOSCH|JEEP|GENERIC|MPX|AEM|BME280)_[A-Z0-9_]*[A-Z0-9]\b')


def alternatives(tok):
    return [a for a in re.split(r'[|/]', tok.upper()) if a]


def check_command(cat, words, pinsens):
    cmd = words[0].upper()
    if cmd in RETIRED:
        return RETIRED[cmd]
    line = " ".join(words)
    for pat, why in RETIRED_FORMS:
        if pat.search(line):
            return why
    if cmd not in cat["commands"]:
        return f"unknown command {words[0]}"
    if len(words) < 2 or PLACEHOLDER.match(words[1]):
        return None

    subs = cat["subs"].get(cmd)
    if subs is not None:
        for alt in alternatives(words[1]):
            if "#" in subs and alt.isdigit():
                continue
            if alt not in subs:
                return f"{cmd}: unknown subcommand {words[1]}"

    if cmd != "SET" or len(words) < 3 or PLACEHOLDER.match(words[2]):
        return None
    pin, field = words[1], words[2].upper()
    if pin.upper() == "CAN" and re.fullmatch(r'0x[0-9A-Fa-f]+|\d+', words[2]):
        return None                                   # SET CAN <pid> import
    arg = words[3] if len(words) > 3 and not PLACEHOLDER.match(words[3]) else None

    if field in cat["set_fields"]:
        if field == "CAL" and arg:
            prof = arg.upper()
            if prof not in cat["cal_profiles"]:
                return f"unknown CAL profile {arg}"
            want = cat["cal_profiles"][prof]
            have = cat["sensor_cal"].get(pinsens.get(pin, ""))
            if want != "CAL_NONE" and have and want not in have:
                return f"CAL {prof} doesn't apply to {pinsens[pin]} ({', '.join(sorted(have))})"
        if field == "SENSOR" and arg:
            rest = words[3:]
            if rest[0].upper() in cat["categories"] and len(rest) > 1:
                rest = rest[1:]
            if rest[0] not in cat["sensors"]:
                return f"unknown sensor {rest[0]}"
            pinsens[pin] = rest[0]
        if field == "APPLICATION" and arg:
            if arg not in cat["apps"]:
                return f"unknown application {arg}"
            if len(words) > 4 and not words[4].startswith("#"):
                return "SET <pin> APPLICATION takes one name (the sensor is ignored); use SET <pin> <app> <sensor>"
        return None

    if field in cat["apps"]:
        if not arg:
            return f"SET <pin> {field} needs a sensor name"
        if arg not in cat["sensors"]:
            return f"unknown sensor {arg}"
        pinsens[pin] = arg
        meas = cat["sensors"][arg]
        if meas != cat["apps"][field] and meas != "MEASURE_CAN":
            return f"{arg} measures {meas[8:].lower()}, but {field} expects {cat['apps'][field][8:].lower()}"
        return None
    return f"unknown SET field or application {words[2]}"


def strip_comment(line):
    for sep in ("  #", " # ", "\t#", "  //"):
        i = line.find(sep)
        if i >= 0:
            line = line[:i]
    return line.strip()


def check_file(cat, path):
    problems = []
    rel = os.path.relpath(path, ROOT)
    in_block = skip_block = False
    prev = ""
    pinsens = {}
    for no, line in enumerate(open(path, encoding="utf-8"), 1):
        stripped = line.strip()
        if stripped.startswith("```"):
            in_block = not in_block
            skip_block = in_block and IGNORE in prev
            pinsens = {}
            prev = line
            continue
        prev = line
        if IGNORE in line or skip_block:
            continue

        candidates = []
        if in_block:
            text = strip_comment(re.sub(r'^\s*(?:>|\$|preOBD>)\s*', '', line.rstrip()))
            if re.match(r'^[A-Z?][A-Z_0-9]*(\s|$)', text):
                candidates.append(text)
        else:
            for m in re.finditer(r'`([^`]+)`', line):
                text = m.group(1).strip()
                first = text.split()[0] if text.split() else ""
                if first in cat["commands"] and len(text.split()) > 1 and re.match(r'^[A-Z<0-9]', text.split()[1]):
                    candidates.append(text)
                elif any(p.search(text) for p, _ in RETIRED_FORMS):
                    candidates.append(text)   # a removed command whose first word no longer exists

        for text in candidates:
            words = text.split()
            retired = next((why for p, why in RETIRED_FORMS if p.search(" ".join(words))), None)
            if retired:
                problems.append(f"{rel}:{no}: {retired}  | {text[:80]}")
                continue
            if in_block and words[0].upper() not in cat["commands"] and words[0].upper() not in RETIRED:
                # Other capitalised lines in code blocks are usually program
                # output; only flag words that have been mistaken for commands.
                if words[0] not in FORMER_COMMANDS:
                    continue
                if len(words) > 1 and not re.match(r'^[A-Z<0-9]', words[1]):
                    continue
            if not in_block and words[0].upper() == "RELAY":
                continue                                   # migration tables in prose
            err = check_command(cat, words, pinsens)
            if err:
                problems.append(f"{rel}:{no}: {err}  | {text[:80]}")

        for m in VENDOR.finditer(line):
            name = m.group(0)
            if name not in cat["sensors"] and not name.endswith(("_GUIDE", "_PIN", "_BUS")):
                problems.append(f"{rel}:{no}: unknown sensor-like name {name}")
    return problems


LOOKUP = "webapp/sensors.html"


def c_string(literals):
    """The text of adjacent C string literals; \\xNN are UTF-8 bytes."""
    out = b""
    for lit in re.findall(r'"((?:[^"\\]|\\.)*)"', literals):
        for part in re.findall(r'\\x[0-9A-Fa-f]+|\\.|[^\\]+', lit):
            if part.startswith("\\x"):
                out += bytes([int(part[2:], 16)])
            else:
                out += part.lstrip("\\").encode()
    return out.decode()


def library_text():
    """{command name: (label, description)} from the sensor library."""
    out = {}
    for path in glob.glob(os.path.join(ROOT, "src/sensors/sensor_library/sensors/*.h")):
        text = open(path, encoding="utf-8").read()
        text = "\n".join(l for l in text.splitlines() if not l.lstrip().startswith("//"))
        strings = {k: c_string(v) for k, v in
                   re.findall(r'(PSTR_\w+)\[\]\s*PROGMEM\s*=\s*((?:"(?:[^"\\]|\\.)*"\s*)+);', text)}
        for name, label, desc in re.findall(r'X_SENSOR\((PSTR_\w+),\s*(\w+),\s*(\w+)', text):
            if name in strings and strings[name] != "NONE":
                out[strings[name]] = (strings.get(label), strings.get(desc))
    return out


def check_lookup(html, library):
    m = re.search(r'const DATA = (\[\n.*?\n\]);', html, re.S)
    if not m:
        return [f"{LOOKUP}: no DATA list found"]
    try:
        data = json.loads(m.group(1))
    except ValueError as e:
        return [f"{LOOKUP}: DATA isn't valid JSON: {e}"]
    problems, seen, listed = [], {}, set()
    for s in data:
        for p in s["parts"]:
            key = re.sub(r'[^A-Z0-9]', '', p["no"].upper())
            if key in seen:
                problems.append(f"{LOOKUP}: part {p['no']} is on both {seen[key]} and {s['name']}")
            seen[key] = s["name"]
        if s.get("no"):
            continue                                       # known part, not supported
        cmd = s["cmd"]
        if cmd in listed:
            problems.append(f"{LOOKUP}: {cmd} is listed twice")
        listed.add(cmd)
        if cmd not in library:
            problems.append(f"{LOOKUP}: unknown sensor {cmd}")
        elif (s["name"], s["desc"]) != library[cmd]:
            problems.append(f"{LOOKUP}: {cmd} reads {s['name']!r}, {s['desc']!r}; the firmware says {library[cmd][0]!r}, {library[cmd][1]!r}")
    problems += [f"{LOOKUP}: sensor {n} is missing" for n in sorted(set(library) - listed)]
    return problems


def main():
    cat = load_catalog()
    if len(sys.argv) > 1:
        files = [os.path.abspath(f) for f in sys.argv[1:]]
    else:
        files = [os.path.join(ROOT, "README.md")] + sorted(
            glob.glob(os.path.join(ROOT, "docs", "**", "*.md"), recursive=True))
    problems = []
    for f in files:
        problems += check_file(cat, f)
    if len(sys.argv) == 1:
        problems += check_lookup(read(LOOKUP), library_text())
    for p in problems:
        print(p)
    if problems:
        print(f"\n{len(problems)} documentation problem(s). Fix the doc, or if the "
              f"text is intentionally not a real command, add <!-- {IGNORE} -->.",
              file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
