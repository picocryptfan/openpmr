"""web/js8-words.js is what gen_web_words.py makes from the pinned JS8Call submodule (python3 -I -m pytest tools/js8)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_web_words as g  # noqa: E402


def test_the_committed_file_is_up_to_date():
    assert open(g.OUT, encoding='ascii', newline='').read() == g.text()[0]


def test_pack_keeps_every_word():
    words, _ = g.load()
    lines, at, fields, odd = g.pack(words)
    assert g.unpack(lines, at, fields, odd) == words
    assert all(len(x.split(' ')) == g.PER for x in lines[:-1])
