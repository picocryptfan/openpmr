"""Renders the main view's font into 4-bit alpha glyph tables (C source) for the fork.

The mockup (docs/screen-mockup.html) draws every string with T() in IBM Plex Mono, antialiased.
This script renders that font with FreeType at each size and weight the main view uses and writes
uhsdr/mchf-eclipse/drivers/pmr171/pmr171_font_tables.{c,h}, drawn by pmr171_font.c.

The font is IBM Plex Mono from IBM's GitHub release @ibm/plex-mono@1.1.0 (SIL Open Font License
1.1), checked against the SHA-256 below and kept in build/fonts/ (gitignored). The licence
reserves the name "Plex", so the tables are named "P171 Mono"; IBM's copyright line and the
OFL text go beside them in pmr171_font_OFL.txt.

Run (FreeType through freetype-py 2.5.1 in a venv of its own):
  python3 -m venv build/fonts/venv && build/fonts/venv/bin/pip install freetype-py==2.5.1
  build/fonts/venv/bin/python -I tools/fonts/make_font_tables.py
"""
import hashlib
import pathlib
import subprocess
import sys
import urllib.request
import zipfile

import freetype

ROOT = pathlib.Path(__file__).resolve().parents[2]
DL = ROOT / "build" / "fonts" / "dl"
URL = "https://github.com/IBM/plex/releases/download/%40ibm%2Fplex-mono%401.1.0/ibm-plex-mono.zip"
SHA256 = "4bfc936d0e1fd19db6327a3786eabdbc3dc0d464500576f6458f6706df68d26c"
TTF = {400: "ibm-plex-mono/fonts/complete/ttf/IBMPlexMono-Regular.ttf",
       600: "ibm-plex-mono/fonts/complete/ttf/IBMPlexMono-SemiBold.ttf"}
LICENCE = "ibm-plex-mono/LICENSE.txt"
OUT = ROOT / "uhsdr" / "mchf-eclipse" / "drivers" / "pmr171"

# (id, px, weight): the T() calls of the main view, its band list and key line
# fonts-2 (1 Dec 2026): each size up, 2 px for 9 px and under, 1 px above, the big frequency 2 px;
# the mockup's 9 and 10 px both became 11, so they share one table
# ui-finish (2 Dec 2026, the owner): all text but the frequencies about 30% bigger, 10 to 13 px and 11 to 14
FONTS = [("P171_FONT_13", 13, 400),   # was 10: S-meter scale, spectrum labels
         ("P171_FONT_14", 14, 400),   # was 11: strip, key line words, VFO line, band list rows
         ("P171_FONT_14B", 14, 600),  # was 11 semibold: key line keys, VFO line right, band list title and chosen row
         ("P171_FONT_28B", 28, 600),  # was 26 semibold: the big frequency and the typed one
         ("P171_FONT_17B", 17, 600),  # the apps grid's tile codes
         ("P171_FONT_53B", 53, 600, 63),  # the linked view's frequency: ASCII 32-63 only (digits, '.', '?')
         ("P171_FONT_16", 16, 400),   # layouts-3 (2 Dec 2026, the owner): the main view's top panel, a step up from 14
         ("P171_FONT_16B", 16, 600)]  # the VFO line's right at that size  # the linked view's frequency: ASCII 32-63 only (digits, '.', '?')
# the two big ones are packed for the radio (pack_big_fonts.py, run after this): here their plain tables, the source,
# are built only with P171_FONT_RAW (the font test)
PACKED = ("P171_FONT_28B", "P171_FONT_53B")
EXTRA = "—…›▲▶▼◀"   # the symbols the mockup draws, after ASCII 32-126
LIMIT = 64 * 1024


def fetch():
    z = DL / "ibm-plex-mono.zip"
    if not z.exists():
        DL.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(URL, timeout=60) as r:
            z.write_bytes(r.read())
    if hashlib.sha256(z.read_bytes()).hexdigest() != SHA256:
        sys.exit(f"{z}: SHA-256 differs from the pinned release")
    return zipfile.ZipFile(z)


TRI = {"▲": ((0, 1), (0.5, 0), (1, 1)), "▼": ((0, 0), (1, 0), (0.5, 1)),
       "▶": ((0, 0), (1, 0.5), (0, 1)), "◀": ((1, 0), (0, 0.5), (1, 1))}


def triangle(face, ch):
    """Plex Mono has no triangles (the browser takes them from another font): drawn here,
    in a square of 0.6 em resting on the baseline, 4x4 samples a pixel."""
    px = face.size.y_ppem
    side = max(3, round(px * 0.6))
    (ax, ay), (bx, by), (cx, cy) = [(x * side, y * side) for x, y in TRI[ch]]

    def inside(x, y):
        d1 = (x - bx) * (ay - by) - (ax - bx) * (y - by)
        d2 = (x - cx) * (by - cy) - (bx - cx) * (y - cy)
        d3 = (x - ax) * (cy - ay) - (cx - ax) * (y - ay)
        return not ((d1 < 0 or d2 < 0 or d3 < 0) and (d1 > 0 or d2 > 0 or d3 > 0))
    rows = [[(sum(inside(x + (i + .5) / 4, y + (j + .5) / 4) for i in range(4) for j in range(4)) * 15 + 8) // 16
             for x in range(side)] for y in range(side)]
    left = (round(face.size.max_advance / 64) - side) // 2 if face.size.max_advance else 0
    return (max(0, left), side, side, side, rows)


def render(face, ch):
    """One glyph: (left, top, width, rows, 4-bit alpha rows) or None when the font lacks it."""
    if ch != " " and face.get_char_index(ord(ch)) == 0:
        return triangle(face, ch) if ch in TRI else None
    face.load_char(ch, freetype.FT_LOAD_RENDER | freetype.FT_LOAD_TARGET_LIGHT)
    s = face.glyph
    b = s.bitmap
    rows = [[(b.buffer[y * b.pitch + x] * 15 + 127) // 255 for x in range(b.width)] for y in range(b.rows)]
    left, top = s.bitmap_left, s.bitmap_top
    while rows and not any(rows[0]):          # trim empty edges
        rows.pop(0); top -= 1
    while rows and not any(rows[-1]):
        rows.pop()
    while rows and rows[0] and not any(r[0] for r in rows):
        rows = [r[1:] for r in rows]; left += 1
    while rows and rows[0] and not any(r[-1] for r in rows):
        rows = [r[:-1] for r in rows]
    if not rows or not rows[0]:
        return (0, 0, 0, 0, [])
    return (left, top, len(rows[0]), len(rows), rows)


def build_font(zf, fid, px, wt, last=126):
    face = freetype.Face(__import__("io").BytesIO(zf.read(TTF[wt])))
    face.set_pixel_sizes(0, px)
    adv16 = round(face.get_advance(face.get_char_index(ord("0")), freetype.FT_LOAD_NO_SCALE) * px * 16 / face.units_per_EM)
    chars = [chr(c) for c in range(32, last + 1)]   # '?' (63) at least: the fallback glyph
    symbols = EXTRA if last == 126 else ""
    glyphs, missing = {}, []
    for ch in chars + list(symbols):
        g = render(face, ch)
        if g is None:
            missing.append(ch)
        else:
            glyphs[ch] = g
    asc = max(g[1] for ch, g in glyphs.items() if g[3])
    desc = max(g[3] - g[1] for ch, g in glyphs.items() if g[3])
    extra = [ch for ch in symbols if ch in glyphs]
    data, recs = bytearray(), []
    for ch in chars + extra:
        left, top, w, h, rows = glyphs[ch]
        flat = [a for r in rows for a in r] + [0]
        off = len(data)
        data += bytes((flat[i] << 4) | flat[i + 1] for i in range(0, len(flat) - 1, 2))
        recs.append((left, asc - top if h else 0, w, h, off, ch))
    if len(data) > 0xFFFF:
        sys.exit(f"{fid}: glyph data past 64 KB, the offsets are 16-bit")
    return dict(id=fid, px=px, wt=wt, count=len(chars), adv16=adv16, asc=asc, h=asc + desc, data=data, recs=recs,
                extra=extra, missing=missing)


def c_name(fid):
    return fid.lower()


def emit(fonts, licence_first):
    hdr = ["/* Generated by tools/fonts/make_font_tables.py: do not edit. */",
           "/* P171 Mono, rendered from IBM Plex Mono 1.1.0: " + licence_first + " */",
           "/* SIL Open Font License 1.1: pmr171_font_OFL.txt */", ""]
    h = hdr + ["#ifndef PMR171_FONT_TABLES_H", "#define PMR171_FONT_TABLES_H", "", "#include <stdint.h>", "",
               "/* On the radio each font's data and glyph arrays sit in flash sectors 8-9 (bank 2, 0x08100000),",
               " * not in bank 1 with the code: the PMR-171 linker script's .bank2_ro and its rule (read only",
               " * from the main loop). Elsewhere they are plain const data. */",
               "#if defined(PMR171_BOARD) && defined(__arm__)",
               "#define P171_FONT_BANK2 __attribute__((section(\".bank2_ro.font\")))",
               "#else",
               "#define P171_FONT_BANK2",
               "#endif", "",
               "typedef struct { int8_t x; uint8_t y, w, h; uint16_t off; } p171_glyph_t;   /* box in the cell, 4-bit alpha at off */",
               "typedef struct", "{",
               "    uint8_t height, ascent;   /* the cell's rows, baseline at ascent */",
               "    uint16_t adv16;           /* advance in 1/16 px */",
               "    uint8_t first, count;     /* ASCII first .. first + count - 1 */",
               "    uint8_t n_extra, packed;  /* packed: data as tools/fonts/pack_big_fonts.py packs it */", "    const uint16_t* extra;    /* the symbols after ASCII, as code points */",
               "    const p171_glyph_t* glyph;", "    const uint8_t* data;   /* two pixels a byte, high nibble first, no gap between rows */",
               "} p171_font_t;", "", "enum", "{"]
    h += [f"    {f['id']}," for f in fonts] + ["    P171_FONT_COUNT", "};", "",
          "extern const p171_font_t* const p171_fonts[P171_FONT_COUNT];", "",
          "/* the packed ones and their codes (pmr171_font_big.c) */",
          "#define P171_PACK_CODES 14u", "#define P171_PACK_BITS 12u", "#define P171_PACK_W 32u   /* the widest glyph */",
          "extern const uint8_t p171_pack_count[P171_PACK_CODES][P171_PACK_BITS], p171_pack_at[P171_PACK_CODES],",
          "                     p171_pack_fast[P171_PACK_CODES][16], p171_pack_sym[];"]
    h += [f"extern const p171_font_t {c_name(i)};" for i in PACKED]
    h += ["#ifdef P171_FONT_RAW   /* the same two unpacked, for the font test */"]
    h += [f"extern const p171_font_t {c_name(i)}_raw;" for i in PACKED] + ["#endif", "", "#endif", ""]
    c = hdr + ['#include "pmr171_font_tables.h"', ""]
    for f in fonts:
        n = c_name(f["id"])
        raw = f["id"] in PACKED
        if raw:
            c.append("#ifdef P171_FONT_RAW   /* the source of pmr171_font_big.c (tools/fonts/pack_big_fonts.py) */")
        c.append(f"/* {f['px']} px, weight {f['wt']}: cell {f['h']} rows, advance {f['adv16'] / 16:g} px */")
        c.append(f"static const uint8_t {n}_data[{len(f['data'])}] P171_FONT_BANK2 =\n{{")
        d = f["data"]
        c += ["    " + ",".join(f"0x{v:02X}" for v in d[i:i + 16]) + "," for i in range(0, len(d), 16)]
        c.append("};")
        c.append(f"static const p171_glyph_t {n}_glyph[{len(f['recs'])}] P171_FONT_BANK2 =\n{{")
        for x, y, w, hh, off, ch in f["recs"]:
            label = "U+%04X" % ord(ch) if ord(ch) > 126 else ("'\\\\'" if ch == "\\" else repr(ch).replace("*/", "* /"))
            c.append(f"    {{ {x}, {y}, {w}, {hh}, {off} }},   /* {label} */")
        c.append("};")
        ex = ", ".join(f"0x{ord(ch):04X}" for ch in f["extra"])
        c.append(f"static const uint16_t {n}_extra[{max(1, len(f['extra']))}] = {{ {ex or '0'} }};")
        c.append(f"{'' if raw else 'static '}const p171_font_t {n}{'_raw' if raw else ''} = {{ "
                 f"{f['h']}, {f['asc']}, {f['adv16']}, 32, {f['count']}, {len(f['extra'])}, 0, "
                 f"{n}_extra, {n}_glyph, {n}_data }};")
        c += ["#endif", ""] if raw else [""]
    c.append("const p171_font_t* const p171_fonts[P171_FONT_COUNT] =\n{")
    c += [f"    &{c_name(f['id'])}," for f in fonts] + ["};", ""]
    (OUT / "pmr171_font_tables.h").write_text("\n".join(h))
    (OUT / "pmr171_font_tables.c").write_text("\n".join(c))


def main():
    zf = fetch()
    lic = zf.read(LICENCE).decode("utf-8")
    first = lic.strip().splitlines()[0].strip()
    fonts = [build_font(zf, *f) for f in FONTS]
    emit(fonts, first)
    (OUT / "pmr171_font_OFL.txt").write_text(
        "pmr171_font_tables.c holds \"P171 Mono\", bitmap glyph tables rendered from IBM Plex Mono 1.1.0\n"
        "(https://github.com/IBM/plex) by tools/fonts/make_font_tables.py in pmr171-open-source.\n"
        "\"Plex\" is a Reserved Font Name, so the tables carry a name of their own.\n\n" + lic)
    subprocess.run([sys.executable, "-I", str(ROOT / "tools" / "fonts" / "pack_big_fonts.py")], check=True)
    total = 0
    for f in fonts:
        size = len(f["data"]) + 6 * len(f["recs"]) + 2 * max(1, len(f["extra"])) + 16
        total += size
        miss = f" (not in the font: {' '.join('U+%04X' % ord(m) for m in f['missing'])})" if f["missing"] else ""
        print(f"{f['id']}: {f['px']} px {f['wt']}, cell {f['h']} rows, advance {f['adv16'] / 16:g} px, {size} bytes{miss}")
    print(f"total {total} bytes of flash before the two big ones are packed (limit {LIMIT})")
    return 0 if total <= LIMIT else 1


if __name__ == "__main__":
    sys.exit(main())
