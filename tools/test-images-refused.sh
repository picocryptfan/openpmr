#!/usr/bin/env bash
# Every tool that makes, checks or sends an update refuses each test image of tools/test-images.txt by its text, says which
# one it is, and takes the same file with the text broken past that check. The release scripts also refuse an image that
# doesn't hold the release's name. tools/test-test-images.py runs it. Writes only in a temporary folder of its own.
# Usage: tools/test-images-refused.sh [IMAGE.bin]   IMAGE.bin: a built test image in place of the small made-up ones.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
PY=${PY:-${OPENPMR_VENV:-$HOME/Work/.venv}/bin/python}
T=$(mktemp -d "${CLAUDE_JOB_DIR:-${TMPDIR:-/var/tmp}}/images-refused.XXXXXX") || exit 2
trap 'rm -rf -- "${T:?}"' EXIT
pass=0 fail=0 images=0
ck() { if [ "$1" = 0 ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
rel=$(sed -n 's/^#define PMR171_RELEASE_NAME "\(.*\)"$/\1/p' "$ROOT/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h")

# refuses WHAT COMMAND: the command, run with $1 = bench, says which test image it is and fails; with $1 = plain it never says so
refuses() {
  local what=$1 fn=$2 o rc
  o=$($fn bench 2>&1 < /dev/null); rc=$?
  [ $rc -ne 0 ] && grep -qF -- "$SAY" <<<"$o"; ck $? "$MARK: $what takes it: rc $rc, $(tail -1 <<<"$o" | cut -c1-120)"
  o=$($fn plain 2>&1 < /dev/null)
  ! grep -qF -- "$SAY" <<<"$o"; ck $? "$MARK: $what names a file without the text"
}
mu() { rm -f "$T/mu.bin"; "$PY" -I "$ROOT/tools/make-update.py" --past-9 "$T/$1.bin" "$T/mu.bin"; }
rf() { rm -rf "${T:?}/r"; mkdir "$T/r"; cp "$T/$1.bin" "$T/r/FW-NEW.bin"; "$ROOT/tools/release-files.sh" --past-9 "$T/r"; }
pf() { rm -rf "${T:?}/r"; mkdir -p "$T/r/out"; cp "$T/$1.bin" "$T/r/out/FW-NEW.bin"; echo '{}' > "$T/r/out/manifest.json"; GH=false "$ROOT/tools/publish-firmware.sh" "$T/r" testing --dry-run; }
tz() { rm -rf "${T:?}/r"; mkdir -p "$T/r/out"; cp "$T/$1.bin" "$T/r/out/FW-NEW.bin"; : > "$T/r/out/SHA256SUMS"; "$ROOT/tools/tester-zip.sh" "$T/r"; }
cli() { "$PY" -I -c 'import sys; sys.path.insert(0, sys.argv[1]); from pmr171 import fwupdate as f
ok, _, errs, _ = f.check_image(open(sys.argv[2], "rb").read()); print("\n".join(errs)); sys.exit(0 if ok else 1)' "$ROOT/pmr171" "$T/$1.bin"; }
js() { node -e 'const D=require(process.argv[1]); const r=D.checkImage(new Uint8Array(require("fs").readFileSync(process.argv[2]))); console.log(r.errs.join("\n")); process.exit(r.ok?0:1)' "$ROOT/web/fwimage.js" "$T/$1.bin"; }

while IFS=$'\t' read -r MARK SAY <&3; do
  case $MARK in ''|'#'*) continue ;; esac
  if [ $# -ge 1 ]; then
    LC_ALL=C grep -qaF -- "$MARK" "$1" || continue
    cp -- "$1" "$T/bench.bin" || exit 2
  else   # a made-up image that holds the release name, as a release's does, and the text
    "$PY" -I -c 'import struct,sys; sys.stdout.buffer.write(struct.pack("<II",0x24080000,0x080202E9)+bytes(range(256))*16+sys.argv[1].encode()+b"\0"+sys.argv[2].encode()+b"\0")' "$rel" "$MARK" > "$T/bench.bin"
  fi
  images=$((images+1))
  # the control: the same bytes with the text broken
  "$PY" -I -c 'import sys; m=sys.argv[3].encode(); b=open(sys.argv[1],"rb").read(); assert m in b; open(sys.argv[2],"wb").write(b.replace(m, b"x"*len(m)))' "$T/bench.bin" "$T/plain.bin" "$MARK"
  ck $? "$MARK: not in the image"
  refuses make-update.py mu; mu bench >/dev/null 2>&1; [ ! -e "$T/mu.bin" ]; ck $? "$MARK: make-update.py writes a file"
  refuses release-files.sh rf
  refuses publish-firmware.sh pf
  refuses tester-zip.sh tz
  refuses "the computer program's update" cli
  if command -v node >/dev/null; then refuses "the browser app's update" js; else echo "the browser app's update: skipped, no node"; fi
done 3< "$ROOT/tools/test-images.txt"
[ "$images" -gt 0 ]; ck $? "no text of the list in it: nothing tried"

if [ $# -eq 0 ] && [ -f "$T/plain.bin" ]; then
  # an image with neither a test image's text nor the release's name: the release scripts refuse it by the name
  "$PY" -I -c 'import sys; n=sys.argv[3].encode(); b=open(sys.argv[1],"rb").read(); open(sys.argv[2],"wb").write(b.replace(n, b"V/UHF bench 0123456789"[:len(n)]))' "$T/plain.bin" "$T/noname.bin" "$rel"
  NO="doesn't hold the release name $rel"
  pfm() { rm -rf "${T:?}/r"; mkdir -p "$T/r/out"; cp "$T/$1.bin" "$T/r/out/FW-NEW.bin"
    printf '{"version":"%s","size":%s,"sha256":"%s","model":"PMR-171","variant":"2"}' "$rel" "$(stat -c %s "$T/$1.bin")" "$(sha256sum "$T/$1.bin" | cut -c1-64)" > "$T/r/out/manifest.json"
    GH=false "$ROOT/tools/publish-firmware.sh" "$T/r" testing --dry-run; }
  for f in rf pfm tz; do
    o=$($f noname 2>&1 < /dev/null); rc=$?; [ $rc -ne 0 ] && grep -qF "$NO" <<<"$o"; ck $? "$f takes an image without the release name: rc $rc, $(tail -1 <<<"$o" | cut -c1-120)"
    o=$($f plain 2>&1 < /dev/null); ! grep -qF "$NO" <<<"$o"; ck $? "$f refuses an image that has it"
  done
  # a development image: refused by its mark under the release's name too, and by its own name where the mark is gone
  "$PY" -I -c 'import sys; b=open(sys.argv[1],"rb").read(); n=sys.argv[3].encode()+b"\0"; assert n in b
open(sys.argv[2]+"/mark.bin","wb").write(b+b"PMR171_DEV_PEEK\0"); open(sys.argv[2]+"/devname.bin","wb").write(b.replace(n, n[:-1]+b"-devpeek\0"))' "$T/plain.bin" "$T" "$rel"
  for f in rf pfm tz; do
    o=$($f mark 2>&1 < /dev/null); rc=$?; [ $rc -ne 0 ] && grep -qF "is a development image" <<<"$o" && ! ls "$T/r"/*.zip >/dev/null 2>&1
    ck $? "$f takes a development image: rc $rc, $(tail -1 <<<"$o" | cut -c1-120)"
    o=$($f devname 2>&1 < /dev/null); rc=$?; [ $rc -ne 0 ] && grep -qF "$NO" <<<"$o"; ck $? "$f takes a development image's name: rc $rc, $(tail -1 <<<"$o" | cut -c1-120)"
    o=$($f plain 2>&1 < /dev/null); ! grep -qF "a development image" <<<"$o"; ck $? "$f calls a plain image a development image"
  done
  # the name itself, from the header the firmware is built with
  printf '#include <stdio.h>\n#include "pmr171_version.h"\nint main(void) { puts(Pmr171_FirmwareName()); return 0; }\n' > "$T/name.c"
  relname() { "${CC:-cc}" -DPMR171_BOARD "$@" -I"$ROOT/uhsdr/mchf-eclipse/drivers/pmr171" "$T/name.c" -o "$T/name" && "$T/name"; }
  n=$(relname -DPMR171_FORK_COMMIT='"0123456789"' 2>&1); [ "$n" = "$rel" ]; ck $? "a release's name: $n"
  n=$(relname -DPMR171_FORK_COMMIT='"0123456789"' -DPMR171_DEV_PEEK 2>&1); [ "$n" = "$rel-devpeek" ] && [ ${#n} -le 32 ]; ck $? "a development image's name: $n"
  # a list that is missing or empty refuses everything, it doesn't let everything through
  mkdir -p "$T/t"; cp "$ROOT/tools/not-test-image.sh" "$ROOT/tools/make-update.py" "$ROOT/tools/image_sum.py" "$T/t/"
  for l in none empty; do
    [ $l = none ] || echo '# nothing' > "$T/t/test-images.txt"
    ! "$T/t/not-test-image.sh" "$T/plain.bin" 2>/dev/null; ck $? "$l list: the release scripts' check passes"
    ! "$PY" -I "$T/t/make-update.py" "$T/plain.bin" "$T/t/o.bin" >/dev/null 2>&1 && [ ! -e "$T/t/o.bin" ]; ck $? "$l list: make-update.py makes a file"
  done
fi
echo "test images refused: $images images, $pass passed, $fail failed"
[ "$fail" = 0 ]
