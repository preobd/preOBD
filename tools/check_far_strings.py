#!/usr/bin/env python3
"""check_far_strings.py - printed console text uses FTXT(), not F() (#696)

    python3 tools/check_far_strings.py            # check src/console/
    python3 tools/check_far_strings.py --self-test

F("...") puts a string where it costs the most on two boards: the first 64 KB
of flash on the mega2560 (near pgm_read_* reach, which was full) and RAM1 on
Teensy 4 (its F() is ordinary .rodata, copied into the stack's memory).
FTXT("...") (src/core/far_string.h) links it above 64 KB on AVR and into
flash on Teensy 4, and is F() elsewhere. The console is ~49 KB of such text.

Fails on msg.<plane>.print(F("...")) / println(F("...")) in src/console/,
which is the form FTXT() takes. Other F() uses there (a string handed to a
helper taking __FlashStringHelper*, a ternary, strcmp_P) can't be FTXT() on
AVR and are not reported.
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SCOPE = os.path.join("src", "console")
PRINT_F = re.compile(r"\bmsg\s*\.\s*\w+\s*\.\s*(print|println)\s*\(\s*F\s*\(")


def find(text):
    """(line, call) for each msg print of an F() string."""
    return [(text.count("\n", 0, m.start()) + 1, m.group(1)) for m in PRINT_F.finditer(text)]


def self_test():
    bad = 'msg.control.print(F("a"));\nmsg.debug.println(\n    F("b"));\n'
    ok = 'msg.control.print(FTXT("a"));\nhelper(F("b"));\nmsg.control.print(x ? F("c") : F("d"));\n'
    assert find(bad) == [(1, "print"), (2, "println")], find(bad)
    assert find(ok) == [], find(ok)
    print("check_far_strings.py self-test: OK")


def main():
    if "--self-test" in sys.argv:
        self_test()
        return 0
    hits = []
    for dirpath, _, files in os.walk(os.path.join(ROOT, SCOPE)):
        for name in sorted(files):
            if not name.endswith((".cpp", ".h")):
                continue
            path = os.path.join(dirpath, name)
            with open(path, encoding="utf-8", errors="replace") as f:
                for line, call in find(f.read()):
                    hits.append("%s:%d: msg %s(F(...))" % (os.path.relpath(path, ROOT), line, call))
    if hits:
        sys.stderr.write("\n".join(hits) + "\n")
        sys.stderr.write(
            "\n%d printed console string(s) use F(). Use FTXT(\"...\") (src/core/far_string.h, #696):\n"
            "it keeps console text out of the mega2560's low 64 KB and Teensy 4's RAM1.\n" % len(hits))
        return 1
    if "--quiet" not in sys.argv:
        print("check_far_strings.py: no F() in printed console text")
    return 0


if __name__ == "__main__":
    sys.exit(main())
