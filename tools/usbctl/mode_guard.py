#!/usr/bin/env python3
"""mode_guard: the watchdog of one mode_send.py run. mode_send.py starts it, never a person.

    mode_guard.py DIR PID START PORT STOPFILE NOTE LONGEST

A process of its own (a systemd unit), so what kills or stops the script doesn't reach it. It never opens the port while the
script lives: that would hold DTR up. It reads DIR/beat, which the script writes on every pass over its limits, and writes
DIR/life, which the script reads. It acts when a send's beat is SILENT_S old, a phase is over its longest time, the script
is gone in the middle of a send, or the script says it could not unkey the radio. Then: the script killed, every stop there is
until the radio reads receive twice running, TX lock on and read back. Only after that try the files and the radio's lock, and
beside the next tries, never before one: a stalled disk or a held lock can't hold the unkey up. The stop file is there from
before the key-up. Nothing else is put back. Exit 0 nothing to do or done, 1 not confirmed.
"""
from __future__ import annotations

import contextlib
import os
import select
import signal
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mode_send as M  # noqa: E402

SILENT_S = 1.5                   # the script writes its beat many times a second
REST_S = 300.0                   # between and after sends, TX lock on
OUT_S = M.UNKEY_S + 45.0         # the script's own unkey, and TX lock's three tries
WAITS = [0.2] * 5 + [1.0] * 9 + [10.0] * 36      # s after each try
OWN_END_S, DIE_S = 1.0, 0.5      # the script's own end after its last word; a killed one's, before the first try goes on


def why_act(beat, seen, gone, now, longest):
    """Why the guard has to act, "" when the run is over with nothing to do, None to go on. seen: [phase, since when]."""
    phase, t = beat
    if phase != seen[0]:
        seen[:] = [phase, now]
    if phase == "done" or gone and phase == "rest":
        return ""                                        # rest: TX lock was read back on, or never went off
    if phase == "over":
        return "the script could not confirm the unkey or TX lock"
    if gone:
        return "the script ended in the middle of a send"
    if phase != "rest" and now - t > SILENT_S:
        return f"no sign of life from the script for {now - t:.1f} s"
    if now - seen[1] > {"rest": REST_S, "send": longest}.get(phase, OUT_S):
        return f"the script was in its phase '{phase}' for over {now - seen[1]:.0f} s"
    return None


def end_script(fd, patience):
    """The script gone: by itself within patience s, else killed. Whether it is."""
    if select.select([fd], [], [], patience)[0]:
        return True
    with contextlib.suppress(OSError):
        signal.pidfd_send_signal(fd, signal.SIGKILL)
    return bool(select.select([fd], [], [], DIE_S)[0])


def attempt(path, log, done):
    """One try over a port of its own: the stops until two reads say receive, then TX lock on. done: {"off", "lock"}, and
    the s from done["t0"] to each, "off_s" and "lock_s"."""
    port = M.uc.RadioPort(path)
    try:
        with contextlib.suppress(Exception):
            M.hold_dtr(port)
        k = M.Link(M.uc.QuickPort(port), log, time.monotonic)
        end, runs = time.monotonic() + 8.0, 0
        greeted = False
        while runs < 2:
            if time.monotonic() > end:
                raise OSError("still transmitting")
            if not greeted:
                M.rx.hello(k, control=False)
                greeted = True
            for mtype, p in M.STOPS:
                k.send(mtype, p)
            w = M.uc.txl_words(k.request(M.uc.DIAG_GET, b"\x01\x00", {M.uc.DIAG}))
            runs = 0 if w[11] & 1 or k.state()["flags"] & 1 else runs + 1
        done.update(off=True, off_s=time.monotonic() - done["t0"])
        if k.request(M.T.CONTROL, b"\x01", {M.T.ACCESS}, 3.0)[0] != 2:
            raise OSError("control was not given")
        item = M.uc.ITEM + M.uc.TX_ITEMS["tx_lock"]
        k.item(item, 1)
        if k.item(item)[0] != 1:
            raise OSError("TX lock reads off")
        done.update(lock=True, lock_s=time.monotonic() - done["t0"])
        k.send(M.T.BYE)
    finally:
        port.close()


def act(why, fd, path, stop, note, waits=tuple(WAITS)):
    """The whole way out; (unkeyed, TX lock on, the last line)."""
    done, last, n = {"off": False, "lock": False, "t0": time.monotonic()}, "", 0

    def tell(text):
        for f in (stop, note):
            with contextlib.suppress(BaseException):
                M.write_whole(f, text + "\n")

    def hold():                                          # keeps other programs away while the tries go on
        with contextlib.suppress(BaseException):
            with M.rx.RL.hold("mode_guard", wait=sum(waits)):
                over.wait()
    over, beside = threading.Event(), []
    end_script(fd, OWN_END_S if why.startswith("the script could not") else 0.0)
    for n, wait in enumerate(waits, 1):
        try:
            attempt(path, M.NoLog(), done)
            break
        except BaseException as e:                       # noqa: BLE001  whatever fails, the next try goes on
            last = f"{type(e).__name__}: {str(e)[:80]}"
        if not beside:
            beside = [threading.Thread(target=hold, daemon=True), threading.Thread(
                target=tell, args=(f"mode_guard acts: {why}. Not confirmed yet: look at the radio",), daemon=True)]
            for b in beside:
                with contextlib.suppress(BaseException):
                    b.start()
        time.sleep(wait)
    over.set()
    off, lock = done["off"], done["lock"]
    ended = bool(select.select([fd], [], [], 0)[0])
    line = (f"mode_guard: {why}; the script {'is gone' if ended else 'COULD NOT BE ENDED'}; "
            f"{'unkeyed' if off else 'UNKEY NOT CONFIRMED: turn the radio off'}, "
            f"{'TX lock on' if lock else 'TX LOCK NOT CONFIRMED ON'}, try {n}"
            + (f", {done['off_s']:.2f} and {done['lock_s']:.2f} s after it acted" if "lock_s" in done else "") + ("" if lock else f" ({last})")
            + "; the rest is as the send left it, the FT8 station too")
    for b in beside[1:]:                                 # the first note never lands on the last one
        with contextlib.suppress(BaseException):
            b.join()
    tell(line)
    return off, lock, line


def main(argv):
    d, pid, start, path, stop, note, longest = argv
    for s in M.CATCH:
        signal.signal(s, signal.SIG_IGN)
    fd = os.pidfd_open(int(pid))
    if M.start_ticks(int(pid)) != start:
        print("mode_guard: that is not the script that started it")
        return 1
    beat = os.open(os.path.join(d, "beat"), os.O_RDONLY)
    life = os.open(os.path.join(d, "life"), os.O_WRONLY | os.O_CREAT, 0o600)
    got, seen, why = ("rest", M.boot()), ["", 0.0], None
    while why is None:
        M.put_beat(life, "watch")
        gone = bool(select.select([fd], [], [], 0.1)[0])
        got = M.get_beat(beat) or got                    # after `gone`: the script's last word counts
        why = why_act(got, seen, gone, M.boot(), float(longest))
    code = 0
    if why:
        off, lock, line = act(why, fd, path, stop, note)
        print(line, flush=True)
        code = 0 if off and lock else 1
    for f in ("beat", "life"):
        with contextlib.suppress(OSError):
            os.remove(os.path.join(d, f))
    with contextlib.suppress(OSError):
        os.rmdir(d)
    return code


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
