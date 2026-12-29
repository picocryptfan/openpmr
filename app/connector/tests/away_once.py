#!/usr/bin/env python3
"""The first test from away, in the sealed lab: ../../link/lab/far-lab.sh starts this for its rows once-*.

    away_once.py HOME-PROGRAM CONNECTOR KIND FOLDER LOG-FOLDER

Both ends are what the real run uses: away_test.py with openpmr-away-home in the network `pc`, and the finished connector in
the network `tab`, both built with the feature `away-test`. Neither knows a lookup node: they begin with the names, as a
real first run does. The device gets the text in place of an address and a code. The last line says how it went.
"""
import json
import os
import pathlib
import signal
import subprocess
import sys
import threading
import time

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import away  # noqa: E402
from away import ok  # noqa: E402
from run import HOME, Talk  # noqa: E402
import sim_radio  # noqa: E402


class AtHome:
    """away_test.py as the coordinator starts it; its lines, with the time each came."""

    def __init__(self, program, folder, log, *words, seconds=None):
        env = {**os.environ, "FAR_CARD": subprocess.run(["ip", "-n", "pc", "-o", "link", "show", "dev", "eth0"], capture_output=True, text=True, check=True).stdout.split(":")[0]}
        if seconds:
            env["AWAY_TEST_SECONDS"] = str(seconds)
        self.p = subprocess.Popen(["ip", "netns", "exec", "pc", "python3", str(HERE / "away_test.py"), program, "--folder", folder, "--minutes", "8", *words],
                                  stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, env=env)
        self.got, self.cond, self.log = [], threading.Condition(), log
        threading.Thread(target=self.read, daemon=True).start()
        self.text = None
        if "--again" not in words:
            at = self.wait(lambda s: "the text, once, until" in s, 20)
            assert at, self.got
            self.text = self.wait(lambda s: len(s) == 112 and " " not in s, 5)
            assert self.text, "no text"

    def read(self):
        for line in self.p.stdout:
            line = line.strip()
            with self.cond:
                self.got.append((time.monotonic(), line))
                self.cond.notify_all()
            with open(self.log, "a") as f:
                f.write(("(the text)" if len(line) == 112 and " " not in line else line) + "\n")

    def wait(self, test, seconds, since=0.0):
        end = time.monotonic() + seconds
        with self.cond:
            while True:
                for at, s in self.got:
                    if at >= since and test(s):
                        return s
                left = end - time.monotonic()
                if left <= 0:
                    return None
                self.cond.wait(left)

    def says(self, words, seconds=3, since=0.0):
        return self.wait(lambda s: words in s, seconds, since)

    def end(self):
        self.p.send_signal(signal.SIGTERM)
        return self.p.wait(15)


class Tablet(away.Device):
    """The connector with a text, or later with nothing, in place of an address and a code."""

    def __init__(self, connector, folder, text):
        self.t0 = time.monotonic()
        self.c = Talk(connector, folder, {"road": HOME, "address": "", "code": text}, inside=["ip", "netns", "exec", "tab"])

    def note(self, words, seconds):
        return self.c.wait(lambda m: m["type"] == "note" and words in m["text"], seconds, self.t0)


def hears(c, since):
    """The radio's sound arrives, 5 s of it, one frame after the other."""
    c.ask(type="want", list=["sound"])
    first = c.wait(lambda m: m["type"] == "sound", 8, since)
    time.sleep(5)
    n = sum(1 for at, m in c.got if at >= since and m["type"] == "sound")
    ok(bool(first) and n >= 40, f"the radio's sound arrives: {n} pieces in 5 s")


def netem(*what):
    """How the mobile network treats every packet from now on."""
    for f in ("wan0", "lan0"):
        subprocess.run(["tc", "-n", "mr", "qdisc", "replace", "dev", f, "root", "netem", *what], check=True)


TX_LOCK = 16553


def real(program, connector, far, log, device):
    """Home once more, with --real and no text, on a radio that is played here. It is a pseudo-terminal, as every radio in a test."""
    radio = sim_radio.Radio()
    threading.Thread(target=radio.run, daemon=True).start()
    rows, folder = sim_radio.ROWS, str(far / "home")

    def no(*what):
        r = subprocess.run(what, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30)
        return r.returncode, r.stdout + r.stderr
    script = ["python3", str(HERE / "away_test.py"), program, "--folder", folder, "--real", radio.port]
    rows[TX_LOCK][0] = 1
    n, said = no(*script)
    ok(n != 0 and "only with --again" in said, "a real radio is refused with a text")
    n, said = no(program, radio.port, folder, "8", "--real")
    ok(n == 1 and "only with --again" in said and "text" not in said.split("FAILED")[0].split("TEST BUILD")[-1], "by the program itself too")
    n, said = no(*script, "--again", "--minutes", "361")
    ok(n != 0 and "360" in said, "no longer than 6 hours")
    n, said = no(program, radio.port, folder, "361", "--again", "--real")
    ok(n == 1 and "360" in said, "by the program itself too (6 hours)")
    ok(not radio.log, "until then nothing was sent to the radio")
    n, said = no(program, radio.port, str(far), "8", "--again")
    ok(n == 1 and "away_test.py" in said, "another folder is refused")
    rows[TX_LOCK][0] = 0
    n, said = no(*script, "--again")
    ok(n == 1 and "TX lock is off" in said, "refused with TX lock off")
    rows[TX_LOCK][0], rows[16890][0] = 1, 1
    n, said = no(*script, "--again")
    ok(n == 1 and "VOX is on" in said, "refused with VOX on")
    rows[16890][0] = 0
    time.sleep(6)
    t0 = time.monotonic()
    n, said = no(*script, "--again", "--hours", "0.005")  # the script itself would wait 30 s more
    ok(n == 0 and "ends by itself" in said and 17 < time.monotonic() - t0 < 28, f"the program itself ends after the time it was given, 18 s: {time.monotonic() - t0:.1f}")
    time.sleep(6)
    home = AtHome(program, folder, f"{log}/home-real", "--again", "--real", radio.port, "--hours", "0")
    ok(bool(home.says("until it is stopped", 5)), "0 hours: until it is stopped")
    ok(bool(home.says("A REAL RADIO", 5)), "with TX lock on it begins")
    d = Tablet(connector, device, "")
    back = d.there(120)
    ok(back is not None and d.works(7_031_000) and bool(home.says("tuned to 7.031000 MHz")), f"no text: a line to that radio after {back and round(back, 1)} s, and it tunes")
    ok(d.c.ask(type="send", press=1, on=True)["type"] == "refused", "it does not send with it")
    hears(d.c, time.monotonic())
    t0 = time.monotonic()
    rows[TX_LOCK][0] = 0
    ok(home.p.wait(15) == 1 and bool(home.says("OVER: TX lock was switched off")), f"TX lock off ends it, {time.monotonic() - t0:.1f} s after")
    ok(bool(d.c.radio(False, 10, t0)), "and the line with it")
    kinds = {(k, bytes(b)) if k == sim_radio.PTT else k for _, k, b in radio.log}
    fine = {sim_radio.HELLO, sim_radio.BYE, sim_radio.PING, sim_radio.PONG, sim_radio.CONTROL, sim_radio.STATE_GET, sim_radio.STATE_SET, sim_radio.SUBSCRIBE, sim_radio.SET_GET, (sim_radio.PTT, b"\0")}
    ok(kinds <= fine, f"the radio got nothing else {kinds - fine or ''}")
    ok(d.c.end() == 0, "the device ended")
    rows[TX_LOCK][0] = 1
    time.sleep(6)
    home = AtHome(program, folder, f"{log}/home-gone", "--again", "--real", radio.port)
    ok(bool(home.says("ends by itself", 10)), "it begins once more")
    radio.gone = True
    ok(home.p.wait(15) == 1 and bool(home.says("OVER: the radio is gone")), "the radio's end ends it")


def then(program, connector):
    """The programs that are started the second time: of another build, when THEN_HOME or THEN_CONNECTOR names one."""
    return os.environ.get("THEN_HOME") or program, os.environ.get("THEN_CONNECTOR") or connector


def main(program, connector, kind, far, log):
    far = pathlib.Path(far)
    words = [w for w, on in (("--search", "hotspot" in kind), ("--round", kind.startswith("vpn"))) if on]
    late = kind.endswith("-late")
    night = kind.endswith("-midnight")
    if night:  # both ends' clocks say 23:59:20 now
        os.environ["FAR_CLOCK"] = str(86400 - 40 - int(time.time()) % 86400)
    home = AtHome(program, str(far / "home"), f"{log}/home", *words, seconds=20 if late else None)
    device = str(far / "device")
    os.makedirs(device, exist_ok=True)
    if late:
        ok(bool(home.says("the text is dead", 60)), "the text's time is over")
        time.sleep(8)
        d = Tablet(connector, device, home.text)
        n = d.note("no longer holds", 60)
        ok(bool(n) and d.c.p.wait(5) == 0, f"the device hears that the text is too old, after {time.monotonic() - d.t0:.1f} s")
        ok(not home.says("called", 1) and not home.says("paired", 1), "nobody was let in")
        ok(home.end() == 0, "home ended")
        return
    if night:
        ok(bool(home.says("ready", 38)), "home was there before midnight")
        time.sleep(max(0, 55 - (time.time() + int(os.environ["FAR_CLOCK"]) + 40) % 86400))
        ok(0 < (time.time() + int(os.environ["FAR_CLOCK"])) % 86400 < 60, "it is after midnight now")
    if kind == "steady":
        cut = Tablet(connector, str(far / "device-cut"), home.text[:-1])
        ended = cut.c.p.wait(10)
        time.sleep(0.3)
        said = [m["type"] for _, m in list(cut.c.got) if "isn't whole" in json.dumps(m)]
        ok(ended == 0 and said == ["note"], f"a text without its last letter is said to be cut short, once: {said}")
    d = Tablet(connector, device, home.text)
    paired = d.note("Paired with the computer at home", 220)
    took = time.monotonic() - d.t0
    if not ok(bool(paired), f"paired by the text after {took:.1f} s"):
        print(*home.got, *d.c.got, sep="\n")
        return
    there = d.there(220)
    if not ok(there is not None, f"a line from away after {there and round(there, 1)} s"):
        print(*home.got, *d.c.got, sep="\n")
        return
    ok(bool(home.says("paired: ")) and bool(home.says("line up: ")), "home says both: " + str(home.says("line up: "))[9:])
    ok(d.works(7_020_000) and bool(home.says("tuned to 7.020000 MHz")), "it tunes the pretended radio, and home says so")
    ok(d.c.ask(type="send", press=1, on=True)["type"] == "refused", "it does not send")
    hears(d.c, time.monotonic())
    if "hotspot" in kind:
        print("search: " + str(home.says("its port found by the search", 0.1)), flush=True)
    if kind.startswith("vpn"):
        ok("round the VPN: Past" in str(home.says("line up: ")), "round the VPN")
    if kind.endswith("-twice"):
        e = Tablet(connector, str(far / "other"), home.text)
        ok(bool(e.note("was used already", 60)) and e.c.p.wait(5) == 0, f"a second device hears that the text was used, after {time.monotonic() - e.t0:.1f} s")
        ok(d.works(7_025_000), "the first one's line goes on")
    if kind.endswith("-moves"):
        old = "36.51.100.2/24"
        for i in (1, 2):
            time.sleep(12)
            t0 = time.monotonic()
            old = away.move(i, old)
            gone = d.c.radio(False, 20, t0)
            back = d.there(120, t0)
            ok(bool(gone) and back is not None and d.works(7_020_000 + 1000 * i), f"move {i}: back after {back and round(back, 1)} s")
            ok(bool(home.says("back after", 3, t0)), "and home says so")
            t0 = time.monotonic()
            hears(d.c, t0)
    if kind.endswith("-gap"):
        # 20 s without any network, and another address after it (far-lab.sh, hotspot-gap)
        old = "36.51.100.2/24"
        for i in (1, 2):
            time.sleep(12)
            t0 = time.monotonic()
            netem("loss", "100%")
            time.sleep(20)
            old = away.move(i, old)
            netem(*"delay 80ms 20ms loss 1% limit 5000".split())
            t1 = time.monotonic()
            back = d.there(150, t1)
            ok(bool(d.c.radio(False, 0.1, t0)) and back is not None and d.works(7_020_000 + 1000 * i), f"gap {i}: back after {back and round(back, 1)} s")
            t0 = time.monotonic()
            hears(d.c, t0)
    if kind.endswith("-again"):
        # both programs end and start again: no text this time
        ok(d.c.end() == 0 and home.end() == 0, "both ended")
        program, connector = then(program, connector)
        home = AtHome(program, str(far / "home"), f"{log}/home", "--again", *words)
        d = Tablet(connector, device, "")
        back = d.there(120)
        ok(back is not None and d.works(7_031_000), f"both started again, no text: a line after {back and round(back, 1)} s")
    if kind.endswith("-real"):
        ok(d.c.end() == 0 and home.end() == 0, "both ended")
        real(*then(program, connector), far, log, device)
        away.quiet("after the line")
        return
    ok(d.c.end() == 0, "the device ended")
    ok(bool(home.says("line gone", 5)), "home says that the line is gone")
    away.quiet("after the line")
    ok(home.end() == 0 and bool(home.says("ended", 1)), "home ended")
    ok(not subprocess.run(["pgrep", "-f", "[o]penpmr-away-home"], capture_output=True, text=True).stdout, "and left no program behind")


if __name__ == "__main__":
    try:
        main(*sys.argv[1:6])
    except Exception as e:  # the row ends with a word, whatever it was
        ok(False, f"{type(e).__name__}: {e}")
    print(f"{len(away.SAID)} right, {len(away.BAD)} failed" + "".join("; " + b for b in away.BAD if b) + " | "
          + "; ".join(s for s in away.SAID if any(w in s for w in ("after", "back", "sound"))), flush=True)
    os._exit(1 if away.BAD else 0)
