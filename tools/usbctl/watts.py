#!/usr/bin/env python3
"""watts.py: one band of the watts sheet, on usbctl.py's own key-up, watch and stop rules (as T2).
1. FM, 3 s over the link at about 5 W, so an outside automatic tuner matches: 3 tries at most, then the band is left.
2. CW key-downs of 5 s at the band's steps, 30 s apart, one line each: what the radio read, beside what is expected, with
   room for the reading of a meter. On 40 m an FM one at step 15 too, before step 20, the likeliest to trip.
The CW carrier: PTT by CAT with the port's DTR up, which is the radio's CW key while no link session holds the port
(CatDriver_CWKeyPressed), so every port opened here drops DTR as it closes. PTT over the link keys no carrier in CW.
Lifted from usbctl.py: its cap on a key-up (X_KEY_MAX_S, 5 s with every latency in, so 3.75 s held), to hold 5 s; and in
part 1 only, this computer's own SWR limit: the radio's SWR trip stays as set. The TX timer is set to 40 s, the backstop.
Any trip, SWR over 3, PA 50 C, supply under 11.5 V, a failed read, a failed unkey or the radio touched ends the command.
Called as usbctl.py is: watts.py T2 --elf ELF --run DIR --band 40m [--dry | --tx --reset] [--owner-watching] [--steps 10,fm15].
UREAL names the image's own usbctl.py (default: the one beside this). Exit: usbctl.py's (0 done, 1 no match or a failed
check, 2 stopped, 3 refused)."""
import argparse
import csv
import importlib.util
import os
import statistics
import struct
import sys
import time

# band: (Hz, the step of about 5 W for the tuner, ((mode, step, W on a range 1 radio at 12.0 V, W on a range 0 radio by its
# FM readings of 16 Dec 2026), ...)); None: no reading. docs/reports/power-steps-16dec.md; range 1 in CW, 24 Dec 2026 (#411)
# No 60 m: the tuner's FM key-up is wider than its channels.
BANDS = {"160m": (1910000, 8, (("cw", 8, 1.2, 6.9), ("cw", 20, 10, 17))),
         "80m": (3900000, 9, (("cw", 9, None, 5.0), ("cw", 12, 2.3, 7.0), ("cw", 20, 11, 20))),
         "40m": (7165000, 14, (("cw", 10, 1.1, 1.4), ("cw", 13, 4.1, 5.3), ("fm", 15, 4.1, 5.3), ("cw", 20, 15, 21))),
         "20m": (14200000, 14, (("cw", 12, 5.7, 4.8), ("cw", 20, 14, 21))),
         "17m": (18130000, 13, (("cw", 12, 5.9, 8.4), ("cw", 20, 17, 22))),
         "12m": (24950000, 13, (("cw", 10, 2.1, None), ("cw", 13, 8.0, None)))}
ALONE_W = 6.0           # with nobody watching: only the steps expected at about 5 W or under on both radios
TUNE_S, KEY_S, TIMER_S = 3.0, 5.0, 40
NO_CARRIER_W = 0.05     # keyed and no more than this read: no carrier (the lowest step here gives over 1 W)
LINK_FM, LINK_CW = 5, 2
COLS = ["utc", "band", "hz", "mode", "step", "expected_range1_w", "expected_range0_w", "radio_w", "radio_peak_w", "fwd_counts",
        "ref_counts", "peak_fwd_counts", "peak_ref_counts", "drive", "volts_before", "volts_keyed", "volts_low", "pa_c", "swr",
        "keyed_ms", "unkey_ms", "meter_w"]


def load(path):
    sys.path.insert(0, os.path.dirname(path))
    s = importlib.util.spec_from_file_location("usbctl", path)
    m = importlib.util.module_from_spec(s)
    sys.modules["usbctl"] = m
    s.loader.exec_module(m)
    return m


def options(argv):
    p = argparse.ArgumentParser(allow_abbrev=False)
    p.add_argument("row", choices=["T2"])
    for n in ("--elf", "--run"):
        p.add_argument(n, required=True)
    p.add_argument("--band", required=True, choices=list(BANDS))
    for n in ("--port", "--gap-file"):
        p.add_argument(n)
    p.add_argument("--steps", help="only these of the band's, as 10,fm15")
    p.add_argument("--sheet", help="a file each line is added to as it comes")
    for n in ("--dry", "--tx", "--reset", "--owner-watching"):
        p.add_argument(n, action="store_true")
    return p.parse_args(argv)


def key_downs(o):
    """The band's key-downs this run makes, or a text: why it may not start."""
    ups = BANDS[o.band][2]
    if o.dry == o.tx:
        return "one of --dry and --tx"
    if o.tx and not o.reset:
        return "--tx needs --reset, the last way to end a key-up"
    if o.steps:
        want = [s.strip().lower() for s in o.steps.split(",")]
        names = {("fm" if d[0] == "fm" else "") + str(d[1]): d for d in ups}
        if [s for s in want if s not in names] or len(set(want)) != len(want):
            return f"--steps {o.steps}: {o.band} has {', '.join(names)}, once each"
        ups = [d for n, d in names.items() if n in want]
    high = [d for d in ups if d[1] >= 20 or d[3] is None or max(d[2] or 0, d[3]) > ALONE_W]
    if o.tx and high and not o.owner_watching:
        return (f"{', '.join(f'{d[0]} step {d[1]}, ' + ('not measured' if d[3] is None else f'up to about {d[3]:g} W') for d in high)}: only with --owner-watching "
                "(the owner at the radio), or leave it out with --steps")
    return ups


class Watts:
    def __init__(self, m, o, ups):
        self.m, self.o, self.ups, self.tuning, self.track, self.gone = m, o, ups, False, [], False
        self.hz, self.tune_step, _ = BANDS[o.band]
        os.makedirs(o.run, exist_ok=True)
        self.file = open(os.path.join(o.run, "watts.csv"), "w", newline="", buffering=1)
        self.csv = csv.writer(self.file)
        self.csv.writerow(COLS)
        self.real = {n: getattr(m, n) for n in ("watch", "touch_moved", "X_KEY_MAX_S", "X_SWR_MAX", "X_TRY_S")}
        self.row_was = m.ROWS["T2"]
        m.ROWS["T2"], m.watch, m.touch_moved = self.row, self.watch, self.touch_moved

    def undo(self):
        for n, v in self.real.items():
            setattr(self.m, n, v)
        self.m.ROWS["T2"] = self.row_was
        self.file.close()

    # --- usbctl.py's functions, passed through
    def watch(self, ctx, msgs):
        """The link's pushes: usbctl.py stops at SWR 3 there; while the tuner matches, the radio's own trip decides."""
        keep = []
        for t, q in msgs:
            q = bytes(q)
            at = 12 if t == self.m.TX_STATE and len(q) >= 24 else 4 if t == self.m.T.METERS and len(q) >= 10 else None
            if self.tuning and at is not None and struct.unpack_from("<H", q, at)[0] > 300:
                q = q[:at] + struct.pack("<H", 300) + q[at + 2:]
            keep.append((t, q))
        return self.real["watch"](ctx, keep)

    def touch_moved(self, ctx, v, *x, **k):
        self.gone = v["txrx"] != 1 or bool(v["txl"][11] & (0xFF00 | self.m.TXL_LIMITS))
        if v.get("txrx") == 1:
            self.track.append((ctx.clock(), v.get("fwd"), v.get("swr"), v["volts"] / 100))
        return self.real["touch_moved"](ctx, v, *x, **k)

    # --- the run
    def say(self, text):
        print(f"WATTS {text}", file=self.ctx.out, flush=True)
        if self.o.sheet:
            with open(self.o.sheet, "a") as f:
                f.write(text + "\n")

    def set_up(self, mode, step):
        """The mode, then the frequency (CW's shift may move the dial), then the step (FM's top is lower), over the link;
        the TX timer; then T2's whole read-back, on CAT, the link and the probe."""
        m, ctx, a = self.m, self.ctx, self.ctx.a
        link = LINK_CW if mode == "cw" else LINK_FM
        a.mode, a.step = m.CAT_READS[m.LINK_TO_CAT[link]], step
        with ctx.link() as k:
            k.state_set(mode=link)
            k.state_set(hz=self.hz)
            k.state_set(step=step)
            got = m.valued(k.setting(m.TX_ITEMS["tx_timer"], TIMER_S))
        if got != TIMER_S:
            raise (m.Stop if ctx.x_keyups else m.Refused)(f"the TX timer read back {got}, not {TIMER_S} s")
        self.w0 = m.pre_key(ctx, lock_want=0)

    def up(self, mode, step, secs, wait, what):
        """One key-up with every check before and after it that T2 makes; x_keyup's figures."""
        m, ctx, a = self.m, self.ctx, self.ctx.a
        self.set_up(mode, step)
        a.secs = secs
        m.X_KEY_MAX_S = secs + m.X_UNKEY_S + m.watch_gap(a)      # x_hold then gives secs: our unkey ends it, the timer is behind
        m.gap_wait(ctx, wait)
        self.say(f"{self.o.band} now: {what}, {secs:.0f} s")
        self.track.clear()
        path = "cat" if mode == "cw" else "link"
        key, unkey, close, during, _ = m.t_path(ctx, path)

        def let_go():
            """After a trip the link has said PTT off already: waiting a second for it to say so again would hold the watch.
            close() sends the PTT off too, and the watch still has to read TX off."""
            close() if path == "link" and self.gone else unkey()
        r = m.x_keyup(ctx, a.hz, step, key=key, unkey=let_go, during=during, stop_first=close,
                      dmod=m.DMOD_CW if mode == "cw" else m.DMOD_FM, presses=1 if path == "cat" else None, how=f"{path}, {what}")
        if r["kind"] != "ok":
            return r
        good = m.t_off(ctx, path, r)
        after, _ = m.post_key(ctx, self.w0, hold_ms=int(m.x_hold(a) * 1000), tol_ms=m.T_TOL_MS)
        if not (good and after):
            raise m.Stop(f"{what}: a check after the key-up failed (the CSV names it)")
        if max([f or 0 for _, f, *_ in self.track], default=0) <= NO_CARRIER_W:
            raise m.Stop(f"{what}: keyed, but the radio read no carrier")
        return r

    def match(self):
        """The outside tuner's 3 s, X_TRIES tries at most; whether it holds a match."""
        m, wait = self.m, self.ctx.a.gap
        for i in range(1, m.X_TRIES + 1):
            self.tuning, m.X_SWR_MAX, m.X_TRY_S = True, 1e9, TUNE_S + 0.5
            try:
                r = self.up("fm", self.tune_step, TUNE_S, wait, f"FM step {self.tune_step} for the tuner, try {i} of {m.X_TRIES}")
            finally:
                self.tuning, m.X_SWR_MAX, m.X_TRY_S = False, self.real["X_SWR_MAX"], self.real["X_TRY_S"]
            if r["kind"] == "dry":
                return True
            swr = self.track[-1][2] if self.track else None
            if r["kind"] == "ok" and (swr is None or not r["swr_ok"]):
                raise m.Stop("the tuner's 3 s gave no SWR reading: the higher steps need one first")
            if r["kind"] == "ok" and swr <= m.X_SWR_MAX:
                self.say(f"{self.o.band} matched on try {i}: SWR {swr:.2f}")
                return True
            self.say(f"{self.o.band} try {i}: {r['why'] if r['kind'] != 'ok' else f'SWR {swr:.2f} at the end'}")
            wait = m.X_RETRY_WAIT_S if r["kind"] != "ok" else self.ctx.a.gap
        return False

    def record(self):
        """The radio's record of the key-up: 22 words on a TXL4 image, else the 15 every image has."""
        m, w = self.m, None
        try:
            w = self.ctx.probe._words("pmr171_txlast", 0, m.TXL_WORDS)
        except m.Stop:
            pass
        if w is None or len(w) < m.TXL_WORDS or w[0] != m.TXL_MAGIC:
            w = self.ctx.probe.txlast() + [0] * 7
        return w

    def line(self, mode, step, r1, r0, r):
        w, t0 = self.record(), self.track[0][0]
        lo, hi = (lambda x: x & 0xFFFF), (lambda x: x >> 16)
        watts = statistics.median([f or 0 for t, f, *_ in self.track if t - t0 >= 1.0] or [self.track[-1][1] or 0])
        fwd, ref = (lo(w[17]), hi(w[17])) if w[17] else (lo(w[14]), hi(w[14]))
        before = lo(w[20]) / 100 if w[20] else None
        keyed = hi(w[20]) / 100 if hi(w[21]) else statistics.median(v for *_, v in self.track)
        low = lo(w[21]) / 100 if hi(w[21]) else min(v for *_, v in self.track)
        swr = f"{self.track[-1][2]:.2f}" if r["swr_ok"] and self.track[-1][2] is not None else "not read"
        volt = "not read" if before is None else f"{before:.2f} V"
        self.csv.writerow([time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), self.o.band, self.hz, mode.upper(), step, r1, r0,
                           f"{watts:.2f}", f"{r['fwd']:.2f}", fwd, ref, lo(w[14]), hi(w[14]), f"{w[9] / 1000:.3f}",
                           "" if before is None else before, f"{keyed:.2f}", f"{low:.2f}", r["pa"], swr, w[3], f"{r['unkey_ms']:.0f}", ""])
        exp = f"{'not measured' if r1 is None else f'{r1:g}'} (range 1) / {'not measured' if r0 is None else f'{r0:g} W'} (range 0)"
        self.say(f"{self.o.band} {mode.upper()} step {step}: METER ____ W | expected {exp} | radio {watts:.2f} W | counts {fwd} fwd, "
                 f"{ref} ref | drive {w[9] / 1000:.3f} | {volt} before, {keyed:.2f} V keyed, {low:.2f} V low | PA {r['pa']} C | "
                 f"SWR {swr} | keyed {w[3] / 1000:.2f} s, TX read off {r['unkey_ms']:.0f} ms after the unkey")

    def row(self, ctx):
        self.ctx, dry, n = ctx, self.m.is_dry(ctx), 0
        self.say(f"{self.o.band} {time.strftime('%Y-%m-%d %H:%M:%SZ', time.gmtime())}, {self.hz} Hz, "
                 + ", ".join(f"{d[0].upper()} step {d[1]}" for d in self.ups) + (", dry: nothing keys" if dry else ""))
        real = ctx.open_as

        def drops_dtr(path):
            port = real(path)
            self.m.hupcl(port)
            return port
        ctx.open_as = drops_dtr
        try:
            self.m.t_keyed(ctx)                  # the image, the protections, what to put back, the first set-up
            if not self.match():
                self.say(f"{self.o.band}: NO MATCH after {self.m.X_TRIES} tries, the band is left; no CW was keyed")
                return False, f"{self.o.band}: no match after {self.m.X_TRIES} tries, the band is left"
            for mode, step, r1, r0 in self.ups:
                r = self.up(mode, step, KEY_S, ctx.a.gap, f"{mode.upper()} step {step}, " + ("watts not known" if r0 is None else f"up to about {r0:g} W"))
                if r["kind"] == "swr":
                    raise self.m.Stop(f"{mode.upper()} step {step}: {r['why']} after the match")
                n += 1
                if not dry:
                    self.line(mode, step, r1, r0, r)
        except (self.m.Stop, self.m.Refused) as e:
            self.say(f"{self.o.band} ENDED after {n} of {len(self.ups)} key-downs: {e}")
            raise
        return ctx.fails == 0, f"{self.o.band}: " + (f"dry: every check passed for {n} key-downs, nothing keyed" if dry else f"{n} key-downs, {self.file.name}")


def run(m, argv, **inject):
    o = options(argv)
    ups = key_downs(o)
    if isinstance(ups, str):
        print(f"WATTS refused: {ups}", file=inject.get("out", sys.stdout))
        return 3
    args = ["T2", "--elf", o.elf, "--run", o.run, "--paths", "link", "--mode", "6", "--hz", str(BANDS[o.band][0]),
            "--step", str(BANDS[o.band][1]), "--hold", "3", "--count", "1", "--gap", "30", "--tot", "60"]
    args += [x for n, x in ((o.dry, "--dry"), (o.tx, "--tx"), (o.reset, "--reset")) if n]
    args += [y for n, x in (("--port", o.port), ("--gap-file", o.gap_file)) if x for y in (n, x)]
    w = Watts(m, o, ups)
    try:
        return m.main(args, **inject)
    finally:
        w.undo()


if __name__ == "__main__":
    sys.exit(run(load(os.environ.get("UREAL") or os.path.join(os.path.dirname(os.path.abspath(__file__)), "usbctl.py")), sys.argv[1:]))
