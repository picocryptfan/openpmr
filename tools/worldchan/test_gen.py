# SPDX-License-Identifier: GPL-3.0-or-later
"""The checks in gen.py: the lists pass, and each rule broken once is caught by its own words."""
import collections, copy, importlib.util, os, re
import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('worldchan_gen', os.path.join(HERE, 'gen.py'))
G = importlib.util.module_from_spec(spec)
spec.loader.exec_module(G)
LISTS, ROWS, SOURCES = G.read('lists.tsv'), G.read('channels.tsv'), G.read('sources.tsv')
MARINE, CANADA, US = 'sea-na', ('', 'Canada only'), ('', 'US only')


def of(name, number=None, places=None):
    return [r for r in ROWS if r['list'] == name and number in (None, r['number']) and (places is None or r['place'] in places)]


def key(r):
    return '/'.join((r['rx_hz'], r['second_hz'], r['mode']) + (() if r['tone'] == '-' else (r['tone'],)))


def test_the_lists_pass():
    assert G.faults(LISTS, ROWS, SOURCES) == []


@pytest.mark.parametrize('path', ['firmware/worldchan/wc_table.c', 'web/world-channels.js', 'docs/world-channels.md'])
def test_the_files_are_made_from_the_lists(path):
    with open(os.path.join(G.ROOT, path), encoding='utf-8') as f:
        same = f.read() == G.made(LISTS, ROWS, SOURCES)[path]
    assert same, 'run tools/worldchan/gen.py'


@pytest.mark.parametrize('field, value, words', [
    ('name', 'THIRTEEN CHAR', 'name THIRTEEN'), ('name', 'CAF\u00c9', 'name CAF'), ('name', 'CB 02', 'name CB 02 twice'), ('number', '2', 'number 2 twice'),
    ('number', 'one', ' one: number'), ('mode', 'WFM', ': mode'), ('tone', '100.0', ': tone'), ('data', 'no', 'data or sure'), ('sure', '', 'data or sure'),
    ('source', '', ': source'), ('source', '1,999', ': source'), ('second_hz', '26965000', 'the second frequency is the first'),
    ('rx_hz', '99999', 'outside 0.1-2000 MHz'), ('rx_hz', '26966000', 'off the grid'), ('rx_hz', '27415000', 'off the grid'),
    ('second_hz', '26966000', 'off the grid'), ('rx_hz', '26975000', 'channel CB 02 twice'), ('place', 'x' * 17, 'place xxx'), ('place', ' US', 'place  US'), ('list', 'cb-wrld', 'no such list')])
def test_a_wrong_channel_is_caught(field, value, words):
    rows = copy.deepcopy(ROWS)
    assert rows[0]['name'] == 'CB 01'
    rows[0][field] = value
    assert any(words in x for x in G.faults(LISTS, rows, SOURCES))


@pytest.mark.parametrize('field, value, words', [
    ('name', 'x' * 36, 'the name'), ('category', 'Taxi', 'category Taxi'), ('regions', 'US,CA', 'regions US,CA'), ('regions', '4', 'regions 4'),
    ('category', 'Aviation', "out of the categories' order"), ('list', 'cb-uk', 'two lines in lists.tsv'),
    ('areas', 'eu,na', 'areas eu,na'), ('areas', 'na,mars', 'areas na,mars'), ('areas', 'na,all', 'areas na,all'), ('areas', '', 'areas '),
    ('areas', 'all', 'areas all with regions'), ('regions', '-', 'with regions -'), ('flag', 'old', 'flag old')])
def test_a_wrong_list_is_caught(field, value, words):
    lists = copy.deepcopy(LISTS)
    lists[0][field] = value
    assert any(words in x for x in G.faults(lists, ROWS, SOURCES))


def test_too_many_and_empty_are_caught():
    one = dict(ROWS[0])
    assert any('257 channels' in x for x in G.faults(LISTS[:1], [one] * 257, SOURCES))
    assert any('0 channels' in x for x in G.faults(LISTS[:1], [], SOURCES))
    assert any('126 at most' in x for x in G.faults([dict(LISTS[0], list=f's{n}') for n in range(127)], [], SOURCES))


def test_a_list_is_left_out_by_one_mark():
    lists = copy.deepcopy(LISTS)
    lists[1]['list'] = '#' + lists[1]['list']
    assert G.faults(lists, ROWS, SOURCES) == []
    files = G.made(lists, ROWS, SOURCES)
    assert len(G.load(lists, ROWS)) == len(LISTS) - 1
    assert not [p for p, text in files.items() if LISTS[1]['name'] in text]


def test_a_list_is_left_out_of_one_area_by_one_word():
    lists = copy.deepcopy(LISTS)
    assert lists[0]['areas'] == 'na,eu,as,oc,sa'
    lists[0]['areas'] = 'na,eu,as,oc'
    assert G.faults(lists, ROWS, SOURCES) == []
    assert [0 in G.in_area(G.load(lists, ROWS), a) for a in ('oc', 'sa')] == [True, False]


def test_every_channel_of_the_lists_by_country_is_still_there_once():
    """before.tsv: each list by country, the list it went into and its channels. One dropped on purpose goes from there too."""
    have = {s['list'].lstrip('# '): collections.Counter(key(r) for r in of(s['list'].lstrip('# '))) for s in LISTS}
    old = [(b['list'], b['into'], b['channels'].split()) for b in G.read('before.tsv')]
    assert len({o for o, _, _ in old}) == 77 and sum(len(c) for _, _, c in old) == 1694     # 1,693: one is in two lists
    assert {i for _, i, _ in old} == set(have)
    assert [(o, c, have[i][c]) for o, i, cs in old for c in cs if have[i][c] != 1] == []


def test_a_channel_countries_share_is_listed_once():
    assert [r['place'] for r in of(MARINE) if r['rx_hz'] == '156800000'] == ['']
    assert (len(of(MARINE, places=['Canada only'])), len(of(MARINE, places=['US only'])), len(of(MARINE))) == (19, 3, 70)
    assert (len(of(MARINE, places=CANADA)), len(of(MARINE, places=US))) == (67, 51)
    assert {r['place'] for r in of('frs')} == {'', 'US only'}


def test_what_is_not_ticked_at_first():
    assert {s['list']: s['flag'] for s in LISTS if s['flag']} == {'kr-old': 'ended', 'kr-dig': 'digital', 'pmr-dig': 'digital'}


def test_the_areas():
    assert [n for _, n in G.AREAS] == ['North America', 'Everywhere', 'Europe', 'Asia', 'Australia and New Zealand', 'South and Central America', 'Africa']
    assert dict(zip(['0', *G.REGIONS], G.AREA_OF_REGION)) == {'0': 'all', '1': 'eu', '2': 'sa', '3': 'as', 'CA': 'na', 'US': 'na'}
    here = lambda a: {s['list'] for s in LISTS if a in s['areas'].split(',')}
    assert here('na') == {'cb-40', 'frs', 'murs', 'sea-na', 'wx', 'vol-na', 'ham-na', 'em-r2', '60-na', 'air-na'}
    assert 'sea-int' not in here('na') | here('all') and {'pmr', 'sea-int'} <= here('eu') & here('as') & here('af') and 'uhfcb' in here('oc')


def test_canada_as_the_coast_guard_lists_it():
    two = {r['number'] for r in of(MARINE, places=CANADA) if r['second_hz']}
    assert {'01', '02', '03', '23', '60', '64'} <= two and not {'04A', '61A', '62A', '64A', '24A', '2006'} & two
    assert of(MARINE, '24A')[0]['rx_hz'] == '157200000'
    for n, hz in (('2006', '160900000'), ('87B', '161975000'), ('88B', '162025000')):     # AIS, all three
        assert [(r['rx_hz'], r['data']) for r in of(MARINE, n, CANADA)] == [(hz, 'yes')]


def test_itu_27_and_28_have_one_frequency():
    for n, hz in (('1027', '157350000'), ('1028', '157400000')):
        assert [(r['rx_hz'], r['second_hz']) for r in of('sea-int', n)] == [(hz, '')]


def test_the_categories_and_the_region_lists():
    assert G.CATEGORIES == ['CB radio', 'Walkie-talkies', 'Marine', 'Weather and time', 'Ham radio', 'Aviation']
    first = lambda region: [s['list'] for s in LISTS if region in s['regions'].split(',')]
    assert first('CA') == ['cb-40', 'frs', 'sea-na', 'wx', 'vol-na', 'ham-na', 'em-r2', '60-na', 'air-na']
    assert set(first('US')) == {*first('CA'), 'murs'} and 'pmr' in first('1') and 'uhfcb' in first('3')


def test_the_public_files_say_nothing_about_transmitting():
    for path, text in G.made(LISTS, ROWS, SOURCES).items():
        assert not re.findall(r'(?i)transmi|\btx|uplink|legal|permitted', text), path
