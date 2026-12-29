#!/usr/bin/env python3
"""Which image the radio runs, over its USB cable: the first ELF named whose every sector's SHA-256 is the radio's own
(DIAG_GET section 3, which any image from 1.0-beta1-test.14 on answers). No ST-Link and no development image needed.

usbwhich.py [--port /dev/ttyACM0] ELF [ELF...]      prints it; exit 3: none of them, 1: the radio didn't answer
The name the image gives itself goes to stderr, and whether it is a development image (its RAM can be read over USB).
"""
import argparse
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import usbpeek as P  # noqa: E402


def runner():
    spec = importlib.util.spec_from_file_location("pmr171_run_which", os.path.join(HERE, "run.py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def main(argv=None):
    ap = argparse.ArgumentParser(prog="usbwhich.py")
    ap.add_argument("--port", default=os.environ.get("OPENPMR_SHARE") or "/dev/ttyACM0")
    ap.add_argument("elf", nargs="+")
    a = ap.parse_args(argv)
    R, U = runner(), P.usbctl()

    def load(elf):
        lo, _, segs = R.elf_image(elf)
        return lo, segs
    def named(name, peek):
        print("the radio calls itself %s%s" % (name or "nothing", ": a development image, never a release" if peek or name.endswith("-devpeek") else ""),
              file=sys.stderr)
    try:
        elf = P.which(a.port, a.elf, load, named=named)
    except (P.Refused, P.Failed, R.Refused, U.rx.Refused, U.LinkLost, OSError) as e:
        print("usbwhich: %s" % e, file=sys.stderr)
        return 1
    except U.RadioRefused as e:
        print("usbwhich: %s" % P.refusal(e), file=sys.stderr)
        return 1
    print(elf or "none of the %d ELFs is the radio's image" % len(a.elf))
    return 0 if elf else 3


if __name__ == "__main__":
    sys.exit(main())
