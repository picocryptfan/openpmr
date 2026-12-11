#!/usr/bin/env bash
# Usage: tools/release-files.sh R
# Step 5.4 of docs/release-checklist.md. From R/FW-NEW.bin and the two R/source/*.tar.gz (made by
# tools/source-archive.sh), makes R/out/ with exactly those three files and one SHA256SUMS, then runs
# `sha256sum -c` there. Refuses: R inside a repository, R/out already there, FW-NEW.bin missing or
# 1,703,936 bytes or more (the bootloader's erase would reach sectors 14 and 15), anything but one
# pmr171-open-source-*.tar.gz and one pmr171-uhsdr-*.tar.gz (and the archive script's SHA256SUMS) in
# R/source. Nothing is written on a refusal; on a later failure R/out is removed.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "$1" >&2; exit 2; }
[ $# -eq 1 ] || die "usage: $0 R"
r=$(realpath -m -- "$1")
up=$r; while [ ! -d "$up" ]; do up=$(dirname -- "$up"); done
if git -C "$up" rev-parse --git-dir >/dev/null 2>&1; then die "refused: $r is inside a repository"; fi
[ -d "$r" ] || die "refused: $r is not a folder"
[ ! -e "$r/out" ] && [ ! -L "$r/out" ] || die "refused: $r/out exists"
[ -f "$r/FW-NEW.bin" ] || die "refused: $r/FW-NEW.bin is missing"
size=$(stat -c %s "$r/FW-NEW.bin")
[ "$size" -le 1179648 ] || die "refused: FW-NEW.bin is $size bytes, over 1,179,648: past sector 9, and the stock loader would erase sector 10 on (docs/reports/stock-377-8.md)"
[ -d "$r/source" ] || die "refused: $r/source is missing"
mapfile -t files < <(ls -A -- "$r/source")
main=(); fork=()
for f in "${files[@]}"; do
  case $f in
    pmr171-open-source-*.tar.gz) main+=("$f");;
    pmr171-uhsdr-*.tar.gz) fork+=("$f");;
    SHA256SUMS) ;;
    *) die "refused: extra file in $r/source: $f";;
  esac
  [ -f "$r/source/$f" ] || die "refused: $r/source/$f is not a file"
done
[ ${#main[@]} -eq 1 ] || die "refused: need one pmr171-open-source-*.tar.gz in $r/source, found ${#main[@]}"
[ ${#fork[@]} -eq 1 ] || die "refused: need one pmr171-uhsdr-*.tar.gz in $r/source, found ${#fork[@]}"
mkdir -- "$r/out"
fail() { rm -rf -- "${r:?}/out"; die "failed: $1" 1; }
cp -- "$r/FW-NEW.bin" "$r/source/${main[0]}" "$r/source/${fork[0]}" "$r/out/" || fail "copy"
( cd "$r/out" && sha256sum FW-NEW.bin "${main[0]}" "${fork[0]}" > SHA256SUMS && sha256sum -c SHA256SUMS ) || fail "sha256sum"
[ "$(ls -A "$r/out" | wc -l)" = 4 ] || fail "out/ does not hold exactly 4 files"
echo "release files in $r/out; FW-NEW.bin $(sha256sum "$r/FW-NEW.bin" | cut -d' ' -f1)"
