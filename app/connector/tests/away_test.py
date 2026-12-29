#!/usr/bin/env python3
"""The computer at home in the first test from away: a pretended radio and the home's end, without a window.

    away_test.py PROGRAM [--minutes 45 | --hours N] [--round] [--search] [--again [--real PORT]] [--folder FOLDER]

PROGRAM is openpmr-away-home, a debug build with the feature `away-test`; no other program has any of this
(../../link/src/far/once.rs). Without --real it never has a real radio. It prints a text that pairs one device, once, within a quarter
of an hour, and then a line for each thing that happens; the times are UTC.

--round   the one line goes round a VPN on this computer; everything else stays in the VPN.
--search  this computer tries the ports of the device's address, when the device's network changes them (a phone's
          hotspot does): 100 a second, 35 s at most, one search a minute.
--again   no new text: the device of the run before may call.
--real    the radio at PORT in place of the pretended one, for the one device that was paired before and never for a text.
          It is refused unless the radio's TX lock is on and its CW beacon, APRS beacon, KISS TNC, VOX and PTT by USB RTS
          are off; the run ends when the lock isn't read as on any more. The device may listen and tune, never send.

It ends after --minutes (360 at the most) or --hours (0: not by itself), when the radio goes, on Ctrl-C, or when it is told to (SIGTERM). A run without --again first forgets the device of the run before.
Nothing is written outside FOLDER, which only you can read.
"""
import argparse
import os
import pathlib
import shutil
import signal
import subprocess
import sys
import threading

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import sim_radio  # noqa: E402

OURS = "away-test-folder"  # only a folder with this file in it is ever emptied


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("program")
    p.add_argument("--minutes", type=float, default=45)
    p.add_argument("--hours", type=float, help="in place of --minutes; 0: until it is stopped")
    p.add_argument("--round", action="store_true")
    p.add_argument("--search", action="store_true")
    p.add_argument("--again", action="store_true")
    p.add_argument("--real", metavar="PORT")
    p.add_argument("--folder", type=pathlib.Path, default=pathlib.Path.home() / ".local/state/openpmr/away-test/home")
    a = p.parse_args()
    if not 0 < a.minutes <= 360:
        p.error("--minutes: 360 at the most")
    if a.real and not a.again:
        p.error("--real only with --again: a device is paired on the pretended radio first")
    os.umask(0o077)
    if "org.openpmr.OpenPMR" in a.folder.absolute().parts + a.folder.resolve().parts:
        sys.exit(f"{a.folder} is the app's own: a device of this test must never be on its list")
    if a.folder.exists() and any(a.folder.iterdir()) and not (a.folder / OURS).exists():
        sys.exit(f"{a.folder} holds something else: name another folder")
    if not a.again and a.folder.exists():
        shutil.rmtree(a.folder)
    a.folder.mkdir(parents=True, exist_ok=True)
    (a.folder / OURS).touch()
    radio = None
    if not a.real:
        radio = sim_radio.Radio()
        threading.Thread(target=radio.run, daemon=True).start()
    words = [w for w, on in (("--round", a.round), ("--search", a.search), ("--again", a.again), ("--real", a.real)) if on]
    # a group of its own, so that Ctrl-C reaches this program alone, which then lets the other say its last word
    words += [f"--hours={a.hours}"] if a.hours is not None else []
    home = subprocess.Popen([a.program, radio.port if radio else a.real, str(a.folder), str(a.minutes), *words], stdin=subprocess.PIPE, start_new_session=True)
    for s in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP):
        signal.signal(s, lambda *_: home.stdin.close())
    try:
        most = a.minutes * 60 if a.hours is None else a.hours * 3600
        code = home.wait(most + 30 if most else None)
    except subprocess.TimeoutExpired:
        home.kill()
        code = home.wait()
    if radio:
        radio.gone = True
    if radio and any(k == sim_radio.PTT and body[:1] == b"\1" for _, k, body in radio.log):
        print("THE PRETENDED RADIO WAS KEYED: that must never happen", flush=True)
        code = 1
    sys.exit(code)


if __name__ == "__main__":
    main()
