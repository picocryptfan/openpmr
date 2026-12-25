#!/usr/bin/env bash
# Usage: tools/release-files.sh [--past-9] R
# Step 5.4 of docs/release-checklist.md. From R/FW-NEW.bin and R/source/pmr171-open-source-*.tar.gz (made by
# tools/source-archive.sh; uhsdr/ is inside it), makes R/out/ with exactly those two files and one SHA256SUMS, then runs
# `sha256sum -c` there. Refuses: R inside a repository, R/out already there, FW-NEW.bin missing or
# over 1,441,792 bytes (past sector 11), or over 1,179,648 (past sector 9) without --past-9, anything but one
# pmr171-open-source-*.tar.gz (and the archive script's SHA256SUMS) in
# R/source, the unknown-board test image and the V/UHF bench image. Nothing is written on a refusal; on a later failure R/out is removed.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "$1" >&2; exit 2; }
past9=0; [ "${1:-}" != --past-9 ] || { past9=1; shift; }
[ $# -eq 1 ] || die "usage: $0 [--past-9] R"
r=$(realpath -m -- "$1")
up=$r; while [ ! -d "$up" ]; do up=$(dirname -- "$up"); done
if git -C "$up" rev-parse --git-dir >/dev/null 2>&1; then die "refused: $r is inside a repository"; fi
[ -d "$r" ] || die "refused: $r is not a folder"
[ ! -e "$r/out" ] && [ ! -L "$r/out" ] || die "refused: $r/out exists"
[ -f "$r/FW-NEW.bin" ] || die "refused: $r/FW-NEW.bin is missing"
size=$(stat -c %s "$r/FW-NEW.bin")
[ "$size" -le 1441792 ] || die "refused: FW-NEW.bin is $size bytes, over 1,441,792: past sector 11, and the stock loader would erase sector 12 on (docs/reports/stock-377-8.md)"
[ "$size" -le 1179648 ] || [ $past9 = 1 ] || die "refused: FW-NEW.bin is $size bytes, over 1,179,648: past sector 9, where no release goes yet (PAST_9 in tools/check-pmr171-layout.sh); --past-9 allows it"
! LC_ALL=C grep -qaF 'PMR171 UNKNOWN BOARD TEST IMAGE' "$r/FW-NEW.bin" || die "refused: FW-NEW.bin is the unknown-board test image (test row A9), never a release"
! LC_ALL=C grep -qaF 'PMR171 VUHF BENCH TEST IMAGE' "$r/FW-NEW.bin" || die "refused: FW-NEW.bin is the V/UHF bench image, never a release"
[ -d "$r/source" ] || die "refused: $r/source is missing"
mapfile -t files < <(ls -A -- "$r/source")
main=()
for f in "${files[@]}"; do
  case $f in
    pmr171-open-source-*.tar.gz) main+=("$f");;
    SHA256SUMS) ;;
    *) die "refused: extra file in $r/source: $f";;
  esac
  [ -f "$r/source/$f" ] || die "refused: $r/source/$f is not a file"
done
[ ${#main[@]} -eq 1 ] || die "refused: need one pmr171-open-source-*.tar.gz in $r/source, found ${#main[@]}"
mkdir -- "$r/out"
fail() { rm -rf -- "${r:?}/out"; die "failed: $1" 1; }
cp -- "$r/FW-NEW.bin" "$r/source/${main[0]}" "$r/out/" || fail "copy"
( cd "$r/out" && sha256sum FW-NEW.bin "${main[0]}" > SHA256SUMS && sha256sum -c SHA256SUMS ) || fail "sha256sum"
[ "$(ls -A "$r/out" | wc -l)" = 3 ] || fail "out/ does not hold exactly 3 files"
[ "$size" -le 1179648 ] || echo "FW-NEW.bin reaches past sector 9: the release notes must say that a radio on 1.0-beta1-test.13 or older needs the release that moves its settings first, started once, or a stick install loses its settings and keys (docs/install.md)"
echo "release files in $r/out; FW-NEW.bin $(sha256sum "$r/FW-NEW.bin" | cut -d' ' -f1)"
