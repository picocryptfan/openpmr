# graph.py TOOLS CACHE IMG BASE CMD ARGS...: call-graph queries on the stock image, run by tools/stock-ana.sh.
#   reach ROOT... [--fn ADDR...]  the call closure of the roots; which of its functions use the flash controller,
#                                 an I2C peripheral or GPIOH (the soft I2C bus on PH7/PH8: expanders, Si5351, FM
#                                 chip, serial EEPROM); and, for each --fn address, whether its function is in it.
#   path ROOT TARGET...           the shortest call path from ROOT to each TARGET (BFS over the cached graph).
#   cases ADDR...                 each TBB/TBH switch at ADDR in table order (case n: target), with the cmp bound
#                                 before it. Read case and row numbers from this, never from ana.py's jt (sorted).
#   listing OUT                   a linear Thumb disassembly of the app to OUT, pc-relative loads annotated with the
#                                 word loaded. OUT must lie outside every repository: never commit or quote it.
# The cache is ana.py's work/fw_cache.pkl, which this project's own tools build in $STOCK_ANA_DIR.
import bisect, collections, pickle, re, struct, sys

tools, cache, img_path, base, cmd, args = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4], 16), sys.argv[5], sys.argv[6:]
sys.path.insert(0, tools)
REGS = {'FLASH': 0x52002000, 'I2C1': 0x40005400, 'I2C2': 0x40005800, 'I2C3': 0x40005c00, 'I2C4': 0x58001c00,
        'GPIOH': 0x58021c00}

def load():
    d = pickle.load(open(cache, 'rb'))
    return d if isinstance(d, dict) else d.__dict__

def closure(calls, roots):
    seen, st = set(), list(roots)
    while st:
        f = st.pop()
        if f not in seen:
            seen.add(f); st.extend(calls.get(f, ()))
    return seen

if cmd == 'reach':
    d = load(); calls, xref, funcs = d['calls'], d['xref'], sorted(d['funcs'])
    owner = lambda a: funcs[bisect.bisect_right(funcs, a) - 1] if bisect.bisect_right(funcs, a) else None
    fns = args[args.index('--fn') + 1:] if '--fn' in args else []
    roots = [int(x, 16) for x in (args[:args.index('--fn')] if '--fn' in args else args)]
    seen = closure(calls, roots)
    print('closure', len(seen), 'functions')
    for n, v in REGS.items():
        users = {owner(s) for s in xref.get(v, ())}
        print(n, 'users', len(users), 'in closure', [hex(h) for h in sorted(u for u in users if u in seen)])
    for a in fns:
        o = owner(int(a, 16)); print(a, 'in function', hex(o) if o else None, 'in closure', o in seen)
elif cmd == 'path':
    calls = load()['calls']; root = int(args[0], 16)
    prev, q = {root: None}, collections.deque([root])
    while q:
        f = q.popleft()
        for c in calls.get(f, ()):
            if c not in prev:
                prev[c] = f; q.append(c)
    for t in args[1:]:
        x, p = int(t, 16), []
        x = x if x in prev else None
        while x is not None:
            p.append(hex(x)); x = prev[x]
        print(t, ' <- '.join(p) if p else 'unreachable')
elif cmd == 'listing':
    import capstone
    img = open(img_path, 'rb').read()
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB); md.skipdata = True
    pat = re.compile(r'\[pc, #(0x[0-9a-f]+)\]')
    with open(args[0], 'w') as out:
        for i in md.disasm(img, base):
            s = f'{i.address:08x} {i.mnemonic} {i.op_str}'
            m = pat.search(i.op_str)
            if m and i.mnemonic.startswith('ldr'):
                a = ((i.address + 4) & ~3) + int(m.group(1), 16) - base
                if 0 <= a < len(img) - 4:
                    s += f' ; ={struct.unpack_from("<I", img, a)[0]:#010x}'
            out.write(s + '\n')
    print('listing written:', args[0])
elif cmd == 'cases':
    # ana.py's jt sorts a switch's targets by address and drops repeats, so a case number read from it is wrong.
    img = open(img_path, 'rb').read()
    for a in (int(x, 0) for x in args):
        o = a - base
        h1, h2 = struct.unpack_from('<HH', img, o)
        if h1 != 0xe8df or h2 & 0xffe0 != 0xf000:
            print(f'{a:#010x}: not a tbb/tbh [pc, rm]'); continue
        is_h, rm, tbl, bound, at, note = bool(h2 & 0x10), h2 & 0xf, a + 4, None, None, ''
        for back in range(2, 16, 2):                 # cmp rm, #imm8 (16-bit form, or cmp.w with a plain imm8)
            w = struct.unpack_from('<H', img, o - back)[0]
            w0, w1 = struct.unpack_from('<HH', img, o - back - 2)
            if rm < 8 and w & 0xff00 == 0x2800 | rm << 8:
                bound, at = w & 0xff, o - back; break
            if w0 == 0xf1b0 | rm and w1 & 0xff00 == 0x0f00:
                bound, at = w1 & 0xff, o - back - 2; break
        if at is not None:                           # an offset put on the index just before the cmp
            w = struct.unpack_from('<H', img, at - 2)[0]
            w0, w1 = struct.unpack_from('<HH', img, at - 4)
            if rm < 8 and w & 0xff00 == 0x3800 | rm << 8:                      # subs rm, #k
                note = f' (index is r{rm} - {w & 0xff}: case n is r{rm} = n+{w & 0xff})'
            elif rm < 8 and w & 0xfe07 == 0x1e00 | rm:                          # subs rm, rn, #k
                note = f' (index is r{(w >> 3) & 7} - {(w >> 6) & 7}: case n is r{(w >> 3) & 7} = n+{(w >> 6) & 7})'
            elif rm < 8 and w & 0xff00 == 0x3000 | rm << 8:                    # adds rm, #k
                note = f' (index is r{rm} + {w & 0xff}: case n is r{rm} = n-{w & 0xff})'
            elif (w0, w1) in ((0xf1a0 | rm, rm << 8 | 1), (0xf100 | rm, 0x30ff | rm << 8)):  # sub.w or add.w #-1
                note = f' (index is r{rm} - 1: case n is r{rm} = n+1)'
        out, va, end = [], tbl, tbl + (0x400 if is_h else 0x200)
        while va < end and (bound is None or len(out) <= bound):
            e = struct.unpack_from('<H', img, va - base)[0] if is_h else img[va - base]
            t = tbl + 2 * e
            if not base <= t < base + len(img): break
            out.append(t); end = min(end, min(out)); va += 2 if is_h else 1
        b = f'cmp #{bound}: cases 0-{bound}, higher ones take the default{note}' if bound is not None else 'no 16-bit cmp found'
        print(f'{a:#010x}: {"tbh" if is_h else "tbb"} r{rm}, {b}, {len(out)} entries in table order')
        for i, t in enumerate(out):
            print(f'  case {i}: {t:#010x}')
else:
    sys.exit('graph.py: reach, path, listing or cases')
