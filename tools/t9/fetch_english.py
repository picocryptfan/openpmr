#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Writes tools/t9/english.txt, t9's English words in frequency order, from wordfreq's data.

Usage: python3 -I tools/t9/fetch_english.py LARGE_EN_MSGPACK_GZ [OUT]

The input is wordfreq/data/large_en.msgpack.gz from the wordfreq 3.1.1 wheel on PyPI
(wordfreq-3.1.1-py3-none-any.whl, sha256 4b1c6ecf...b97473). Only read here, never run.
The data is CC BY-SA 4.0; the attribution goes at the head of the output. Kept: lower case
letters only (no apostrophes, digits or accents), 1 to 15 letters, the one-letter words
only "a" and "i", and not in BLOCK (slurs and the commonest profanity: a word list for a
radio's text entry shouldn't offer them). Learned words still take anything typed.
"""
import gzip
import re
import sys

COUNT = 10000
BLOCK = set("""fuck fucking fucked fucker fuckin fucks shit shitty bitch bitches cunt cock dick
dicks pussy asshole bastard whore slut nigga nigger niggas fag faggot retard retarded twat
wank wanker porn porno cum tits boobs""".split())

HEADER = """# t9's English words, most common first: the first {n} that fit (see fetch_english.py).
# From wordfreq 3.1.1 (Robyn Speer, https://github.com/rspeer/wordfreq), its data
# large_en.msgpack.gz, licensed CC BY-SA 4.0 (https://creativecommons.org/licenses/by-sa/4.0/).
# wordfreq's English data draws on SUBTLEX-US and SUBTLEX-UK, OpenSubtitles 2018, Wikipedia,
# the Leeds Internet Corpus, Google Books Ngrams, Reddit, Twitter, NewsCrawl, GlobalVoices,
# ParaCrawl and the OSCAR corpus; see wordfreq's README for each one's terms.
# Changed: filtered and cut as fetch_english.py says. This list is CC BY-SA 4.0 too.
"""


def unpack(b, i):
    """A small msgpack reader: the types wordfreq's files use."""
    c = b[i]
    i += 1
    if c <= 0x7F:
        return c, i
    if c >= 0xE0:
        return c - 0x100, i
    if 0xA0 <= c <= 0xBF or c in (0xD9, 0xDA, 0xDB):
        if c <= 0xBF:
            n = c & 31
        else:
            w = {0xD9: 1, 0xDA: 2, 0xDB: 4}[c]
            n = int.from_bytes(b[i:i + w], "big")
            i += w
        return b[i:i + n].decode("utf-8"), i + n
    if 0x90 <= c <= 0x9F or c in (0xDC, 0xDD):
        if c <= 0x9F:
            n = c & 15
        else:
            w = 2 if c == 0xDC else 4
            n = int.from_bytes(b[i:i + w], "big")
            i += w
        out = []
        for _ in range(n):
            v, i = unpack(b, i)
            out.append(v)
        return out, i
    if 0x80 <= c <= 0x8F or c == 0xDE:
        if c <= 0x8F:
            n = c & 15
        else:
            n = int.from_bytes(b[i:i + 2], "big")
            i += 2
        out = {}
        for _ in range(n):
            k, i = unpack(b, i)
            v, i = unpack(b, i)
            out[k] = v
        return out, i
    if c in (0xCC, 0xCD, 0xCE):
        w = {0xCC: 1, 0xCD: 2, 0xCE: 4}[c]
        return int.from_bytes(b[i:i + w], "big"), i + w
    if c == 0xC0:
        return None, i
    if c in (0xC2, 0xC3):
        return c == 0xC3, i
    raise ValueError("msgpack type %#x at %d" % (c, i - 1))


def main():
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else "tools/t9/english.txt"
    data, _ = unpack(gzip.open(src).read(), 0)
    head, bins = data[0], data[1:]
    assert head.get("format") == "cB", head
    words, seen = [], set()
    ok = re.compile(r"[a-z]{1,15}\Z")
    for b in bins:  # bin i: the words at -i centibels, most common bin first
        for w in b:
            if w in seen or not ok.match(w) or w in BLOCK or (len(w) == 1 and w not in "ai"):
                continue
            seen.add(w)
            words.append(w)
            if len(words) == COUNT:
                break
        if len(words) == COUNT:
            break
    with open(out, "w") as f:
        f.write(HEADER.format(n=COUNT))
        f.write("\n".join(words) + "\n")
    print("%d words to %s" % (len(words), out))


if __name__ == "__main__":
    main()
