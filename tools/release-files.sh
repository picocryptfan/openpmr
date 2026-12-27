#!/usr/bin/env bash
# Usage: tools/release-files.sh [--past-9] R
# Step 5.4 of docs/release-checklist.md. From R/FW-NEW.bin and R/source/pmr171-open-source-*.tar.gz (made by
# tools/source-archive.sh; uhsdr/ is inside it), makes R/out/ with exactly those two files and one SHA256SUMS, then runs
# `sha256sum -c` there. Refuses: R inside a repository, R/out already there, FW-NEW.bin missing or
# over 1,441,792 bytes (past sector 11), or over 1,179,648 (past sector 9) without --past-9 unless PAST_9 is 1 in
# tools/check-pmr171-layout.sh beside this script and the image has the OpenPMR model mark, anything but one
# pmr171-open-source-*.tar.gz (and the archive script's SHA256SUMS) in
# R/source, a test image (tools/test-images.txt),
# and an image without this checkout's release name (pmr171_release.h) in it. Nothing is written on a refusal; on a later failure R/out is removed.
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
if [ "$size" -gt 1179648 ] && [ $past9 != 1 ]; then
  over="refused: FW-NEW.bin is $size bytes, over 1,179,648: past sector 9,"
  grep -qx 'PAST_9=1' "$(dirname -- "$(realpath -- "$0")")/check-pmr171-layout.sh" 2>/dev/null ||
    die "$over where no image of this tree may go (PAST_9 is not 1 in tools/check-pmr171-layout.sh); --past-9 allows it"
  # vector word 7's top three bytes, "OPM" (firmware/fwwriter/fw_mark.h)
  [ "$(od -An -tx1 -j29 -N3 "$r/FW-NEW.bin" | tr -d ' ')" = 4f504d ] || die "$over and has no OpenPMR model mark, as a stock firmware file; --past-9 allows it"
fi
why=$("$(dirname "$0")/not-test-image.sh" "$r/FW-NEW.bin" 2>&1) || die "refused: $why"
rel=$(sed -n 's/^#define PMR171_RELEASE_NAME "\(.*\)"$/\1/p' "$(dirname "$0")/../uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h")
why=$("$(dirname "$0")/image-has-name.sh" "$r/FW-NEW.bin" "$rel" 2>&1) || die "refused: $why"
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
[ "$size" -le 1179648 ] || echo "FW-NEW.bin reaches past sector 9: the release notes must say that a radio on 1.0-beta1-test.13 or older needs the release that moves its settings first (1.0-beta1-test.14 or test.15), started once, or a stick install loses its settings and keys, and that over the cable the radio must run 1.0-beta1-test.15 or later (docs/install.md)"
echo "release files in $r/out; FW-NEW.bin $(sha256sum "$r/FW-NEW.bin" | cut -d' ' -f1)"
