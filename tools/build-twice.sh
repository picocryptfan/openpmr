#!/usr/bin/env bash
# Usage: tools/build-twice.sh R
# Steps 3.1 to 3.6 of docs/release-checklist.md. Twice, from a clean build: tools/build-uhsdr.sh
# firmware-pmr171, then python3 -I tools/make-update.py, the image copied to R/FW-NEW.1.bin and
# R/FW-NEW.2.bin (and the ELFs to R/fw.1.elf, R/fw.2.elf). Writes R/build-twice.txt: the first line of
# `arm-none-eabi-gcc --version`, both SHA-256, the size. Needs both images under 1,703,936 bytes (3.5). First runs tools/toolchain-check.sh (a difference stops it before any build) and records its result line.
# Same hashes: copies FW-NEW.1.bin to R/FW-NEW.bin, exit 0. Different: R/build-twice.txt gets the count
# of differing bytes and the ELF symbols and sections they fall in (never the bytes), exit 1.
# Refuses R inside a repository, or an R that already holds FW-NEW.*.bin or build-twice.txt.
set -uo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "$1" >&2; exit 2; }
[ $# -eq 1 ] || die "usage: $0 R"
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
r=$(realpath -m -- "$1")
up=$r; while [ ! -d "$up" ]; do up=$(dirname -- "$up"); done
if git -C "$up" rev-parse --git-dir >/dev/null 2>&1; then die "refused: $r is inside a repository"; fi
for f in FW-NEW.bin FW-NEW.1.bin FW-NEW.2.bin build-twice.txt; do [ ! -e "$r/$f" ] || die "refused: $r/$f exists"; done
# Submodules (codec2, ft8_lib, js8call, monocypher) must be checked out at the commits the tree records:
# a worktree or clone without them fails in build 1 (22 Dec 2026 rehearsal: monocypher.h not found).
sub=$(git -C "$ROOT" submodule status 2>&1 | awk '/^[-+U]/{print $2}' | tr '\n' ' ')
[ -z "$sub" ] || die "refused: submodules not checked out at the recorded commits: ${sub}(git -c protocol.file.allow=always submodule update --init: docs/working.md)"
mkdir -p -- "$r"
rec="$r/build-twice.txt"
cd "$ROOT" || exit 2
{ echo "toolchain: $(arm-none-eabi-gcc --version | head -n1)"
  echo "main $(git rev-parse HEAD)"; } > "$rec"
tc=$("$ROOT/tools/toolchain-check.sh" 2>&1); tcrc=$?
printf '%s\n' "$tc" | tail -n1 | sed 's/^/toolchain check: /' >> "$rec"
[ "$tcrc" = 0 ] || { printf '%s\n' "$tc" >&2; echo "toolchain differs from tools/toolchain.txt: no build" | tee -a "$rec"; exit 1; }
unset PMR171_DEV_PEEK   # a release is never a development build
for i in 1 2; do
  "$ROOT/tools/build-uhsdr.sh" firmware-pmr171 || { echo "build $i failed" | tee -a "$rec"; exit 1; }
  python3 -I "$ROOT/tools/make-update.py" || { echo "make-update $i refused" | tee -a "$rec"; exit 1; }
  cp "$ROOT/build/uhsdr/FW-NEW.bin" "$r/FW-NEW.$i.bin" && cp "$ROOT/build/uhsdr/fw-i40h7-pmr171.elf" "$r/fw.$i.elf" || exit 1
  echo "build $i: $(sha256sum < "$r/FW-NEW.$i.bin" | cut -d' ' -f1) $(stat -c %s "$r/FW-NEW.$i.bin") bytes" >> "$rec"
done
for i in 1 2; do
  [ "$(stat -c %s "$r/FW-NEW.$i.bin")" -lt 1703936 ] || { echo "FW-NEW.$i.bin is 1,703,936 bytes or more" | tee -a "$rec"; exit 1; }
done
if cmp -s "$r/FW-NEW.1.bin" "$r/FW-NEW.2.bin"; then
  cp "$r/FW-NEW.1.bin" "$r/FW-NEW.bin"; echo "result: the two builds are identical" | tee -a "$rec"; cat "$rec"; exit 0
fi
n=$(cmp -l "$r/FW-NEW.1.bin" "$r/FW-NEW.2.bin" 2>/dev/null | wc -l)
{ echo "result: the two builds DIFFER: $n differing bytes (sizes $(stat -c %s "$r/FW-NEW.1.bin") and $(stat -c %s "$r/FW-NEW.2.bin"))"
  echo "where (ELF symbols or sections, from build 1; the image starts at 0x08020000):"
  arm-none-eabi-nm -n -S --defined-only "$r/fw.1.elf" > "$r/nm.1.txt"
  arm-none-eabi-objdump -h "$r/fw.1.elf" > "$r/sections.1.txt"
  python3 -I - "$r/FW-NEW.1.bin" "$r/FW-NEW.2.bin" "$r/nm.1.txt" "$r/sections.1.txt" <<'PY'
import sys, bisect, collections
a, b, nmf, secf = sys.argv[1:5]
A = open(a, "rb").read(); B = open(b, "rb").read()
base = 0x08020000
syms = []
for l in open(nmf):
    p = l.split()
    if len(p) == 4:
        syms.append((int(p[0], 16), int(p[1], 16), p[3]))
syms.sort(); starts = [s[0] for s in syms]
secs = []
ls = open(secf).read().splitlines()
for i, l in enumerate(ls):
    p = l.split()
    if len(p) >= 7 and p[0].isdigit():
        secs.append((int(p[3], 16), int(p[2], 16), p[1]))
def where(addr):
    k = bisect.bisect_right(starts, addr) - 1
    if k >= 0 and syms[k][0] <= addr < syms[k][0] + max(syms[k][1], 1):
        return "symbol " + syms[k][2]
    for s, z, n in secs:
        if s <= addr < s + z:
            return "section " + n
    return "no symbol or section (padding or gap)"
cnt = collections.Counter(); first = {}
for off in range(max(len(A), len(B))):
    if off >= len(A) or off >= len(B) or A[off] != B[off]:
        w = where(base + off); cnt[w] += 1; first.setdefault(w, base + off)
for w, c in cnt.most_common(40):
    print("  %6d bytes in %s (first at 0x%08x)" % (c, w, first[w]))
if len(cnt) > 40: print("  ... and %d more places" % (len(cnt) - 40))
PY
} | tee -a "$rec"
exit 1
