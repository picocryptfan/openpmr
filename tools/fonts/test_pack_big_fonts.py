"""Tests of pack_big_fonts.py: made-up fonts packed and read back here, and a table out of date found.
Run: python3 -I tools/fonts/test_pack_big_fonts.py (make -C firmware run-font does; no FreeType needed)"""
import contextlib
import importlib.util
import io
import pathlib
import random
import re
import sys
import tempfile

sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("pack", pathlib.Path(__file__).with_name("pack_big_fonts.py"))
pack = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pack)


def source(fonts):
    """pmr171_font_tables.c with these glyphs: {name: [rows]}"""
    t = "/* head */\n/* a */\n/* b */\n"
    for n, glyphs in fonts.items():
        data, recs = [], []
        for rows in glyphs:
            flat = [a for r in rows for a in r] + [0]
            recs.append(f"    {{ -1, 2, {len(rows[0]) if rows else 0}, {len(rows)}, {len(data)} }},   /* 'x' */")
            data += [flat[i] << 4 | flat[i + 1] for i in range(0, len(flat) - 1, 2)]
        t += f"static const uint8_t {n}_data[{len(data)}] P171_FONT_BANK2 =\n{{\n    " + ",".join(map(hex, data)) + ",\n};\n"
        t += f"static const p171_glyph_t {n}_glyph[{len(recs)}] P171_FONT_BANK2 =\n{{\n" + "\n".join(recs) + "\n};\n"
        t += f"static const uint16_t {n}_extra[1] = {{ 0 }};\n"
        t += f"const p171_font_t {n}_raw = {{ 9, 8, 100, 32, {len(recs)}, 0, 0, {n}_extra, {n}_glyph, {n}_data }};\n"
    return t


def unpack(text, name):
    """the glyphs back from the packed file, by the format's description alone"""
    def table(what):
        return pack.numbers(re.search(r"%s(?:\[\w+\])+ P171_FONT_BANK2 =\s*\{(.*?)\};" % what, text, re.S)[1])
    flat, at, syms, data = table("p171_pack_count"), table("p171_pack_at"), table("p171_pack_sym"), table(name + "_data")
    codes = []
    for k in range(pack.CODES):
        got, value, place = {}, 0, at[k]
        for n in range(pack.MAX_LEN):
            for _ in range(flat[k * pack.MAX_LEN + n]):
                got[format(value, f"0{n + 1}b")] = syms[place]
                value, place = value + 1, place + 1
            value *= 2
        codes.append(got)
    bits, g, out = "".join(f"{v:08b}" for v in data), table(name + "_glyph"), []
    for i in range(0, len(g), 5):
        w, h, pos, rows = g[i + 2], g[i + 3], g[i + 4] * 8, []

        def take(k):
            nonlocal pos
            s = ""
            while s not in codes[k]:
                s, pos = s + bits[pos], pos + 1
            return codes[k][s]
        for r in range(h):
            if r:
                pos += 1
                if bits[pos - 1] == "1":
                    rows.append(rows[-1])
                    continue
            row, left = [], 0
            while len(row) < w:
                above = rows[-1][len(row)] if rows else 0
                v = take(3 * left + (0 if above == 0 else 2 if above == 15 else 1))
                n = 1
                if v in (0, 15):
                    n = take(13 if v else 12) + 1
                    n = w - len(row) if n == 64 else n
                row += [v] * n
                left = {0: 1, 15: 2}.get(v, 3)
            rows.append(row)
        out.append(rows)
    return out


def glyph(rnd):
    w, h, kind = rnd.randint(1, pack.MAX_W), rnd.randint(1, 49), rnd.random()
    rows = []
    for _ in range(h):
        if rows and rnd.random() < 0.4:
            rows.append(list(rows[-1]))
        elif kind < 0.1:
            rows.append([rnd.randint(0, 15) for _ in range(w)])
        else:
            row = []
            while len(row) < w:
                row += [rnd.choice([0, 15, rnd.randint(1, 14)])] * (rnd.randint(1, w))
            rows.append(row[:w])
    return rows


def main():
    rnd = random.Random(171)
    for case in range(40):
        a, b = ([glyph(rnd) for _ in range(rnd.randint(1, 30))] for _ in "ab")
        if case % 4 == 0:
            a.insert(0, [])                                      # a space: an empty box
            b += [[[0] * 32] * 49, [[15] * 32] * 49, [[7]]]
        src = source(dict(zip(pack.FONTS, (a, b))))
        text = pack.generate(src)
        assert unpack(text, pack.FONTS[0]) == a and unpack(text, pack.FONTS[1]) == b, f"case {case} differs"
        assert pack.generate(src) == text
    real = (pack.DIR / "pmr171_font_tables.c").read_text()
    for name in pack.FONTS:                                      # the radio's own
        assert unpack(pack.generate(real), name) == [g[5] for g in pack.read_font(real, name)[2]], name
    with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
        pack.DIR = pathlib.Path(d)
        (pack.DIR / "pmr171_font_tables.c").write_text(src)
        assert pack.main(["--check"]) == 1                       # no file yet
        pack.main([])
        assert pack.main(["--check"]) == 0
        (pack.DIR / "pmr171_font_tables.c").write_text(src.replace("0xf", "0xe", 1))
        assert pack.main(["--check"]) == 1                       # the source changed
    wide = source(dict(zip(pack.FONTS, ([[[1] * 33]], [[[1]]]))))
    try:
        pack.generate(wide)
    except SystemExit:
        pass
    else:
        raise AssertionError("a glyph of 33 pixels passes")
    print("test_pack_big_fonts: 40 made-up pairs, the radio's two, and 5 refusals ok")


if __name__ == "__main__":
    main()
