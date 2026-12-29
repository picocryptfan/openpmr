"""Runs check.py on a copy of the Hamlib connector with a radio that doesn't exist. Nothing here opens a real port.
Usage: python3 -I with_radio.py KIND FOLDER [more words for check.py]          RADIO_CHECK: another check.py than ours
  dummy    Hamlib's own made-up radio, through rigctl on a pipe. It forgets everything when rigctl ends.
  kept     the same radio inside a rigctld on this computer, reached through rigctl on a pipe (Hamlib's model 2): it stays
           keyed when a program that keyed it goes away, as a real radio does
  shared   the same, reached by its address: the way to share a radio
  sim, sim-shared   a simulated radio of your own: RADIO_SIM is a command that prints "pty /dev/pts/N", and RADIO_SIM_MODEL
           Hamlib's number for it. What it writes to its standard error about PTT is counted at the end."""
import contextlib
import ctypes
import os
import shlex
import signal
import socket
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = int(os.environ.get("RADIO_PORT") or 4599)


def alone():
    """In a sandbox (RADIO_SANDBOX), no real serial port may be in reach."""
    assert not os.environ.get("RADIO_SANDBOX") or not [d for d in os.listdir("/dev") if d.startswith(("ttyACM", "ttyUSB"))], "a real serial port is in reach"


def with_us():
    """Said in a program just before it starts: it is killed when the test is gone, however that ended (Linux)."""
    with contextlib.suppress(OSError, AttributeError):
        ctypes.CDLL(None).prctl(1, signal.SIGKILL)      # PR_SET_PDEATHSIG


def rigctld(*words, port=PORT):
    p = subprocess.Popen(["rigctld", "-T", "127.0.0.1", "-t", str(port), *(words or ("-m", "1"))], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, preexec_fn=with_us)
    for _ in range(80):
        with contextlib.suppress(OSError):
            socket.create_connection(("127.0.0.1", port), 1).close()
            return p
        time.sleep(0.1)
    raise SystemExit("rigctld did not start")


def simulated(log):
    """The simulated radio, and the words for Hamlib that reach it."""
    p = subprocess.Popen(shlex.split(os.environ["RADIO_SIM"]), stdout=subprocess.PIPE, stderr=log, text=True, preexec_fn=with_us)
    pty = p.stdout.readline().split()[1]
    assert pty.startswith("/dev/pts/"), pty
    return p, os.environ["RADIO_SIM_MODEL"], pty


def main():
    alone()
    kind, folder, more = sys.argv[1], sys.argv[2], sys.argv[3:]
    started, log = [], tempfile.TemporaryFile("w+")
    settings = {"dummy": {"model": "1"}, "kept": {"model": "2", "port": f"127.0.0.1:{PORT}"}, "shared": {"address": f"127.0.0.1:{PORT}"}}.get(kind)
    if kind.startswith("sim"):
        p, model, pty = simulated(log)
        started.append(p)
        settings = {"model": model, "port": pty, "speed": "115200"}
        if kind == "sim-shared":
            started.append(rigctld("-m", model, "-r", pty, "-s", "115200"))
            settings = {"address": f"127.0.0.1:{PORT}"}
    elif kind != "dummy":
        started.append(rigctld())
    words = [w for k, v in settings.items() for w in ("--set", f"{k}={v}")]
    code = subprocess.run([sys.executable, "-I", os.environ.get("RADIO_CHECK") or f"{HERE}/../check.py", folder, *words, *more], preexec_fn=with_us).returncode
    if kind.startswith("sim"):
        log.seek(0)
        ptt = [ln for ln in log.read().splitlines() if ln.startswith("PTT")]
        on = ["PTT 1 keyed" in x for x in ptt]
        print(f"simulated radio: it sent {sum(b and not a for a, b in zip([False, *on], on))} times, told to {sum(on)} times and to stop {on.count(False)} times; last: {ptt[-1][:70] if ptt else 'none'}")
    for p in reversed(started):
        p.kill()
    sys.exit(code)


if __name__ == "__main__":
    main()
