#!/usr/bin/env python3
"""Writes web/js8-words.js, JS8Call's whole word list for the app, from the pinned JS8Call submodule: the words by
number (jsc_map.cpp) and the letter codes (varicode.cpp). The file is committed, so the page opens from disk and the
packages build without the submodule. Run it again after moving the submodule.
Usage (from anywhere): gen_web_words.py [--check]     --check: write nothing, exit 1 when the file isn't up to date"""
import hashlib
import json
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_tables  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
JS8 = ROOT + '/firmware/third_party/js8call'
OUT = ROOT + '/web/js8-words.js'
FULL = 262144
PER = 16                       # words a line; wordList() in web/js8.js
CHANGED = '2026-12-22'         # when this form of the list was made (GPLv3 section 5a); new when the submodule or the form changes

HEAD = """/* SPDX-License-Identifier: GPL-3.0-or-later
 * Made by tools/js8/gen_web_words.py from JS8Call (https://github.com/js8call/js8call, commit %s): do not edit.
 * JS8Call's word list (jsc_map.cpp) and letter codes (varicode.cpp), (C) 2018 Jordan Sherer, GNU General Public License
 * version 3 or later (LICENCE.md). Changed for OpenPMR on %s: put in the form below. web/js8.js reads it; the JS8 page loads it when it first opens.
 * lines: %d words a line, in number order, without the grids. grids: at that number, 100 squares for each pair of letters.
 * odd: the words that don't fit either ("_" holds their place). huff: letter codes, bits to character. */
"""


def load():
    """the 262,144 words by number, and the letter codes"""
    jm = open(JS8 + '/jsc_map.cpp', encoding='utf-8').read()
    words = [gen_tables.unesc(s) for s in re.findall(gen_tables.STR + r'\s*(?:/\*.*?\*/)?\s*,\s*\d+\s*,\s*\d+\s*\}', jm[jm.index('map['):])]
    assert len(words) == FULL, len(words)
    var = open(JS8 + '/varicode.cpp', encoding='utf-8').read()
    huff = {b: gen_tables.unesc(k) for k, b in re.findall(r'\{\s*' + gen_tables.STR + r'\s*,\s*"([01]+)"\s*\}', gen_tables.block(var, 'hufftable = {'))}
    assert huff and all(len(c) == 1 for c in huff.values()), 'letter codes'
    return words, huff


def pack(words):
    """(lines, first grid's number, the grids' letter pairs, odd words by number)"""
    at = words.index('AO00')
    fields = []
    while re.fullmatch('[A-R]{2}00', words[at + 100 * len(fields)]):
        fields.append(words[at + 100 * len(fields)][:2])
    odd = {at + i: words[at + i] for i in range(100 * len(fields)) if words[at + i] != '%s%02d' % (fields[i // 100], i % 100)}
    kept = []
    for i, w in enumerate(words):
        if at <= i < at + 100 * len(fields):
            continue
        if not re.fullmatch(r'[!-~]+', w) or re.search(r'[\\`$]', w):   # a space, a control or accented character, or a template literal's own
            odd[i] = w
            w = '_'
        kept.append(w)
    return [' '.join(kept[i:i + PER]) for i in range(0, len(kept), PER)], at, ''.join(fields), odd


def unpack(lines, at, fields, odd):
    """pack() backwards, as wordList() in web/js8.js reads it"""
    kept = ' '.join(lines).split(' ')
    out = kept[:at] + ['%s%02d' % (fields[f:f + 2], n) for f in range(0, len(fields), 2) for n in range(100)] + kept[at:]
    for i, w in odd.items():
        out[i] = w
    return out


def text():
    words, huff = load()
    lines, at, fields, odd = pack(words)
    assert unpack(lines, at, fields, odd) == words, 'the packed list differs'
    commit = subprocess.run(['git', '-C', JS8, 'rev-parse', 'HEAD'], check=True, capture_output=True, text=True).stdout.strip()
    js = HEAD % (commit, CHANGED, PER)
    js += '(function (root) {\n  const api = {\n  n: %d,\n' % len(words)
    js += '  huff: %s,\n' % json.dumps(huff)
    js += '  grids: { at: %d, fields: "%s" },\n' % (at, fields)
    js += '  odd: %s,\n' % json.dumps(dict(sorted(odd.items())))
    js += '  lines: `%s`,\n  };\n' % '\n'.join(lines)
    js += '  root.OprotoJs8Words = api;\n  if (typeof module !== \'undefined\' && module.exports) module.exports = api;\n'
    js += '})(typeof globalThis !== \'undefined\' ? globalThis : this);\n'
    return js, hashlib.sha256(b''.join(w.encode('latin-1') + b'\0' for w in words)).hexdigest(), len(odd)


def main():
    js, sha, odd = text()
    if '--check' in sys.argv:
        same = os.path.exists(OUT) and open(OUT, encoding='ascii', newline='').read() == js
        print('web/js8-words.js: ' + ('up to date' if same else 'NOT up to date, run tools/js8/gen_web_words.py'))
        sys.exit(0 if same else 1)
    with open(OUT, 'w', encoding='ascii', newline='') as f:
        f.write(js)
    print('web/js8-words.js: %d words, %d odd, %d bytes; words sha256 %s' % (FULL, odd, len(js), sha))


if __name__ == '__main__':
    main()
