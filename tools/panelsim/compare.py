"""Side-by-side pictures: the mockup's render of each main-view scene (tools/mockup-shot.js,
build/panelsim/mockup_<scene>.png) left, panelsim's right (build/panelsim/<scene>.png), in
build/panelsim/cmp_<scene>.png, and all of them stacked in build/panelsim/cmp_all.png.
Plain Python (zlib), 8-bit RGB or RGBA PNGs.  Run: python -I tools/panelsim/compare.py"""
import pathlib, struct, sys, zlib

OUT = pathlib.Path(__file__).resolve().parents[2] / "build" / "panelsim"
SCENES = ("main", "lsb", "fm", "strong", "split", "spec", "wf", "apps", "set", "links", "vswr", "linked", "text", "ft8", "js8", "js8tx", "js8auto", "wspr", "wsprfull", "modes", "modesdigi", "digipage", "digimain", "startup", "startfail")


def read_png(path):
    data = path.read_bytes()
    pos, idat, w = 8, b"", 0
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            if depth != 8 or ctype not in (2, 6):
                raise ValueError(f"{path}: depth {depth} colour type {ctype}")
            bpp = 3 if ctype == 2 else 4
        elif kind == b"IDAT":
            idat += body
        pos += n + 12
    raw, stride, rows, prev = zlib.decompress(idat), w * bpp, [], bytearray(w * bpp)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b, c = prev[i], prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(bytes(px for x in range(w) for px in line[x * bpp:x * bpp + 3]))
        prev = line
    return w, h, rows


def write_png(path, w, rows):
    raw = b"".join(b"\0" + r for r in rows)
    chunk = lambda k, d: struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, len(rows), 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def edges(ra, rb, w, h, tol=48):
    """Where the two pictures differ: bands of rows with their x range and pixel count, a pixel
    differing when any channel is more than tol apart."""
    rows = []
    for y in range(h):
        xs = [x for x in range(w) if max(abs(ra[y][3 * x + c] - rb[y][3 * x + c]) for c in range(3)) > tol]
        rows.append((min(xs), max(xs), len(xs)) if len(xs) > 2 else None)
    out, y = [], 0
    while y < h:
        if rows[y] is None:
            y += 1; continue
        y0, x0, x1, n = y, rows[y][0], rows[y][1], 0
        while y < h and rows[y] is not None:
            x0, x1, n = min(x0, rows[y][0]), max(x1, rows[y][1]), n + rows[y][2]; y += 1
        out.append(f"differs: rows {y0}-{y - 1}, x {x0}-{x1}, {n} px")
    return out or ["differs: nowhere past the tolerance"]


def main():
    gap, allrows, missing = bytes([90, 90, 90]) * 4, [], 0
    for s in SCENES:
        a, b = OUT / f"mockup_{s}.png", OUT / f"{s}.png"
        if not (a.exists() and b.exists()):
            print(f"{s}: missing {a.name if not a.exists() else b.name}"); missing += 1; continue
        (wa, ha, ra), (wb, hb, rb) = read_png(a), read_png(b)
        rows = [ra[y] + gap + rb[y] for y in range(min(ha, hb))]
        write_png(OUT / f"cmp_{s}.png", wa + wb + 4, rows)
        allrows += rows + [bytes([90, 90, 90]) * (wa + wb + 4)] * 4
        print(f"{s}: build/panelsim/cmp_{s}.png")
        for line in edges(ra, rb, min(wa, wb), min(ha, hb)):
            print("  " + line)
    if allrows:
        write_png(OUT / "cmp_all.png", len(allrows[0]) // 3, allrows)
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main())
