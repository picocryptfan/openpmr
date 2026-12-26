#!/usr/bin/env python3
"""Test of tools/test-images.txt, the one list of test images: every firmware text of that kind is on it, the copies in
web/fwimage.js and pmr171/pmr171/fwupdate.py are the list, and every tool refuses each (tools/test-images-refused.sh).
Run: ~/Work/.venv/bin/python -I tools/test-test-images.py"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TEXT = re.compile(r'"(PMR171 [A-Z0-9 ]*TEST IMAGE)"')
fails = 0


def check(ok, what):
    global fails
    fails += not ok
    print("%s %s" % ("pass" if ok else "FAIL", what))


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
        return f.read()


lines = [ln for ln in read("tools/test-images.txt").splitlines() if ln and not ln.startswith("#")]
rows = [tuple(ln.split("\t")) for ln in lines]
check(all(len(r) == 2 and TEXT.fullmatch('"%s"' % r[0]) and r[1].startswith("the ") for r in rows), "each line: a text, a tab, what it is")
check(len({r[0] for r in rows}) == len(rows), "no text twice")
texts = {r[0] for r in rows}
for name in ("CRASH", "UNKNOWN BOARD", "VUHF BENCH", "DEV BIAS"):
    check("PMR171 %s TEST IMAGE" % name in texts, "%s is on the list" % name)

found = {}
for top in ("firmware", "uhsdr/mchf-eclipse"):
    for d, dirs, files in os.walk(os.path.join(ROOT, top)):
        dirs[:] = [x for x in dirs if x not in ("build", "test")]
        for f in files:
            if f.endswith((".c", ".h")):
                p = os.path.relpath(os.path.join(d, f), ROOT)
                for t in TEXT.findall(read(p)):
                    found[t] = p
check(len(found) >= 2, "the firmware's own texts found: %d" % len(found))
for t, p in sorted(found.items()):
    check(t in texts, "%s (%s) is on the list" % (t, p))

js = read("web/fwimage.js").split("const TEST_IMAGES = [", 1)[1].split("\n  ];", 1)[0]
check([tuple(x.replace("\\'", "'") for x in r) for r in re.findall(r"\['((?:[^'\\]|\\.)*)', '((?:[^'\\]|\\.)*)'\]", js)] == rows, "web/fwimage.js's copy")
sys.path.insert(0, os.path.join(ROOT, "pmr171"))
from pmr171 import fwupdate   # noqa: E402
check([(a.decode(), b) for a, b in fwupdate.TEST_IMAGES] == rows, "pmr171/pmr171/fwupdate.py's copy")

# the app's packages are built in a container that holds only what this script gives it: every file the app's own code takes in
build = read("tools/build-app-portable.sh")
taken = {os.path.normpath(os.path.join("app/src", x)) for f in sorted(os.listdir(os.path.join(ROOT, "app/src"))) if f.endswith(".rs") and not f.endswith("_tests.rs")
         for x in re.findall(r'include_(?:str|bytes)!\("([^"]+)"\)', read("app/src/" + f))}
check("tools/test-images.txt" in taken, "the app takes the list in when it is built")
for x in sorted(taken):
    check(x.startswith(("app/", "web/")) or "$ROOT/%s:/src/%s:ro" % (x, x) in build, "the packages' build has %s" % x)

r = subprocess.run([os.path.join(ROOT, "tools/test-images-refused.sh")], capture_output=True, text=True, stdin=subprocess.DEVNULL,
                   env=dict(os.environ, PY=sys.executable), timeout=300)
print(r.stdout.strip()[-1500:])
check(r.returncode == 0 and "%d images" % len(rows) in r.stdout, "every tool refuses each")
print("test images: %d failed" % fails)
sys.exit(1 if fails else 0)
