"""Somebody sets the computer's clock while a connector sends (a GPS does that at sea). A held key must go on for as long as it
is held, and end a second after its last repeat all the same. A copy that waits by the wall clock must fail here.
The clock of this computer stays as it is: only the connector sees another one, through a small library made here with cc.
It is the nearest thing to a suspend that a test can do without putting the computer to sleep. Usage: python3 clock.py"""
import json
import os
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE + "/..")
from check import Talk  # noqa: E402

SHIM = r"""
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
int clock_gettime(clockid_t id, struct timespec *t)
{
    static int (*real)(clockid_t, struct timespec *);
    if (!real) real = (int (*)(clockid_t, struct timespec *))dlsym(RTLD_NEXT, "clock_gettime");
    int r = real(id, t);
    if (r == 0 && id == CLOCK_REALTIME && getenv("CLOCK_STEP")) {
        FILE *f = fopen(getenv("CLOCK_STEP"), "r");
        long s = 0;
        if (f) { if (fscanf(f, "%ld", &s) != 1) s = 0; fclose(f); }
        t->tv_sec += s;
    }
    return r;
}
"""


def hold(c, press, seconds):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        c.say(type="send", press=press, on=True)
        time.sleep(0.25)


def main():
    bad = 0
    with tempfile.TemporaryDirectory() as d:
        with open(d + "/shim.c", "w") as f:
            f.write(SHIM)
        subprocess.run(["cc", "-shared", "-fPIC", "-o", d + "/shim.so", d + "/shim.c", "-ldl"], check=True)
        about = json.load(open(HERE + "/../example/connector.json"))
        text = open(HERE + "/../example/connector.py").read()
        assert "time.monotonic()" in text
        for what, source, right in (("the example", text, True), ("a copy that waits by the wall clock", text.replace("time.monotonic()", "time.time()"), False)):
            with open(d + "/connector.py", "w") as f:
                f.write(source)
            for step in (3600, -3600):
                step_file = d + "/step"
                with open(step_file, "w") as f:
                    f.write("0")
                os.environ.update(LD_PRELOAD=d + "/shim.so", CLOCK_STEP=step_file)
                c = Talk(d, about, {})
                del os.environ["LD_PRELOAD"], os.environ["CLOCK_STEP"]
                c.ask(type="tune", hz=7100000)
                before = c.last("state")["at"]
                c.ask(type="send", press=1, on=True)
                t = time.monotonic()
                hold(c, 1, 0.6)
                with open(step_file, "w") as f:
                    f.write(str(step))
                time.sleep(0.15)                # long enough for it to look at its clock before the next repeat
                hold(c, 1, 1.5)
                goes_on = not c.sending(False, 0.1, t)
                t = time.monotonic()
                with open(step_file, "w") as f:
                    f.write(str(2 * step))
                off = c.sending(False, 2, t)
                c.say(type="stop")
                c.ask(type="tune", hz=7101000)
                seen = abs(c.last("state")["at"] - before - 2 * step) < 60          # the connector did see the other clock
                c.end()
                ok = seen and (goes_on and bool(off)) is right
                bad += not ok
                print("  ok    " if ok else "  WRONG ", f"{what}, clock {step:+} s | sees it: {seen}, goes on while held: {goes_on}, ends after the last repeat: {bool(off)}")
    print(f"{bad} wrong")
    return bool(bad)


if __name__ == "__main__":
    sys.exit(main())
