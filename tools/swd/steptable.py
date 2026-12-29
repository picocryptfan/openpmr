#!/usr/bin/env python3
"""The step table on one band (pa-safety §3 A), the owner at the radio reading their meter.
Usage: LINK_PORT=<port> steptable.py --owner-watching [--swr-skip-owner] FREQ_HZ STEP [STEP ...]
       (env KEY_S=5, GAP_S=35; ELF, default build/uhsdr/fw-i40h7-pmr171.elf in this repository;
       STEPTABLE_LOG, default steptable.log in the current folder)
--owner-watching is required: the owner is at the radio watching and agreed to these key-ups. Without it nothing
is keyed. --swr-skip-owner: the owner said at the radio to go on without an SWR reading on the run's first step
(as run.py tx-row), and only when that first STEP is power step 1 (picocryptfan's maintainer file: "at step 1");
every later step needs one. FREQ_HZ must be inside a Region 2 ham band. STEPs run 1 to 25, each higher than the one
before; KEY_S over 0 and at most 50 s, GAP_S over 0.
The whole run has the radio's Low power row on (lowpower.py), put back at the end, so an image with the tuner floor
drives at the step asked. link.py keys only at a step in use no higher than the one asked and watches the forward
watts; beside it pmr171_txlast is read over SWD while keyed, and a read that fails, a higher step or more watts than
the step may show (steplimit.py) sends link.py SIGTERM, which unkeys.
Per step: set the step over the link (link.py), check the state (FM, RX = TX = FREQ, the step), key KEY_S by the
link's PTT (it drops within 1 s if the repeats stop), read pmr171_txlast over SWD, log one record, then rest GAP_S
from the end of the key-up before the next step.
A key-up is KEY_S long only when the one before it, in the last 2 minutes, read an SWR under 1.5 on the radio's meter
at 2 W shown or more (tools/swr_rule.py); any other is a test key-up, off the air within 3 s. link.py keys none over
steplimit.test_step (about 5 W) and the run stops there: begin at that step or lower, and answer within the 2 minutes.
The owner's meter is the real limit (pa-safety §3: SWR 2.0 on the owner's meter): after each key-up that has a next
step, the script asks on its standard input for the owner's SWR reading of that key-up, as the coordinator relays it,
one line naming the step and the reading ("19 1.3" for step 19), and logs it beside the record's. Over 2.0, no
reading (a blank line, the input closed), not a reading (not "STEP SWR", the SWR not a number or under 1.0) or a
step other than the one just keyed (a line sent twice answering the next question too) stops the run, no later
step keyed.
Each key-up's record in the log holds link.py's whole output (every PTT_STATE with its time and reason) and says
plainly when the PTT request got no key-up.
Only a key-up that ended as the script asked lets the next step go. Any other end stops the whole run at once, no
later step keyed, with the reason in the log: link.py ending other than cleanly (a PTT off from the radio, the owner
pressing PTT, a refusal, a trip, no reply, the port closing, a time-out), the state wrong, no new key-up, TX frequency
or step wrong, any trip flag or trip reason in the record (flags & 0xFF1E), PA peak 60 C or more or a PA temperature
not known, no SWR reading (forward under the meter's 0.08 W floor before its scale, or no SWR in the record), our
peak SWR up more than 0.3 on the first step that had a reading, reflected over a ninth of forward, the record still
keyed after the hold, or a keyed time more than 1 s off KEY_S.
The ninth is the automatic backstop on the record's own figure: SWR 2 on the radio's figure, which is after the
radio's 0.1 x forward cut for the bridge's own leakage (meters_power_scaled), so about SWR 2.7 before that cut, still
under the trip's 3. It is not a true SWR; the owner's meter is the limit.
Through the rest, every POLL_S, and again just before each key-up, pmr171_txlast is read: a record not read, a key-up
not ours (the owner's PTT, or a restart) or the record keyed ends the run before the next step keys.
link.py gets SIGTERM if this script dies, and ends its hold with a PTT off."""
import ctypes
import os
import re
import signal
import struct
import subprocess
import sys
import tempfile
import time

S = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, S)
import lowpower  # noqa: E402
import steplimit  # noqa: E402
sys.path.insert(0, os.path.join(S, ".."))
import swr_rule as rule  # noqa: E402
W = os.path.normpath(os.path.join(S, "..", ".."))
LINK_TIMEOUT_S = 60
KEYED_READ_S = 6         # a pmr171_txlast read while keyed that takes longer is a failed one
TRIP_MASK = 0xFF1E      # meters.h METERS_TXL_*: watt, SWR, invalid SWR, heat; bits 8-15 the trip's reason
TEMP_NONE = -32768      # METERS_TXL_TEMP_NONE
KEYED = 0x1             # METERS_TXL_KEYED: keyed now
TXL_MAGICS = (0x54584C32, 0x54584C33, 0x54584C34)   # "TXL2"; "TXL3" and "TXL4" (pa-record-2) add words after these 14, not read here
FWD_FLOOR_W = 0.08      # meters.c: under this forward, before the meter scale, the radio has no SWR reading
REV_RATIO = 9          # reflected over 1/9 of forward on the record's own figure (SWR 2 there) stops the run
OWNER_SWR_MAX = rule.MOST     # pa-safety §3: the limit on the owner's meter
TEST_KEY_S = rule.SHORT_S - 0.3    # a key-up with no SWR reading under the rule's go before it: off the air within 3 s
POLL_S = 5.0            # pmr171_txlast read this often through the rest
KEY_TOL_S = 1.0         # keyed time allowed off KEY_S (the link's PTT drops within 1 s of its last repeat)
PTT_CAP_S = 50.0        # link.py's PTT_CAP
# txprotect.h txpr_reason_t, in order from TXPR_OK = 0
TRIP_REASONS = ("none", "VSWR_HIGH", "TOT", "HIGH_TEMP", "LOW_VOLTAGE", "HIGH_VOLTAGE", "NO_MODEL", "NO_BAND",
                "NO_TEMP", "NO_VOLTAGE", "BAD_SETTING", "NO_CLOCK", "NO_SWR", "TX_NOT_KNOWN", "TX_PATH_UNKNOWN",
                "WATT_HIGH", "PA_DUTY", "NO_POWER", "VU_LOW")   # txpr_reason_t, in order (test_link.py)
HAM_HZ = ((1800000, 2000000), (3500000, 4000000), (5330500, 5406500), (7000000, 7300000), (10100000, 10150000),
          (14000000, 14350000), (18068000, 18168000), (21000000, 21450000), (24890000, 24990000),
          (28000000, 29700000), (50000000, 54000000), (144000000, 148000000), (222000000, 225000000),
          (420000000, 450000000))   # Region 2, as tools/rx-trial.py
HF_TOP_HZ = 30000000     # the firmware leaves the counts curve off at V/UHF (txrows.py)
CURVE_SYM = "pmr171_meter_curve_live"   # meters.h: rest, a, b as floats; a 0 where the counts curve is not used
log = None
_curve = {}
_read = {}              # the last key-up's SWR as link.py read it: swr_rule.no_go's reading, less its frequency


def say(*a):
    line = time.strftime("%H:%M:%S", time.gmtime()) + " " + " ".join(map(str, a))
    print(line, flush=True)
    log.write(line + "\n")
    log.flush()


def _die_with_parent():
    """In link.py's process before it starts: SIGTERM when this script ends, so a kill here ends the hold."""
    try:
        ctypes.CDLL(None, use_errno=True).prctl(1, signal.SIGTERM)   # PR_SET_PDEATHSIG
    except (OSError, AttributeError):
        pass


def link(*args, watch=None):
    """(exit code, whole output); exit code None when link.py had to be stopped. watch: called over and over while
    link.py runs; the reason it returns stops link.py, whose exit unkeys, and ends the output."""
    if watch:
        return link_watched(args, watch)
    try:
        r = subprocess.run([sys.executable, os.path.join(S, "link.py")] + [str(a) for a in args],
                           capture_output=True, text=True, timeout=LINK_TIMEOUT_S, stdin=subprocess.DEVNULL,
                           preexec_fn=_die_with_parent)
        return r.returncode, r.stdout + r.stderr
    except subprocess.TimeoutExpired as e:
        part = "".join(x.decode(errors="replace") if isinstance(x, bytes) else x for x in (e.stdout, e.stderr) if x)
        return None, part + "link.py did not end within %d s and was stopped\n" % LINK_TIMEOUT_S


def link_watched(args, watch):
    with tempfile.TemporaryFile("w+") as f:
        p = subprocess.Popen([sys.executable, os.path.join(S, "link.py")] + [str(a) for a in args], stdout=f,
                             stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, preexec_fn=_die_with_parent)
        end, why = time.monotonic() + LINK_TIMEOUT_S, None
        try:
            while p.poll() is None and not why:
                why = watch()
                if time.monotonic() > end:
                    why = why or "it did not end within %d s" % LINK_TIMEOUT_S
            if p.poll() is not None:
                why = None        # it had ended by itself: main's own checks read the record
        finally:                  # a stop of this script too: the PTT is off before anything else is done
            if p.poll() is None:
                p.terminate()
                try:
                    p.wait(5)
                except subprocess.TimeoutExpired:
                    p.kill()      # the radio's PTT drops within 1 s of the last repeat
                    p.wait()
        f.seek(0)
        return p.returncode, f.read() + ("steptable.py stopped link.py: %s\n" % why if why else "")


def more_power(r, freq, step):
    """Why the record shows more power than the step asked, or None."""
    if r["step"] > step:
        return "the radio drives at step %d, not %d" % (r["step"], step)
    return steplimit.over(freq, step, r["fwd"] * 1000, r["scale"] * 100)


def keyed_watch(elf, freq, step, last_keyups):
    """link()'s watch for one key-up: pmr171_txlast, once it is this key-up's."""
    def watch():
        r = txlast(elf, KEYED_READ_S)
        if not r:
            return "pmr171_txlast not read while keyed"
        return more_power(r, freq, step) if r["keyups"] != last_keyups else None
    return watch


def symbol(elf, sym, n, timeout):
    """(the symbol's words, run.py's output); no words when the read failed or ran out of time."""
    try:
        r = subprocess.run([sys.executable, "tools/swd/run.py", "symbol", elf, "--sym", sym, "--words", str(n)],
                           cwd=W, capture_output=True, text=True, timeout=timeout, stdin=subprocess.DEVNULL)
    except subprocess.TimeoutExpired:
        return [], ""
    words = []
    for line in r.stdout.splitlines():
        m = re.match(r"^\+0[0-9a-f]+: (.*)$", line)
        if m:
            words += [int(x, 16) for x in m.group(1).split()]
    return words, r.stdout + (r.stderr or "")


def curve_used(elf, timeout):
    """The image shows forward power from a counts curve, so its record's watts are not scaled (meters.c); None when
    that is not known. Read once, by the first read of the record, before any key-up."""
    if elf not in _curve:
        w, out = symbol(elf, CURVE_SYM, 3, timeout)
        if len(w) >= 3:
            _curve[elf] = struct.unpack("<f", struct.pack("<I", w[1]))[0] > 0
        elif "has no %s symbol" % CURVE_SYM in out:
            _curve[elf] = False
    return _curve.get(elf)


def txlast(elf, timeout=90):
    words, _ = symbol(elf, "pmr171_txlast", 14, timeout)
    if len(words) < 14 or words[0] not in TXL_MAGICS:
        return None
    curve = curve_used(elf, timeout)
    if curve is None:
        return None
    s16 = lambda v: v - 0x10000 if v & 0x8000 else v
    scale = words[10] >> 16     # the meter scale x100; meters_power_scaled takes x1 outside 50 to 5000
    return dict(keyups=words[1], tx_hz=words[2], keyed_ms=words[3], fwd=words[4] / 1000, rev=words[5] / 1000,
                swr=words[6] / 100, step=words[7], flags=words[11], t_key=s16(words[12] & 0xFFFF),
                t_peak=s16(words[12] >> 16), t_un=s16(words[13] & 0xFFFF),
                scale=scale / 100 if 50 <= scale <= 5000 and not (curve and words[2] < HF_TOP_HZ) else 1.0)


def ptt_record(step, key_s, watch=None, read=()):
    """Key by link.py and log its whole output as this key-up's record. read: link.py's READING, when one stands.
    Returns (keyed, why): keyed True when the radio reported on; why None when the hold ended as asked
    (link.py exit 0), else why it didn't."""
    code, out = link("ptt", key_s, step, *read, watch=watch)
    say("step %d: link.py ptt %s, its output:" % (step, "exit %d" % code if code is not None else "stopped"))
    for line in out.rstrip("\n").splitlines():
        say("  | " + line)
    _read.clear()
    m = re.search(r"^SWR while keyed (\d+\.\d+) at (\d+\.\d+) W$", out, re.M)
    if m and code == 0:
        _read.update(swr=float(m[1]), watts=float(m[2]), t=time.time())
    off = [line for line in out.splitlines() if line.startswith(("radio reports PTT off", "no PTT_STATE",
                                                                  "no HELLO_ACK", "port closed", "link.py did not",
                                                                  "not keyed: ", "hold ended", "steptable.py stopped"))]
    why = None if code == 0 else "link.py ptt %s (%s)" % ("exit %d" % code if code is not None else "stopped",
                                                           off[-1] if off else "not a clean end of the hold")
    if any(line.startswith("PTT_STATE on") for line in out.splitlines()):
        return True, why
    say("step %d: the PTT request got NO key-up (%s)" % (step, off[-1] if off else "the radio never reported PTT on"))
    return False, why or "the radio never reported PTT on"


def swr_read(r):
    """The record has an SWR reading: forward at or over the meter's floor, before its scale, and an SWR in it."""
    return r["fwd"] / r["scale"] >= FWD_FLOOR_W and r["swr"] >= 1.0


def idle_check(elf, last_keyups):
    """Why the radio isn't as the last key-up left it, None when it is: read through the rest and just before each
    key-up, so the owner's PTT, a restart or a key-up still on ends the run before the next step keys."""
    r = txlast(elf)
    if not r:
        return "pmr171_txlast not read"
    if r["keyups"] != last_keyups:
        return "key-ups %d, not %d: a key-up not ours (the owner's PTT?) or a restart" % (r["keyups"], last_keyups)
    if r["flags"] & KEYED:
        return "the record says keyed now (flags 0x%x)" % r["flags"]
    return None


def stop_reasons(r, freq, step, base_swr, key_s, need_swr=True):
    why = []
    if r["tx_hz"] != freq:
        why.append("TX at %d Hz, not %d" % (r["tx_hz"], freq))
    if r["step"] != step:
        why.append("step at peak %d, not %d" % (r["step"], step))
    elif more_power(r, freq, step):
        why.append(more_power(r, freq, step))
    if r["flags"] & TRIP_MASK:
        reason = (r["flags"] >> 8) & 0xFF
        why.append("trip flags 0x%x, reason %d (%s)" % (r["flags"], reason, TRIP_REASONS[reason]
                                                         if reason < len(TRIP_REASONS) else "unknown"))
    if TEMP_NONE in (r["t_key"], r["t_peak"], r["t_un"]):
        why.append("PA temperature not known")
    elif r["t_peak"] >= 60:
        why.append("PA peak %d C" % r["t_peak"])
    if r["flags"] & KEYED:
        why.append("the record still says keyed after the hold (KEYED, flags 0x%x)" % r["flags"])
    if abs(r["keyed_ms"] - key_s * 1000) > KEY_TOL_S * 1000:
        why.append("keyed %d ms, more than %.0f s off the %.1f s asked" % (r["keyed_ms"], KEY_TOL_S, key_s))
    fwd_x1 = r["fwd"] / r["scale"]
    if need_swr and not swr_read(r):
        why.append("no SWR reading: forward %.3f W before the meter scale (the floor is %.2f W), SWR %.2f in the "
                   "record" % (fwd_x1, FWD_FLOOR_W, r["swr"]))
    if base_swr is not None and r["swr"] > base_swr + 0.3:
        why.append("peak SWR %.2f, up more than 0.3 on the first reading's %.2f" % (r["swr"], base_swr))
    if fwd_x1 >= FWD_FLOOR_W and r["rev"] * REV_RATIO > r["fwd"]:
        why.append("reflected %.3f W of %.2f W forward, over a ninth: over SWR 2 on the radio's own figure"
                   % (r["rev"], r["fwd"]))
    return why


def ask(prompt):
    """One line from standard input, None when it is closed."""
    print(prompt, flush=True)
    line = sys.stdin.readline()
    return line.strip() if line else None


def owner_swr(step, r):
    """Ask for the owner's SWR reading of this step's key-up and log it beside the record's.
    Returns None when the run may go on, else why it may not."""
    text = ask("step %d: the owner's SWR reading on their meter for this key-up, as \"%d SWR\" (blank for none):"
               % (step, step))
    parts = text.split() if text else []
    named, v = None, None
    try:
        named = int(parts[0]) if len(parts) == 2 else None
        v = float(parts[1]) if named is not None else None
    except ValueError:
        v = None
    say("step %d: SWR on the owner's meter %s, the record's %.2f" % (step, "%.2f" % v if v is not None and named == step
                                                                     else "none (%r)" % text, r["swr"]))
    if named is not None and named != step:
        return "the owner's reading names step %d, not step %d (%r): a line meant for another step" % (named, step, text)
    if v is None or not v >= 1.0:
        return "no SWR reading from the owner's meter as \"%d SWR\" (%r)" % (step, text)
    if v > OWNER_SWR_MAX:
        return "SWR %.2f on the owner's meter, over %.1f" % (v, OWNER_SWR_MAX)
    return None


def main(argv):
    global log
    args = [a for a in argv[1:] if a not in ("--owner-watching", "--swr-skip-owner")]
    if "--owner-watching" not in argv[1:]:
        sys.exit("steptable.py keys the radio: it needs --owner-watching, the owner at the radio watching")
    skip_swr = "--swr-skip-owner" in argv[1:]
    freq = int(args[0])
    steps = [int(x) for x in args[1:]]
    if not any(lo <= freq <= hi for lo, hi in HAM_HZ):
        sys.exit("%d Hz is outside the Region 2 ham bands: nothing keyed" % freq)
    key_s, gap_s = float(os.environ.get("KEY_S", "5")), float(os.environ.get("GAP_S", "35"))
    if not steps or any(not 1 <= s <= 25 for s in steps) or any(b <= a for a, b in zip(steps, steps[1:])):
        sys.exit("steps %s: each 1 to 25 and higher than the one before: nothing keyed" % steps)
    if skip_swr and steps[0] != 1:
        sys.exit("--swr-skip-owner covers power step 1 only, and the first step is %d: nothing keyed" % steps[0])
    if not 0 < key_s <= PTT_CAP_S or not gap_s > 0:
        sys.exit("KEY_S %g must be over 0 and at most %.0f s, GAP_S %g over 0: nothing keyed"
                 % (key_s, PTT_CAP_S, gap_s))
    port = os.environ.get("LINK_PORT")
    if not port:
        sys.exit("LINK_PORT is not set: nothing keyed")
    elf = os.environ.get("ELF", os.path.join(W, "build", "uhsdr", "fw-i40h7-pmr171.elf"))
    log = open(os.environ.get("STEPTABLE_LOG", "steptable.log"), "a")
    first = txlast(elf)
    if not first:
        sys.exit("txlast not read")
    t0_temp, last_keyups = first["t_un"], first["keyups"]
    say("band at %d Hz, steps %s, PA %d C, key-ups so far %d" % (freq, steps, t0_temp, last_keyups))
    try:
        with lowpower.LowPower(port, "steptable", say) as low:
            low.steps_only()
            run_steps(elf, freq, steps, key_s, gap_s, skip_swr, last_keyups)
    except lowpower.Failed as e:
        say("%s: nothing keyed" % e)
        sys.exit(8)
    if low.lost:
        sys.exit(8)
    say("band done")


def run_steps(elf, freq, steps, key_s, gap_s, skip_swr, last_keyups):
    base_swr = None
    _read.clear()
    for i, step in enumerate(steps):
        code, out = link("step", step)
        m = re.search(r"'rx_hz': (\d+), 'tx_hz': (\d+), 'mode': (\d+).*'power_step': (\d+)", out)
        if code != 0 or not m or int(m.group(1)) != freq or int(m.group(2)) != freq or m.group(3) != "5" \
                or int(m.group(4)) != step:
            say("state wrong before step %d (link.py step %s), stopping: %s" % (
                step, "exit %d" % code if code is not None else "stopped", out.strip()[-200:]))
            sys.exit(2)
        why = idle_check(elf, last_keyups)
        if why:
            say("before step %d's key-up: %s, stopping, no later step keyed" % (step, why))
            sys.exit(6)
        why = rule.no_go(dict(_read, hz=freq) if _read else None, freq, time.time())
        secs = min(key_s, TEST_KEY_S) if why else key_s
        say("step %d: keying %.1f s%s" % (step, secs, ", a test key-up: " + why if why else ""))
        read = () if why else ("%.2f,%.1f,%d,%d" % (_read["swr"], _read["watts"], freq, _read["t"]),)
        keyed, ended = ptt_record(step, secs, keyed_watch(elf, freq, step, last_keyups), read)
        t_end = time.time()
        r = txlast(elf)
        if not r or r["keyups"] != last_keyups + 1:
            say("step %d: no new key-up read, stopping, no later step keyed (%s)" % (step, r))
            sys.exit(3)
        last_keyups = r["keyups"]
        say("step %d: keyed %d ms at %d Hz, ours %.2f W fwd %.2f W ref SWR %.2f, step at peak %d, flags 0x%x, "
            "PA %d/%d/%d C" % (step, r["keyed_ms"], r["tx_hz"], r["fwd"], r["rev"], r["swr"], r["step"], r["flags"],
                               r["t_key"], r["t_peak"], r["t_un"]))
        why = stop_reasons(r, freq, step, base_swr, secs, not (skip_swr and i == 0))
        if why:
            say("stop rule met at step %d, stopping, no later step keyed: %s" % (step, "; ".join(why)))
            sys.exit(4)
        if ended:
            say("step %d: the key-up did not end as asked, stopping, no later step keyed: %s" % (step, ended))
            sys.exit(5)
        if base_swr is None and swr_read(r):
            base_swr = r["swr"]
        if i + 1 < len(steps):
            why = owner_swr(step, r)
            if why:
                say("before step %d: %s, stopping, no later step keyed" % (steps[i + 1], why))
                sys.exit(7)
        while i + 1 < len(steps):       # the rest, from the end of the key-up, watched
            why = idle_check(elf, last_keyups)
            if why:
                say("in the rest after step %d: %s, stopping, no later step keyed" % (step, why))
                sys.exit(6)
            left = gap_s - (time.time() - t_end)
            if left <= 0:
                break
            time.sleep(min(left, POLL_S))


if __name__ == "__main__":
    main(sys.argv)
