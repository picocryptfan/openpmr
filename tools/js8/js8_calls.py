#!/usr/bin/env python3
"""200 callsigns drawn by rule from the prefixes in use, to measure how often the radio's JS8 words show "?" in one.
Usage: js8_calls.py > firmware/test/data/js8_calls.txt
The rule: 50 from Canada, 90 from the US, 60 from elsewhere; each choice (the prefix, the digit, the letters after it) is
the next number of SHA-256 over SEED and a count, so nobody picks one. No callbook was read: a call here that somebody
holds is there by chance. The shares are set by judgement, not counted. The prefixes are the ITU's, as the countries
use them for amateurs; no letters after the digit start with Q, and in the US none start with X, as neither is given."""
import hashlib

SEED = 'OpenPMR JS8 callsigns 1'
AZ = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ'
# (share, prefixes, digits, lengths of the letters after the digit); a line's own list repeats what is more common
CANADA = [(30, 'VE', '1234567', (3, 3, 2)), (14, 'VA', '1234567', (3, 3, 2)), (2, 'VE', '89', (3, 2)), (2, 'VO', '12', (3, 2)), (2, 'VY', '012', (2, 3))]
US = [(50, ' '.join('K' + c for c in AZ if c not in 'HLP') + ' WA WB WD', '0123456789', (3,)),
      (16, 'K N W', '0123456789', (3,)),
      (12, 'AA AB AC AD AE AF AG AI AJ AK KA KB KC KD KE KF KG KI KJ KK KM KN KO KR KS KT KU KV KW KX KY KZ NA NB NC ND NE NF NG NI NJ NK NM NN '
           'NO NQ NR NS NT NU NV NW NX NY NZ WA WB WC WD WE WF WG WI WJ WK WM WN WO WQ WR WS WT WU WV WW WX WY WZ', '0123456789', (2,)),
      (7, 'K N W', '0123456789', (2,)),
      (3, 'AA AB AC AD AE AF AG AI AJ AK KA KB KC KD KE NA NB NC ND NE WA WB WC WD WE', '0123456789', (1,)),
      (2, 'KH KL KP', '4567', (2, 3))]
ELSE = [(5, 'G', '0134678', (3,)), (3, 'M', '01357', (3,)), (1, '2E', '01', (3,)), (1, 'GM MM', '01347', (3,)), (1, 'GW MW GI MI', '01347', (3,)), (1, 'EI', '2345678', (2, 3)),
        (7, 'DL DK DJ DF DG DH DB DC DD DO', '123456789', (3, 3, 2)), (4, 'F', '14568', (3,)), (4, 'EA EB EC', '1234578', (3, 3, 2)), (4, 'I IK IZ IW IU', '0123456789', (3,)),
        (2, 'SP SQ', '123456789', (3,)), (2, 'PA PD PE', '0123579', (3, 2)), (1, 'ON', '34567', (3, 2)), (1, 'OK OM', '1237', (3,)), (1, 'SM SA', '0234567', (3,)),
        (1, 'LA LB', '1234579', (2, 3)), (1, 'OH', '1235678', (3, 2)), (1, 'OZ', '1234579', (2, 3)), (1, 'HB', '9', (3,)), (1, 'OE', '135689', (3,)),
        (1, 'S5 E7 9A YO LZ HA YU', '1234567', (2, 3)), (1, 'SV CT', '12479', (3,)), (1, 'UR UT', '134578', (3, 2)), (1, 'R RA UA', '13469', (3,)),
        (4, 'JA JE JF JG JH JR', '0123456789', (3,)), (3, 'VK', '1234567', (3, 2)), (1, 'ZL', '1234', (3, 2)), (2, 'PY PU', '12345678', (3, 2)), (1, 'LU CE CX', '1234567', (3,)),
        (1, 'XE', '123', (3, 2)), (1, 'YV HK', '13456', (3,)), (1, 'ZS', '1256', (3,)), (1, 'BG BH HL BV', '1234567', (3,)), (1, 'VU YB DU', '123', (3,))]


def drawn():
    n = 0

    def pick(seq):
        nonlocal n
        n += 1
        return seq[int.from_bytes(hashlib.sha256(('%s %d' % (SEED, n)).encode()).digest()[:8], 'big') % len(seq)]
    out = []
    for want, rows in ((50, CANADA), (90, US), (60, ELSE)):
        bag = [r for r in rows for _ in range(r[0])]
        got = []
        while len(got) < want:
            _, prefixes, digits, sizes = pick(bag)
            p, d = pick(prefixes.split()), pick(digits)
            if p in ('S5', 'E7'):      # the digit is the prefix's own
                d = ''
            end = ''.join(pick(AZ) for _ in range(pick(sizes)))
            if end[0] == 'Q' or end == 'SOS' or rows is US and end[0] == 'X' or p + d + end in got:
                continue
            got.append(p + d + end)
        out += got
    return out


if __name__ == '__main__':
    print('\n'.join(drawn()))
