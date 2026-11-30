#!/usr/bin/env python3
"""Include order of every PMR-171 file in an image: no UHSDR header that uses bool after <stdbool.h>.

UHSDR's bool is int; <stdbool.h> makes it a 1-byte _Bool for what follows, so a
UHSDR header with bool in a struct read after it gets another layout than the
rest of the image (a prototype's bool argument too, so any use counts). uhsdr_types.h stops only the case where <stdbool.h> comes
before it; this checks the whole order, from gcc -H, per file.

usage: check-boolorder.py SRC OUT -- make args...   (the image's make, run with -B -n)
"""
import os, re, shlex, subprocess, sys

def commands(src, make_args):
    out = subprocess.run(["make", "-B", "-n", "-C", src] + make_args, capture_output=True, text=True,
                         stdin=subprocess.DEVNULL, timeout=600).stdout
    for line in out.splitlines():
        a = shlex.split(line) if " -c " in line and "-o " in line else []
        if not a or not a[0].endswith("gcc"): continue
        srcf = next((x for x in a if x.endswith(".c")), "")
        if "drivers/pmr171/" in srcf or "/firmware/" in srcf: yield a, srcf

def syntax_cmd(a, srcf, new_src=None):
    keep, skip = [], 0
    for x in a:
        if skip: skip -= 1; continue
        if x in ("-o", "-MT", "-MF"): skip = 1; continue
        if x in ("-MMD", "-MP", "-c"): continue
        keep.append(new_src if new_src and x == srcf else x)
    return keep + ["-fsyntax-only", "-H"]

def uses_bool(path):
    with open(path, errors="replace") as f:
        return re.search(r"\bbool\b", f.read()) is not None

def late_headers(src, cmd):
    r = subprocess.run(cmd, cwd=src, capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=120)
    if r.returncode: return None, r.stderr.strip().splitlines()[-1:]
    own, seen, late = os.path.realpath(os.path.join(src, "drivers/pmr171")), False, []
    for line in r.stderr.splitlines():
        m = re.match(r"^\.+ (.+)$", line)
        if not m: continue
        p = os.path.realpath(os.path.join(src, m.group(1)))
        if os.path.basename(p) == "stdbool.h": seen = True
        elif seen and p.startswith(os.path.realpath(src) + "/") and not p.startswith(own + "/") and p not in late \
                and uses_bool(p):
            late.append(p)
    return late, []

def main():
    src, out, make_args = sys.argv[1], sys.argv[2], sys.argv[4:]
    cmds = list(commands(src, make_args))
    if not cmds: print("bool order check FAIL: no PMR-171 compile commands"); return 1
    bad = 0
    for a, srcf in cmds:
        late, err = late_headers(src, syntax_cmd(a, srcf))
        if late is None: print(f"bool order check FAIL: {srcf} does not compile: {err}"); bad += 1
        elif late:
            print(f"bool order check FAIL: {srcf}: after <stdbool.h>: " + ", ".join(os.path.relpath(p, src) for p in late))
            bad += 1
    neg = os.path.join(out, "bool-order-neg.c")       # the negative case: stdbool.h between two UHSDR headers
    with open(neg, "w") as f:
        f.write('#include "uhsdr_types.h"\n#include <stdbool.h>\n#include "uhsdr_board.h"\n')
    a, srcf = next((c for c in cmds if "drivers/pmr171/" in c[1]), cmds[0])
    late, err = late_headers(src, syntax_cmd(a, srcf, neg))
    if not late or not any(p.endswith("/uhsdr_board.h") for p in late):
        print(f"bool order negative test FAIL: uhsdr_board.h after <stdbool.h> not found {err}"); bad += 1
    else:
        print("bool order negative test ok: finds uhsdr_board.h after <stdbool.h>")
    print(f"bool order check: {len(cmds)} PMR-171 files, {bad} failing")
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main())
