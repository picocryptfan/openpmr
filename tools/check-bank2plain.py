#!/usr/bin/env python3
"""Where are the tables that can hold no address? Part of check 5 of tools/check-pmr171-layout.sh.

Check 5 takes a word in a data section that equals a function's address for that address. In a table of packed bits
such a word comes up by chance. This gives check 5 the places of the tables in tools/bank2-plain-tables.txt, whose
words it then passes over, and proves for each that its type can hold no address:

- its header names it once, comments apart, as an extern constant array of 8- or 16-bit integers. C has no constant
  that puts a 32-bit address into one of those, and the file that defines the table includes the header, so the
  compiler refuses another type there;
- the image has at most one object of that name, with a size.

Usage: python3 -I tools/check-bank2plain.py <list> <the output of nm -S> <the repository's folder>
Prints "at <first> <past the end>" for each table in the image, "bad <why>" for each entry that isn't proved. The place of
an entry that isn't proved is never printed. Ends 0, or 3 with a bad one.
"""
import os
import re
import sys

ONE = r"\w+\s*(?:\[[^\[\]]*\]\s*)+"
DECL = r"extern\s+const\s+u?int(?:8|16)_t\s+(?:%s,\s*)*%%s\s*(?:\[[^\[\]]*\]\s*)+(?:,\s*%s)*;" % (ONE, ONE)


def why_not(name, path):
    """What is wrong with the table's declaration in its header, or None."""
    try:
        with open(path, encoding="utf-8") as f:
            text = f.read()
    except OSError:
        return "no header %s" % path
    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S)
    n = len(re.findall(r"\b%s\b" % re.escape(name), text))
    if n != 1:
        return "named %d times in %s, not once" % (n, os.path.basename(path))
    if not re.search(r"(?:^|[;}\n])\s*" + DECL % re.escape(name), text):
        return "not an extern constant array of 8- or 16-bit integers in %s" % os.path.basename(path)
    return None


def main():
    lst, nm, root = sys.argv[1:4]
    objects, bad = {}, 0
    with open(nm, encoding="utf-8") as f:
        for line in f:
            p = line.split()
            if len(p) == 4:
                objects.setdefault(p[3], []).append((int(p[0], 16), int(p[1], 16)))
            elif len(p) == 3:                        # no size
                objects.setdefault(p[2], []).append((int(p[0], 16), 0))
    with open(lst, encoding="utf-8") as f:
        for line in f:
            entry, _, reason = line.partition("#")
            p = entry.split()
            if not p:
                continue
            if len(p) != 2 or not reason.strip():
                why = "not \"name header # why\""
            else:
                why = why_not(p[0], os.path.join(root, p[1]))
            at = objects.get(p[0], [])
            if why is None and len(at) > 1:
                why = "%d objects of that name in the image" % len(at)
            if why is None and at and at[0][1] == 0:
                why = "no size in the image"
            if why is not None:
                print("bad %s: %s" % (p[0], why))
                bad = 1
            elif at:
                print("at %d %d" % (at[0][0], at[0][0] + at[0][1]))
    return 3 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
