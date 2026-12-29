"""Copies of both connectors with one mistake each: check.py (or others.py, or modes.py) must find every one, and pass the unchanged ones.
And copies of check.py itself, which ends.py must find.
Usage: python3 -I broken.py [words that pick rows]
RADIO_SANDBOX, if set, is a command that every run goes through. With RADIO_SIM (see with_radio.py) a few more rows run."""
import concurrent.futures
import os
import shlex
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
BASE = os.path.dirname(HERE)
sys.path.insert(0, BASE)
import check  # noqa: E402
PAGE = ["--page-hold", '{"what": "talk", "on": true}', "--page-once", '{"what": "message"}']
E, H, S, O, M, K, J = "example", "hamlib", "hamlib-sim", "hamlib-others", "hamlib-modes", "check.py", "connector.json"     # S needs RADIO_SIM; O, M and K have tests of their own
A, U, C, G = "hamlib-apart", "hamlib-units", "check.py-apart", "hamlib-gone"      # units: A and C need a systemd that gives them out. C: a check.py with a mistake, on the Hamlib connector as it is
TRIES = {O: "others.py", M: "modes.py", K: "ends.py", U: "units.py", G: "gone.py"}
CAN = 'can=["tune", "centre", "send", "flat", '
SENDING = '        if self.key:\n            return "The radio is sending, so'
ROWS = [
    (O, "tells of the radio before it knows the frequency", [("        self.settings_now(tell_it=False)", "        pass")]),
    (E, "nothing changed", []),
    # ---- the button
    (E, "never ends by itself", [("if self.key and now > self.until:", "if False:")]),
    (E, "the held button starts it again", [("            self.until = time.monotonic() + HOLD\n\n    def do_stop", "            self.until = time.monotonic() + HOLD\n        elif press == self.press:\n            self.key, self.until = \"button\", time.monotonic() + HOLD\n            self.state()\n\n    def do_stop")]),
    (E, "an old press starts it", [("        if press <= self.press:\n", "        if False:\n")]),
    (E, "letting go is ignored", [('return self.unkey("released") if self.key == "button" else None', "return None")]),
    (E, "Stop is not answered", [('self.unkey("stop")', "self.key = None")]),
    (E, "Stop does nothing", [('self.unkey("stop")', "self.state()")]),
    (E, "Stop counts only after hello", [('kind not in ("hello", "stop")', 'kind != "hello"')]),
    (E, "goes on when Dashboard is gone", [("    inbox.put(None)\n", "    pass\n")]),
    (E, "a full output holds it up", [("            return\n    outbox.put(message)\n", "            return\n    print(json.dumps(message), flush=True)\n")]),
    (E, "doesn't say that it sends", [("# the radio: start sending\n        self.state()", "# the radio: start sending")]),
    (E, "doesn't say why it ended", [('self.key, self.last["ended"] = None, why', "self.key = None")]),
    (E, "calls Stop letting go", [('self.unkey("stop")', 'self.unkey("released")')]),
    (E, "a second hello ends the sending", [('        self.met, self.there = True, m', '        self.unkey("stop")\n        self.met, self.there = True, m')]),
    # ---- its own page
    (E, "the page needs no finger", [('or not self.down and (data["what"] == "talk" or now - self.lifted >= SLIDE)', "or False")]),
    (E, "calls the end of a message letting go", [('"done" if self.key == "message"', '"released" if self.key == "message"')]),
    (E, "a tap counts for two seconds", [("SLIDE = 0.3 ", "SLIDE = 2.0 ")]),
    (E, "a tap counts only while the finger is down", [("SLIDE = 0.3 ", "SLIDE = 0.0 ")]),
    (E, "a finger that left the page is ignored", [('if self.key == "page" and (not self.down or m.get("shown") is False):', "if False:")]),
    (E, "a held key starts after the lift", [('(data["what"] == "talk" or now - self.lifted >= SLIDE)', "now - self.lifted >= SLIDE")]),
    (E, "the page itself can hold the key", [('if self.key == "page" and "data" not in m and press', 'if self.key == "page" and press')]),
    (E, "a repeat starts it", [('        if self.key == "page" and "data" not in m and press == self.press:\n', '        if "data" not in m and down and press == self.press:\n            self.key = "page"\n            self.state()\n')]),
    (E, "a held key in the page needs no repeats", [("self.until = now + HOLD             # Dashboard", "self.until = now + 60             # Dashboard")]),
    (E, "the page has presses of its own", [("        if press <= self.press:\n", '        if press <= self.press and key == "button":\n')]),
    (E, "a longer sending ends with the page", [('if self.key == "page" and (not', "if self.key and (not")]),
    (E, "a longer sending needs no Dashboard", [("ALONE = 3.0 ", "ALONE = 900 ")]),
    (E, "a page outside its folder", [("page/index.html", "../../../check.py")], J),
    (E, "several pages", [('"page": {', '"pages": [], "page": {')], J),
    # ---- tuning
    (E, "changes the mode, then refuses the frequency", [(SENDING, "        if mode in MODES:\n            self.mode = mode\n            self.state()\n" + SENDING)]),
    (E, "moves while sending", [(SENDING, SENDING.replace("if self.key", "if False"))]),
    (E, "says that a hand moved it", [('self.last["moved_by"] = "dashboard"', 'self.last["moved_by"] = "radio"')]),
    (E, "takes our tuning for a hand", [('self.last["moved_by"] = "dashboard"', 'self.last["moved_by"], self.last["used_at"] = "dashboard", time.time()')]),
    (E, "the picture follows the frequency", [("self.middle = int(middle)", "self.middle = int(hz)")]),
    (E, "won't tune with a centre", [(CAN, CAN.replace('"centre", ', "")), (SENDING, '        if m.get("centre"):\n            return "The made-up radio has no such thing."\n' + SENDING)]),
    # ---- streams
    (E, "sends streams nobody wants", [('        if due and "supply" in self.want:', "        if due:")]),
    (E, "doesn't count the ones it drops", [("        message[\"n\"], count[kind] = count[kind], count[kind] + 1 ", "        message[\"n\"] = count[kind]"), ("            return\n    outbox.put(message)\n", "            return\n        count[kind] += 1\n    outbox.put(message)\n")]),
    (E, "has no n", [("        message[\"n\"], count[kind] = count[kind], count[kind] + 1 ", "        count[kind] += 1")]),
    (E, "goes on counting with other wishes", [("                count[s] = 0", "                pass")]),
    (E, "all streams start again at every want", [("            if want[s] != self.want.get(s):", "            if True:")]),
    (E, "a second hello starts the streams again", [('        self.met, self.there = True, m', '        self.want = {}\n        self.met, self.there = True, m')]),
    (E, "the time of its sound stands still", [("self.tick + 1, self.at + TICK", "self.tick + 1, self.at")]),
    (E, "I without Q", [("wave(48000, 1000, 2)", "wave(48000, 1000, 1)")]),
    (E, "sends as many rows as it likes", [("min(max(often, 0.5), 10)", "10")]),
    (E, "ordinary sound for flat", [('flat = self.want["sound"][3].get("flat") is True', "flat = False")]),
    (E, "flat sound that it doesn't own up to", [(CAN, CAN.replace('"flat", ', ""))]),
    (E, "spectrum as a list of numbers", [("points=base64.b64encode(row).decode()", "points=list(row)")]),
    (E, "is certain in a way of its own", [('certain="yes", ', 'certain="very", ')]),
    # ---- positions and the rest
    (E, "hands our position back", [("float(m[\"lat\"]), float(m[\"lon\"])  ", "self.given = m[\"lat\"], m[\"lon\"]  "), ("lat=45.0, lon=-30.0,", "**dict(zip((\"lat\", \"lon\"), getattr(self, \"given\", (45.0, -30.0)))),")]),
    (E, "takes its own position as ours", [("if m[\"origin\"] == ORIGIN:", "if False:")]),
    (E, "takes its own time as ours", [("return \"That time came from this radio's own GPS.\" if m[\"origin\"] == ORIGIN else None", "return None")]),
    (E, "no answer to unknown messages", [("        if number is not None:", "        if number is not None and do:")]),
    (E, "prints notes among the messages", [("        self.middle = int(middle)\n", "        self.middle = int(middle)\n        print('tuning to', hz)\n")]),
    (E, "refuses without a reason", [("why=why) if why", "why=\"no\") if why")]),
    (E, "says yes to any version", [("if m.get(\"speaks\") != 1:", "if False:")]),
    (E, "falls over junk", [("except (ValueError, RecursionError):", "except ZeroDivisionError:")]),
    (E, "a crash leaves it locked out", [("\nConnector().run()", '\nif os.path.exists("lock"):\n    sys.exit("somebody has the cable")\nopen("lock", "w").close()\nConnector().run()'), ("        time.sleep(0.2)\n", '        time.sleep(0.2)\n        os.remove("lock")\n')]),
    (E, "a program that isn't there", [("\"python3\"", "\"python3-none\"")], J),
    # ---- the Hamlib connector
    (H, "nothing changed", []),
    (H, "nothing changed, shared", [], "connector.py", "shared"),
    (H, "the guard isn't told", [("if not self.warn(True):", "if False:")]),
    (H, "never ends by itself", [("if self.until and time.monotonic() > self.until:", "if False:")]),
    (H, "moves while sending", [("        if self.line.fresh(\"t\") == [\"1\"]:", "        if False:")]),
    (H, "a logout ends the guard too", [("ended too.\"\"\"\n    for s in ENDS:\n        signal.signal(s, signal.SIG_IGN)\n", "ended too.\"\"\"\n    for s in ENDS:\n        signal.signal(s, signal.SIG_DFL)\n")]),
    (H, "the guard stays for ever", [("    end, line = time.monotonic() + 10, None\n", "    end, line = time.monotonic() + 10, None\n    time.sleep(100)\n")]),
    (H, "a second hello opens the radio again", [("        if self.met and settings == self.settings:", "        if False:")]),
    (H, "goes on counting with a new want", [("                count[s] = 0", "                pass")]),
    (H, "says done to flat sound", [('        if want.get("sound", {}).get("flat"):', "        if False:")]),
    (H, "a program error at the start", [("import json\n", "import json\nimport no_such_thing\n")]),
    (S, "nothing changed", []),
    (S, "nothing changed, shared", [], "connector.py", "sim-shared"),
    (S, "doesn't read the mode back", [("            if got[0] == mode:", "            if True:"), ("(mode, got[0]) if got", "(mode, mode) if got")]),
    (S, "believes every frequency", [("        if not inside(self.hears, hz):", "        if False:"), ("abs(float(at[0]) - hz) > near(hz):", "False:")]),
    (O, "calls every move ours", [("            self.moved = None   ", "            pass   ")]),
    (O, "doesn't see that the radio has ended it", [("elif self.until and time.monotonic() > self.look:", "elif False:")]),
    (O, "forgets the old presses", [("        self.settings, self.met, self.next, self.why = settings,", "        self.settings, self.met, self.next, self.why = settings,"), ("        self.line = self.told = None\n\n", "        self.line = self.told = None\n        self.press = 0\n\n")]),
    (O, "the guard counts on the rigctl that ran", [("    while keyed and time.monotonic() < end:", "    while False:")]),
    # ---- one CW, or two
    (M, "doesn't know that a radio with one CW calls it CWR", [("            elif got[0] != ONE_OF.get(mode) or mode in self.both:", "            else:")]),
    (M, "believes every mode, and the page shows it", [("            if got[0] == mode:", "            if True:")]),
    (M, "the page loses the name that was asked", [('"mode": self.asked[0] or mode[0]', '"mode": mode[0]')]),
    (M, "the page keeps that name for ever", [('            self.asked = "", ""   ', "            pass   ")]),
    (M, "takes one for the other though the radio has both", [("ONE_OF.get(mode) or mode in self.both:", "ONE_OF.get(mode):")]),
    (M, "takes the other sideband for the one it asked", [("ONE_OF = {", 'ONE_OF = {"USB": "LSB", "LSB": "USB", "PKTUSB": "PKTLSB", ')]),
    # ---- the guard's own unit
    (A, "the guard stays in the connector's unit", [("        for how in WAYS:", "        for how in ([],):")]),
    (U, "nothing changed", []),
    (U, "a setting with a $ comes out changed", [('.replace("$", "\\\\u0024")', ""), ('"--expand-environment=no", ', "")]),
    (U, "systemd-run isn't told to leave a $ alone", [('([*APART, "--expand-environment=no", "--"], [*APART, "--"], [])', '([*APART, "--"], [])')]),
    (U, "no unit where systemd-run is older than 254", [('"--expand-environment=no", "--"], [*APART, "--"], [])', '"--expand-environment=no", "--"], [])')]),
    (U, "no guard where there is no systemd", [("                    continue                    # there", "                    raise                       # there")]),
    (U, "no guard where systemd-run fails", [("            p.kill()\n            p.communicate()\n", "            return p\n")]),
    (U, "waits for ever for systemd-run", [("        end = time.monotonic() + 3\n", "        end = time.monotonic() + 60\n")]),
    (U, "a guard that never ends", [("    end, line = time.monotonic() + 10, None\n", "    end, line = time.monotonic() + 10, None\n    time.sleep(100)\n")]),
    (G, "nothing changed", []),
    (G, "nobody ends a rigctl that hangs", [("            self.keep()\n", "")]),
    (G, "no radio where the system refuses pidfd_open", [("        except (AttributeError, OSError):", "        except AttributeError:")]),
    (G, "rigctl is ended before the guard is done with it", [("KEEP = 12 ", "KEEP = 0 ")]),
    (C, "nothing changed", []),
    (C, "out of memory takes the guard's unit too", [('if how == "logout" else {self.unit}', "")]),
    # ---- check.py itself
    (K, "starts a connector while another one runs", [("        self.shut()\n        self.talks.append", "        self.talks.append")]),
    (K, "leaves the last one running", [("            self.shut()                         # also", "            pass                                # also")]),
]


def one(number, row):
    kind, what, edits, *more = row
    name, radio = (more + ["connector.py"])[0], (more + [0, "sim" if kind == S else "kept"])[-1] if len(more) > 1 else "sim" if kind == S else "kept"
    source = kind.split("-")[0]
    with tempfile.TemporaryDirectory(dir=HERE, prefix="broken-") as d:
        folder, name = (shutil.copytree(f"{BASE}/{source}", f"{d}/{source}"), name) if kind not in (K, C) else (d, os.path.basename(shutil.copy(f"{BASE}/check.py", d)))
        assert os.path.realpath(folder).startswith(os.path.realpath(HERE) + "/broken-")
        with open(f"{folder}/{name}") as f:
            s = f.read()
        for old, new in edits:
            assert s.count(old) == 1, f"{what}: found {s.count(old)} times: {old[:50]!r}"
            s = s.replace(old, new)
        with open(f"{folder}/{name}", "w") as f:
            f.write(s)
        run = [f"{BASE}/check.py", folder, "--send", *PAGE] if kind == E else [f"{HERE}/{TRIES[kind]}", folder if kind != K else f"{d}/check.py"] if kind in TRIES else [f"{HERE}/with_radio.py", radio, folder, "--send", "--hz", "14200000"]
        if kind == C:
            run = [f"{HERE}/with_radio.py", radio, f"{BASE}/hamlib", "--send", "--hz", "14200000"]
        r = subprocess.run([*shlex.split(os.environ.get("RADIO_SANDBOX", "")), "timeout", "280", sys.executable, "-B", *run], stdin=subprocess.DEVNULL, capture_output=True, text=True,
                           env={**os.environ, "RADIO_PORT": str(4600 + number), **({"RADIO_CHECK": f"{d}/check.py"} if kind == C else {})})
    wrong = [ln.strip() for ln in r.stdout.splitlines() if "WRONG" in ln]
    if edits:
        good = r.returncode == 1 and wrong
    else:
        good = r.returncode == 0 and not wrong
    said = wrong[0][6:190].strip() if wrong else ((r.stderr or r.stdout).strip().splitlines() or ["nothing"])[-1][:160]
    print(f"{'found ' if good and edits else 'passes' if good else 'MISSED'} {kind}: {what} | exit {r.returncode}, {len(wrong)} wrong | {said}", flush=True)
    return good


def main():
    rows = [r for r in ROWS if not sys.argv[1:] or any(w in f"{r[0]}: {r[1]}" for w in sys.argv[1:])]
    if not os.environ.get("RADIO_SIM") and any(r[0] == S for r in rows):
        print("-- the rows for a simulated radio aren't run: RADIO_SIM names none")
        rows = [r for r in rows if r[0] != S]
    if any(r[0] in (A, C) for r in rows) and not check.units():
        print("-- the rows for units of their own aren't run: no systemd gives any here")
        rows = [r for r in rows if r[0] not in (A, C)]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        done = list(pool.map(one, range(len(rows)), rows))
    print(f"{sum(bool(g) for g in done)} of {len(done)} as they should be")
    return not all(done)


if __name__ == "__main__":
    sys.exit(main())
