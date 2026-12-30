#!/usr/bin/env python3
"""The connector's way home from another network, in the sealed lab: ../../link/lab/far-lab.sh starts this for its rows con-*.

    away.py HOME-TEST CONNECTOR KIND FOLDER LOG-FOLDER

The home is the app without its window (road::tests::home_end) on the simulated radio, in the network `pc`; the device is the
connector, in the network `tab`. CONNECTOR is a copy built with `far::FAR` and `many::MANY` true, for this lab alone:
no other build of it opens this road. The pairing is made with the connector beside the home, as a person makes it at
home. The last line says how it went; 0 when nothing failed.
"""
import os
import pathlib
import subprocess
import sys
import threading
import time

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import sim_radio  # noqa: E402
from run import HOME, Home, Talk  # noqa: E402

BAD, SAID = [], []


def ok(yes, what):
    print(("ok     " if yes else "FAILED ") + what, flush=True)
    (SAID if yes else BAD).append(what)
    return yes


def ip(*words):
    subprocess.run(["ip", *words], check=True, stderr=subprocess.DEVNULL)


def sent():
    """Packets the device's programs have sent, by the lab's recorder. The system's own "nobody listens here" (ICMP) to words that
    were on their way isn't theirs."""
    t = subprocess.run(["ip", "netns", "exec", "tab", "iptables", "-nvxL", "known"], capture_output=True, text=True, check=True).stdout
    return sum(int(w[0]) for w in map(str.split, t.splitlines()[2:]) if w[3] not in ("icmp", "1"))


def move(i, old):
    """The device's network gets another address (far-lab.sh, hotspot-moves)."""
    new = f"36.51.100.{129 + i}"
    ip("-n", "mr", "addr", "add", new + "/32", "dev", "wan0")
    ip("-n", "mr", "addr", "del", old, "dev", "wan0")
    ip("-n", "mr", "route", "replace", "36.51.100.54", "dev", "wan0")
    ip("-n", "mr", "route", "replace", "default", "via", "36.51.100.54")
    return new + "/32"


class Device:
    def __init__(self, connector, folder, address):
        self.t0 = time.monotonic()
        self.c = Talk(connector, folder, {"road": HOME, "address": address, "code": ""}, inside=["ip", "netns", "exec", "tab"])

    def road(self, state, seconds, since=None):
        return self.c.wait(lambda m: m["type"] == "road" and m["state"] == state, seconds, self.t0 if since is None else since)

    def there(self, seconds, since=None):
        """Seconds until the radio answers over the line, or None."""
        since = self.t0 if since is None else since
        return time.monotonic() - since if self.c.radio(True, seconds, since) else None

    def works(self, hz):
        return self.c.ask(type="want", list=["meter"])["type"] == "done" and self.c.ask(type="tune", hz=hz)["type"] == "done" and bool(self.c.hz(hz))


def quiet(what):
    """Nothing goes on calling: what the device sends in 10 s, from half a second after its end."""
    time.sleep(0.5)
    was = sent()
    time.sleep(10)
    ok(sent() == was, f"{what}: {sent() - was} packets in the 10 s after")


def main(home_test, connector, kind, far, log):
    far = pathlib.Path(far)
    radio = sim_radio.Radio()
    threading.Thread(target=radio.run, daemon=True).start()
    start = far / "home.sh"
    start.write_text(f'#!/bin/sh\nexec ip netns exec pc env HOME_AWAY=1 FAR_LAB=home "{home_test}" "$@" > "{log}/home"\n')
    start.chmod(0o755)
    home = Home(str(start), radio.port, str(far / "home"), "0.0.0.0")
    c = Talk(connector, str(far / "device"), {"road": HOME, "address": f"127.0.0.1:{home.port}", "code": home.do("code")}, inside=["ip", "netns", "exec", "pc"])
    ok(bool(c.radio()), "paired at home")
    ok(c.wait(lambda m: m["type"] == "note", 0.1) is None, "and everything was kept")
    home.do("tune")
    home.do("away")
    ok(c.wait(lambda m: m["type"] == "radio" and not m.get("name"), 5) is not None and bool(c.radio()), "its line begins again, so it hears of the tick")
    c.end()
    address, folder = f"192.168.1.20:{home.port}", str(far / "device")
    time.sleep(2)
    if kind.endswith("-stop"):
        for after in (0.7, 4.0, 9.0):
            d = Device(connector, folder, address)
            if after > 2:
                d.road("looking", 5, d.t0 + 1.2)
            time.sleep(max(0.0, d.t0 + after - time.monotonic()))
            if d.c.radio(True, 0):
                print(f"it was there before {after} s: ended as a line")
            t0 = time.monotonic()
            if after == 4.0:
                d.c.p.stdin.close()  # Dashboard is gone
                code = d.c.p.wait(5)
            else:
                code = d.c.end()
            ok(code == 0 and time.monotonic() - t0 < 2.2, f"stopped {after} s in: its end took {time.monotonic() - t0:.1f} s, code {code}")
            quiet(f"stopped {after} s in")
    d = Device(connector, folder, address)
    took = d.there(220)  # after calls that were stopped it may take longer: home searches for one address once a minute
    way = d.road("there", 1)
    if not ok(took is not None and way and way["way"] == "away", f"a line from away after {took and round(took, 1)} s"):
        print(*d.c.got, sep="\n")
        return
    looks = [m for _, m in d.c.got if m["type"] == "road"]
    ok([(m["way"], m["state"]) for m in looks[:2]] == [("home", "looking"), ("away", "looking")] and (1.4 if kind.startswith("steady") else 0) < looks[1]["at"] - looks[0]["at"] < 2.5,
       f"at home first, {looks[1]['at'] - looks[0]['at']:.1f} s ahead")
    ok(d.works(7_020_000), "listens and tunes")
    ok(d.c.ask(type="send", press=1, on=True)["type"] == "refused", "does not send")
    if kind.endswith("-moves"):
        old = "36.51.100.2/24"
        for i in range(1, 4):
            time.sleep(10 + 2 * i)
            t0 = time.monotonic()
            old = move(i, old)
            gone = d.c.radio(False, 20, t0)
            lost = time.monotonic() - t0
            back = d.there(120, t0)
            ok(bool(gone) and back is not None and d.works(7_020_000 + 1000 * i), f"move {i}: the break noticed after {lost:.1f} s, back after {back and round(back, 1)} s")
    if kind.endswith("-closed"):
        time.sleep(5)
        t0 = time.monotonic()
        home.do("close")
        gone = d.c.radio(False, 10, t0)
        ok(bool(gone), f"noticed after the app at home closed: {gone and gone['why']}")
        time.sleep(max(0.0, t0 + 60 - time.monotonic()))
        ok(d.c.p.poll() is None and not d.c.radio(True, 0, t0), "it tries on, and there is no line")
        t1 = time.monotonic()
        home.do("open")
        back = d.there(200, t1)
        ok(back is not None and d.works(7_031_000), f"home open again after 60 s: back {back and round(back, 1)} s later, by itself")
    t0 = time.monotonic()
    ok(d.c.end() == 0, f"ended in {time.monotonic() - t0:.1f} s")
    quiet("after the line")
    home.end()


if __name__ == "__main__":
    try:
        main(*sys.argv[1:6])
    except Exception as e:  # the row ends with a word, whatever it was
        ok(False, f"{type(e).__name__}: {e}")
    print(f"{len(SAID)} right, {len(BAD)} failed" + "".join("; " + b for b in BAD if b) + " | " + "; ".join(s for s in SAID if any(w in s for w in ("after", "ahead", "took", "back"))), flush=True)
    os._exit(1 if BAD else 0)
