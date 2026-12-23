"""js8_pick.py against the list itself and against what test_js8_words.c pins for the radio's own code."""
import os
import re
import sys

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_tables  # noqa: E402
import js8_pick as P  # noqa: E402
import js8_words  # noqa: E402


@pytest.fixture(scope='module')
def words():
    return P.load()


@pytest.fixture(scope='module')
def corpora(words):
    return {name: P.corpus(words, name) for name in P.CORPORA}


def test_grid_rule_every_index(words):
    """both ways over all 262,144 entries: every grid but RR73, and nothing that isn't a grid"""
    grids = 0
    for i, w in enumerate(words):
        if P.GRID.match(w) and w != 'RR73':
            assert P.grid_word(i) == w and P.grid_index(w) == i
            grids += 1
        else:
            assert P.grid_word(i) is None and P.grid_index(w) is None
    assert grids == 17868 and words.index('RR73') == 217


def test_grid_rule_every_grid(words):
    """over all 32,400 grids: an index only where the list has that grid"""
    have = set(words)
    for a in 'ABCDEFGHIJKLMNOPQR':
        for b in 'ABCDEFGHIJKLMNOPQR':
            for n in range(100):
                g = '%s%s%02d' % (a, b, n)
                assert (P.grid_index(g) is not None) == (g in have and g != 'RR73'), g


def test_frames_read_back_whole(corpora):
    """the full list reads every corpus line back from JS8Call's frames, as the app would"""
    for c in corpora.values():
        for ln, pcs in zip(*c):
            assert ''.join(t + ' ' * s for _, s, t in pcs).rstrip() == ln.upper().rstrip()


def test_today_matches_the_c_pins(words, corpora):
    c = open(P.ROOT + '/firmware/test/test_js8_words.c', encoding='utf-8').read()
    cap = int(re.search(r'#define PIN_CAP (\d+)', c).group(1))
    keep = gen_tables.read_keep(js8_words.KEEP)
    assert len(keep) == cap and not any(P.grid_word(i) for i in keep)
    for name, (ls, sent) in corpora.items():
        lines, marks = map(int, re.search(name + r'_full\.txt", .*, (\d+), (\d+) \},', c).groups())
        r = P.score(ls, sent, js8_words.kinds(ls, set(words)), js8_words.held('radio'))
        assert (r[0], r[3]) == (lines, marks), name


def test_forms():
    """the usual forms by rule: spelling, doubled letters and the other side's spelling"""
    def f(w, kind, how=''):
        return {x for x, _ in P.forms(w, kind, how)}
    assert f('BATTERY', 'n') == {'BATTERY', 'BATTERIES'} and f('KNIFE', 'n') == {'KNIFE', 'KNIVES'} and f('FISHERMAN', 'n') == {'FISHERMAN', 'FISHERMEN'}
    assert {'STOPS', 'STOPPED', 'STOPPING'} <= f('STOP', 'v') and {'TRIES', 'TRIED', 'TRYING'} <= f('TRY', 'v')
    assert {'TIED', 'TYING'} <= f('TIE', 'v') and {'HOPED', 'HOPING'} <= f('HOPE', 'v') and 'NEEDING' in f('NEED', 'v')
    assert {'ADMITTED', 'ADMITTING'} <= f('ADMIT', 'v', '*') and {'TRAVELLED', 'TRAVELED'} <= f('TRAVEL', 'v', '~')
    assert {'RECOGNIZING', 'RECOGNISING', 'RECOGNISED'} <= f('RECOGNIZE', 'v') and {'NEIGHBORS', 'NEIGHBOURS'} <= f('NEIGHBOUR', 'n')
    assert f('HOUR', 'n') == {'HOUR', 'HOURS'}
    assert {'HOTTER', 'HOTTEST'} <= f('HOT', 'a') and {'EASIER', 'EASILY'} <= f('EASY', 'a') and {'GENTLY'} <= f('GENTLE', 'a')


def test_own_words(tmp_path):
    p = tmp_path / 'w'
    p.write_text('# a comment\n[one 10 v]\ncall\n[two, three 40 w]\ncalls qsy\n')
    w = P.own_words({'CALL', 'CALLS', 'CALLED'}, str(p))
    assert w == {'CALL': 10.0, 'CALLS': 40.0, 'CALLED': 6.0, 'QSY': 40.0}   # the highest weight; no form the list lacks


def test_a_file_of_counts_joins_the_ranking(words):
    """word_weights.txt or --counts: a word our own file lacks climbs with it"""
    index = {w: i for i, w in enumerate(words)}
    i = max(k for k, w in enumerate(words) if w.isalpha() and len(w) == 9)
    a, b = (P.ranking(words, index, {'CALL': 1.0}, c, []) for c in ([], [(words[i], 1.0)]))
    assert b.index(i) < 1000 < a.index(i)


def test_radio_words_are_made_from_own_words(words):
    """radio_words.txt is what js8_pick.py --write makes from own_words.txt today"""
    index = {w: i for i, w in enumerate(words)}
    keep = gen_tables.read_keep(js8_words.KEEP)
    counted = P.read_pairs(P.COUNTS) if os.path.exists(P.COUNTS) else []
    rk = P.ranking(words, index, P.own_words(index), counted, P.cuts(P.call_words(), index))
    assert set(rk[:len(keep)]) == keep


def test_radio_words_keep_every_character_and_sign(words):
    """what the radio could send with the first 10,800 words it still can: js8_pick.py always()"""
    assert set(P.always(words)) <= gen_tables.read_keep(js8_words.KEEP)


def test_measured_size_is_the_built_size(words):
    items = [(i, words[i]) for i in gen_tables.read_keep(js8_words.KEEP)]
    assert gen_tables.packed_size(gen_tables.pack(items)) == P.size_sorted(items, huff=True)


def test_keep_file_round_trip(tmp_path):
    P.write_keep(str(tmp_path / 'k'), {0, 5, 262143})
    assert gen_tables.read_keep(str(tmp_path / 'k')) == {0, 5, 262143}


def test_cut_is_the_longest_entry(words):
    index = {w: i for i, w in enumerate(words)}
    assert [words[i] for i in P.cut('FN42,', index)] == ['FN42', ',']
    assert P.cut('\x01', index) is None


def test_packed_sizes():
    """by hand: AB, ABC, B in one group"""
    assert P.size_prefix(['AB', 'ABC', 'B']) == (15 + 20 + 10 + 7) // 8 + 3 + 2 + 1 + 3
    # sorted: AB whole (15 bits), ABC shares 2 (4 + 10), B shares none (4 + 10); indices 9, 4, 7 in 4 bits
    assert P.size_sorted([(9, 'AB'), (4, 'ABC'), (7, 'B')]) == (43 + 7) // 8 + 3 + 2 + 2 + 3


def test_send_bits_match_the_c_encoder():
    """jsc_word in js8_msg.c: the first 7 indices one digit, the next 63 two, then 567 three"""
    assert [P.digits(i) for i in (0, 6, 7, 69, 70, 636, 637)] == [5, 5, 9, 9, 13, 13, 17]


def test_fit_stays_in_its_room(words):
    order = list(range(P.G0))
    n = P.fit(order, words, 20000, True)
    size = [P.size_sorted([(i, words[i]) for i in order[:k]], huff=True) for k in (n, n + 200)]
    assert size[0] <= 20000 < size[1]


def test_ranked_keeps_what_the_radio_sends_today(words):
    """whatever the weights: every single character and every entry that isn't plain letters among today's 10,800"""
    rk = set(P.ranked(words, {20000: 1.0}))
    assert all(i in rk or P.grid_word(i) for i in range(10800) if len(words[i]) == 1 or not words[i].isalpha())
