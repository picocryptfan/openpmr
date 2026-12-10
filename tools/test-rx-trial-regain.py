#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""usb-control: rx-trial.py's regain() opens the port again after a restart and asks for control by itself."""
import importlib.util, os, sys
spec = importlib.util.spec_from_file_location("rx_trial", os.path.join(os.path.dirname(__file__), "rx-trial.py"))
rx = importlib.util.module_from_spec(spec); spec.loader.exec_module(rx)
fails, t = 0, [0.0]
def check(c, what):
    global fails
    if not c: fails += 1; print("FAIL", what)
calls = []
def fake_hello(link, control=True, wait=5.0):
    calls.append(control)
    return {}
def opener_after(n):
    tries = [0]
    def op(path):
        tries[0] += 1
        if tries[0] <= n: raise OSError("no such device")
        return object()
    return op
rx.hello = fake_hello
clock, sleep = (lambda: t[0]), (lambda s: t.__setitem__(0, t[0] + s))
link, secs = rx.regain("/dev/null", None, cap=30.0, clock=clock, sleep=sleep, opener=opener_after(4))
check(calls == [True], "regain: HELLO with CONTROL once the port is back")
check(abs(secs - 4.0) < 0.01, f"regain: back after 4 s, got {secs}")
t[0], calls[:] = 0.0, []
try:
    rx.regain("/dev/null", None, cap=5.0, clock=clock, sleep=sleep, opener=opener_after(99)); check(False, "regain: gives up")
except rx.LinkLost:
    pass
check(calls == [], "regain: nothing asked while the port is gone")
print("rx-trial regain:", "FAILED" if fails else "ok")
sys.exit(fails != 0)
