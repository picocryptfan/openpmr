#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""link-oddities: rx-trial.py's collect() pings when the link has sent nothing for 2 s, counted from the last
frame out, not from collect's own start. Short collects between other work (an SWD key press run as a
subprocess, about 1.5 s each, then collect 1.5 s) never pinged before, so the radio closed the idle session
after 5 s and the next request got ERROR 5, hello first (radio-sb-1 row 2, 22 Dec 2026)."""
import importlib.util, io, os, sys
spec = importlib.util.spec_from_file_location("rx_trial", os.path.join(os.path.dirname(__file__), "rx-trial.py"))
rx = importlib.util.module_from_spec(spec); spec.loader.exec_module(rx)
fails, t = 0, [0.0]
def check(c, what):
    global fails
    if not c: fails += 1; print("FAIL", what)

class FakePort:
    def __init__(self): self.out = []
    def read(self, timeout):
        t[0] += timeout
        return b""
    def write(self, data): self.out.append((t[0], data))

def outs(link):
    return [ts for ts, _ in link.port.out]

def new_link():
    t[0] = 0.0
    link = rx.Link(FakePort(), io.StringIO(), clock=lambda: t[0])
    link.send(rx.T.STATE_GET)
    return link

# radio-sb-1 row 2's shape: four key presses, each a 1.5 s subprocess and a 1.5 s collect, then wait 5
link = new_link()
for _ in range(4):
    t[0] += 1.5
    rx.collect(link, 1.5)
rx.collect(link, 5.0)
o = outs(link)
gap = max(b - a for a, b in zip(o, o[1:])) if len(o) > 1 else t[0]
check(len(o) > 1, f"collect: pings among short collects, sent {len(o)} frames")
check(gap < 5.0, f"collect: no idle gap of 5 s, longest {gap:.2f} s")

# a short collect right after a frame out sends nothing more
link = new_link()
rx.collect(link, 1.5)
check(len(outs(link)) == 1, f"collect: no ping within 2 s of the last frame, sent {len(outs(link)) - 1}")

# a long collect pings every 2 s from the last frame out
link = new_link()
rx.collect(link, 9.0)
o = outs(link)
check(len(o) == 5 and all(abs(b - a - 2.0) < 0.3 for a, b in zip(o, o[1:])), f"collect: a ping each 2 s, at {o}")

print("rx-trial collect:", "FAILED" if fails else "ok")
sys.exit(fails != 0)
