#!/usr/bin/env python3
"""#734 bench: cut a logging Feather STM32F405's power at random moments, then
check the card.

    python3 tools/bench/sd_power_cut.py cut <feather port> <teensy port> --cuts N [--out FILE] [--pin 19]
    python3 tools/bench/sd_power_cut.py check <copy of the card's root> FILE [FILE ...]

Wiring: Feather EN to GND through 10k (it reads about 2.4 V, against the board's
own 10k pull-up to 5 V: never wire EN to a 3.3 V pin without it), EN to the
Teensy's pin 19, and the grounds joined. Both boards on USB. The Feather needs a
saved CSV-on-SD output and a card.

cut    A RAM-only relay action on the Teensy, running normal preOBD firmware,
       holds EN low (off) or high (on). Every boot opens the Feather's port,
       which also skips its 3 s wait for a terminal, and must mount the card
       and open the next LOG####.CSV. The cut comes at a random moment from
       just before the file is created to SPAN seconds after. One JSON line a
       cut goes to FILE. Deletes the action at the end; never SAVEs.
check  Every log on the card: header, whole rows except the last, millis rising,
       and for each cut log how much was lost before the cut. Copy the card first, and
       run `fsck_msdos -n` on the unmounted card for the file system itself.
"""
import argparse, json, os, random, re, sys, time
import serial

OFF_S = 0.4        # EN low long enough for the 3.3 V rail to fall
BEFORE_S = 0.15    # earliest cut, before the file is created
SPAN_S = 2.2       # latest cut, after it


def ask(s, text, wait=0.6):
    s.reset_input_buffer()
    s.write((text + "\r\n").encode())
    end, out = time.time() + wait, b""
    while time.time() < end:
        out += s.read(4096)
    return out.decode(errors="replace")


def cut_run(a):
    t = serial.Serial(a.teensy, 115200, timeout=0.02)
    ask(t, "CONFIG", 1.5)
    before = set(re.findall(r"^\s*#(\d+)", ask(t, "ACTION LIST", 1), re.M))
    reply = ask(t, f"ACTION ADD RELAY {a.pin}", 1)
    new = set(re.findall(r"^\s*#(\d+)", ask(t, "ACTION LIST", 1), re.M)) - before
    if len(new) != 1:
        sys.exit(f"no relay on pin {a.pin}:\n{reply}")
    aid = new.pop()

    def power(on):
        t.write(f"ACTION {aid} {'ON' if on else 'OFF'}\r\n".encode())
        t.flush()
        return time.time()

    out = open(a.out, "a")
    bad, t_open, last = 0, [], None
    try:
        for n in range(a.cuts + 3):              # 3 to learn when the file opens
            learn = n < 3
            power(False)
            time.sleep(OFF_S)
            t.reset_input_buffer()
            if os.path.exists(a.feather):
                sys.exit("the Feather is still on USB with EN low: check the wiring")
            t0 = power(True)
            base = sorted(t_open)[len(t_open) // 2] if t_open else 0
            cut_at = 8.0 if learn else base + random.uniform(-BEFORE_S, SPAN_S)
            text, f, opened = b"", None, None
            while time.time() - t0 < cut_at:
                try:
                    if f is None:
                        f = serial.Serial(a.feather, 115200, timeout=0.005)
                    text += f.read(4096)
                except (serial.SerialException, OSError):
                    f = None
                    time.sleep(0.005)
                if opened is None and b"Logging to: LOG" in text:
                    opened = time.time() - t0
                    if learn:
                        t_open.append(opened)
                        cut_at = opened + 1.5
            cut = power(False) - t0
            if f:
                f.close()
            s = text.decode(errors="replace")
            m = re.search(r"Logging to: (LOG\d+)", s)
            hi = re.search(r"Highest SD log number: (\d+)", s)
            errs = [l.strip() for l in s.splitlines()
                    if re.search(r"SD.*(fail|error|not init|exhaust|halt|no card)|(fail|error).*SD", l, re.I)]
            row = dict(n=n, cut=round(cut, 3), opened=opened and round(opened, 3),
                       log=m and m.group(1), highest=hi and int(hi.group(1)), errors=errs)
            if learn and not m:
                print(s)
                sys.exit("the Feather opened no log (CSV on SD enabled? card in?)")
            # Every log announced must still be there on the next boot.
            if hi and last and int(hi.group(1)) < last:
                errs.append(f"highest log {hi.group(1)} after LOG{last:04d} was opened")
            if not m and cut > base + 0.5 and not learn:
                errs.append("no log opened")
            if m:
                last = int(m.group(1)[3:])
            bad += bool(errs)
            out.write(json.dumps(row) + "\n")
            out.flush()
            if errs or n % 25 == 0:
                print(row, flush=True)
    finally:
        power(True)
        time.sleep(0.2)
        ask(t, f"ACTION DEL {aid}", 1)           # pin 19 released: EN follows its pull-up
        ask(t, "RUN", 0.5)
    print(f"{a.cuts} cuts, {bad} with a problem at the next boot; file opens "
          f"{min(t_open):.2f}-{max(t_open):.2f} s after power-on")
    return bad


def inspect(data):
    """(what's wrong with this log, its row times, whether it ends mid-row)"""
    lines = data.split(b"\n")
    body, why, ms = [l.rstrip(b"\r") for l in lines[:-1]], [], []
    if not body or not re.fullmatch(rb"millis(,[ -+\--~\x80-\xff]+)+", body[0]):
        return [f"header {data[:60]!r}"], ms, bool(lines[-1])
    cols = body[0].count(b",")
    for i, l in enumerate(body[1:], 2):
        if not re.fullmatch(rb"\d+(,(-?[\d.]+|[A-Za-z]+|))+", l) or l.count(b",") != cols:
            why.append(f"line {i}: {l[:60]!r}")
            break
        ms.append(int(l.split(b",")[0]))
    if any(y <= x for x, y in zip(ms, ms[1:])):
        why.append("millis goes back")
    return why, ms, bool(lines[-1])


def check_run(a):
    rows = {r["log"]: r for f in a.files for r in map(json.loads, open(f)) if r["log"]}
    names = {n[:-4] for n in os.listdir(a.root) if re.fullmatch(r"LOG\d{4}\.CSV", n)}
    bad, lost, no_rows, partial, early = 0, [], 0, 0, []
    for name in sorted(names | set(rows)):
        r = rows.get(name)
        data = open(os.path.join(a.root, name + ".CSV"), "rb").read() if name in names else None
        if data is None:
            why = ["missing"]
        elif not data and r is None:
            early.append(name)                   # cut before its header was synced
            continue
        else:
            why, ms, mid = inspect(data)
            partial += mid                       # the row being written at the cut
            no_rows += not ms
            if r and ms:
                lost.append((r["cut"] - r["opened"]) - (ms[-1] - ms[0]) / 1000)
        if why:
            bad += 1
            print("BAD", name, f"cut {r['cut'] - r['opened']:+.3f} s after opening:" if r else "(no cut recorded):",
                  "; ".join(why))
    print(f"{len(rows)} cut logs and {len(names - set(rows))} others checked: {bad} bad, "
          f"{no_rows} with only a header, {partial} ending mid-row")
    print(f"empty, cut before the header was saved: {len(early)} {' '.join(early)}")
    if lost:
        lost.sort()
        print(f"lost before the cut: median {lost[len(lost)//2]:.2f} s, longest {lost[-1]:.2f} s")
    return bad


p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sub = p.add_subparsers(dest="mode", required=True)
c = sub.add_parser("cut")
c.add_argument("feather"); c.add_argument("teensy")
c.add_argument("--cuts", type=int, default=20)
c.add_argument("--pin", type=int, default=19)
c.add_argument("--out", default=os.path.expanduser(time.strftime("~/.preobd/sd-power-cut-%Y%m%d-%H%M%S.jsonl")))
k = sub.add_parser("check")
k.add_argument("root"); k.add_argument("files", nargs="+")
a = p.parse_args()
sys.exit(1 if (cut_run if a.mode == "cut" else check_run)(a) else 0)
