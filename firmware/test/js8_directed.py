#!/usr/bin/env python3
"""Which corpus lines JS8Call sends as a directed message: JS8Call's own patterns (varicode.cpp,
directed_re, base_callsign_pattern, compound_callsign_pattern) and rules (packDirectedMessage,
Varicode::isValidCallsign, isValidCompoundCallsign, isCommandAllowed), run in Python's re.
Prints the 1-based line numbers, for the pin in test_js8.c. Run from the firmware folder."""
import re, sys
SRC = open('third_party/js8call/varicode.cpp', encoding='utf-8').read()
def qs(name):  # a QString name = {R"(...)"} or QString("...") pattern, named groups made Python's
    m = re.search(r'^QString ' + name + r' = (?:\{R"\((.*?)\)"\}|QString\("(.*?)"\));', SRC, re.M)
    p = m.group(1) if m.group(1) is not None else m.group(2).encode().decode('unicode_escape')
    return p.replace('(?<', '(?P<').replace('(?P<=', '(?<=').replace('(?P<!', '(?<!')
directed_re = re.compile('^' + qs('callsign_pattern') + qs('optional_cmd_pattern') + qs('optional_num_pattern'))
base_re, compound_re = re.compile(qs('base_callsign_pattern')), re.compile('^' + qs('compound_callsign_pattern'))
block = SRC[SRC.index('QMap<QString, int> directed_cmds'):]
cmds = {k: int(v) for k, v in re.findall(r'^\s*\{"([^"]*)",\s*(-?\d+)\s*\}', block[:block.index('};')], re.M)}
allowed = {int(x) for x in re.search(r'QSet<int> allowed_cmds = \{([^}]*)\}', SRC).group(1).split(',')}
bl = SRC[SRC.index('QMap<QString, quint32> basecalls'):]
basecalls = set(re.findall(r'^\s*\{\s*"([^"]+)"', bl[:bl.index('};')], re.M))
ld = re.compile('[0-9][A-Z]|[A-Z][0-9]')
def compound_ok(c):
    if len(c) - c.count('/') > 9: return False
    if '/' in c: return c[:c.index('/')] not in basecalls
    return c.startswith('@') or (len(c) > 2 and bool(ld.search(c)))
def valid_call(c):
    if c in basecalls: return True
    m = base_re.search(c)
    if m and len(m.group(0)) == len(c): return len(c) > 2 and bool(ld.search(c))
    m = compound_re.search(c)
    return bool(m and len(m.group(0)) == len(c) and compound_ok(m.group(0)))
def allowed_cmd(c): return any(k in cmds and cmds[k] in allowed for k in (c, c.strip()))
def directed(line, mycall):
    m = directed_re.match(line)
    if not m or not m.group('cmd'): return False
    to = m.group('callsign')
    return to != mycall and valid_call(to) and allowed_cmd(m.group('cmd'))
if __name__ == '__main__':
    if len(sys.argv) > 1:  # single texts
        for t in sys.argv[1:]: print(directed(t.upper(), 'K1ABC'), t)
        sys.exit()
    lines = [l.rstrip('\n') for l in open('test/data/js8_corpus.txt', encoding='utf-8')]
    print(len(lines), [i + 1 for i, l in enumerate(lines) if directed(l.upper(), 'K1ABC')])
