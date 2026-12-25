#!/usr/bin/env bash
# Every tool that makes, checks or sends a release refuses the bench-only V/UHF image (tools/build-uhsdr.sh
# firmware-pmr171-vubench), by its own words, and takes the same file without the bench image's text past that check.
# Usage: tools/test-vubench-refused.sh [IMAGE]   IMAGE: the path of a built image without .elf or .bin; the build target
# gives its own. Without it: a small made-up image and ELF. Writes only in a temporary folder of its own.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
PY=${PY:-${OPENPMR_VENV:-$HOME/Work/.venv}/bin/python}
T=$(mktemp -d "${CLAUDE_JOB_DIR:-${TMPDIR:-/var/tmp}}/vubench-refused.XXXXXX") || exit 2
trap 'rm -rf -- "${T:?}"' EXIT
MARK='PMR171 VUHF BENCH TEST IMAGE' SAY='V/UHF bench image'
pass=0 fail=0
ck() { if [ "$1" = 0 ]; then pass=$((pass+1)); else fail=$((fail+1)); echo "FAIL: $2"; fi; }
cc=arm-none-eabi-gcc

if [ $# -ge 1 ]; then
  cp -- "$1.bin" "$T/bench.bin" && cp -- "$1.elf" "$T/bench.elf" || { echo "no $1.bin and $1.elf"; exit 2; }
  [ ! -f "$1-fwprog.elf" ] || cp -- "$1-fwprog.elf" "$T/bench-fwprog.elf"
else
  # the firmware's own file, so its text and its function's name are the ones a real image has
  "$PY" -I -c 'import struct,sys; sys.stdout.buffer.write(struct.pack("<II",0x24080000,0x080202E9)+bytes(range(256))*16)' > "$T/bench.bin"
  $cc -mcpu=cortex-m7 -mthumb -Os -nostdlib -Wl,--entry=Pmr171VuBench_TestImage -Wl,--gc-sections -ffunction-sections -fdata-sections \
    -DPMR171_VU_BENCH=1 -DPMR171_VU_BENCH_IMAGE -I"$ROOT/firmware/txswitch" -I"$ROOT/firmware/eepromcal" -I"$ROOT/firmware/vubench" \
    "$ROOT/firmware/vubench/vubench.c" -o "$T/bench.elf" -Wl,--unresolved-symbols=ignore-all > "$T/cc.txt" 2>&1 || { head -5 "$T/cc.txt"; echo "no test ELF"; exit 2; }
  arm-none-eabi-objcopy -O binary "$T/bench.elf" "$T/vub.bin" && cat "$T/vub.bin" >> "$T/bench.bin"
fi
LC_ALL=C grep -qaF "$MARK" "$T/bench.bin"; ck $? "the image does not hold the text the tools look for"
# the control: the same bytes with the text broken
"$PY" -I -c 'import sys; m=sys.argv[3].encode(); b=open(sys.argv[1],"rb").read(); open(sys.argv[2],"wb").write(b.replace(m, b"x"*len(m)))' "$T/bench.bin" "$T/plain.bin" "$MARK"

# refuses WHAT COMMAND: the command, run with $1 = bench, says it is the bench image and fails; with $1 = plain it never says so
refuses() {
  local what=$1 fn=$2 o rc
  o=$($fn bench 2>&1 < /dev/null); rc=$?
  [ $rc -ne 0 ] && grep -qF "$SAY" <<<"$o"; ck $? "$what takes it: rc $rc, $(tail -1 <<<"$o" | cut -c1-120)"
  o=$($fn plain 2>&1 < /dev/null)
  ! grep -qF "$SAY" <<<"$o"; ck $? "$what names a file without the text"
}
mu() { rm -f "$T/mu.bin"; "$PY" -I "$ROOT/tools/make-update.py" --past-9 "$T/$1.bin" "$T/mu.bin"; }
rf() { rm -rf "${T:?}/r"; mkdir "$T/r"; cp "$T/$1.bin" "$T/r/FW-NEW.bin"; "$ROOT/tools/release-files.sh" --past-9 "$T/r"; }
pf() { rm -rf "${T:?}/r"; mkdir -p "$T/r/out"; cp "$T/$1.bin" "$T/r/out/FW-NEW.bin"; echo '{}' > "$T/r/out/manifest.json"; GH=false "$ROOT/tools/publish-firmware.sh" "$T/r" testing --dry-run; }
tz() { rm -rf "${T:?}/r"; mkdir -p "$T/r/out"; cp "$T/$1.bin" "$T/r/out/FW-NEW.bin"; : > "$T/r/out/SHA256SUMS"; "$ROOT/tools/tester-zip.sh" "$T/r"; }
cli() { "$PY" -I -c 'import sys; sys.path.insert(0, sys.argv[1]); from pmr171 import fwupdate as f
ok, _, errs, _ = f.check_image(open(sys.argv[2], "rb").read()); print("\n".join(errs)); sys.exit(0 if ok else 1)' "$ROOT/pmr171" "$T/$1.bin"; }
js() { node -e 'const D=require(process.argv[1]); const r=(D.checkImage||D.default.checkImage)(new Uint8Array(require("fs").readFileSync(process.argv[2]))); console.log(r.errs.join("\n")); process.exit(r.ok?0:1)' "$ROOT/web/fwimage.js" "$T/$1.bin"; }
refuses make-update.py mu; [ ! -e "$T/mu.bin" ] || mu bench >/dev/null 2>&1; [ ! -e "$T/mu.bin" ]; ck $? "make-update.py writes a file"
refuses release-files.sh rf
refuses publish-firmware.sh pf
refuses tester-zip.sh tz
refuses "the computer program's update" cli
if command -v node >/dev/null; then refuses "the browser app's update" js; else echo "the browser app's update: skipped, no node"; fi

# the layout check goes by the function's name in the ELF
o=$("$ROOT/tools/check-pmr171-layout.sh" "$T/bench.elf" 2>&1); [ $? -ne 0 ] && grep -qF "$SAY" <<<"$o"; ck $? "the layout check passes the bench image as a release"
o=$("$ROOT/tools/check-pmr171-layout.sh" "$T/bench.elf" --vu-bench-test 2>&1); ! grep -qF -e "$SAY" -e 'no Pmr171VuBench_TestImage' <<<"$o"; ck $? "the layout check refuses the bench image as itself"
printf 'int Reset(void) { return 0; }\n' > "$T/none.c"; $cc -mcpu=cortex-m7 -mthumb -Os -nostdlib -Wl,--entry=Reset "$T/none.c" -o "$T/none.elf"
o=$("$ROOT/tools/check-pmr171-layout.sh" "$T/none.elf" --vu-bench-test 2>&1); grep -qF 'no Pmr171VuBench_TestImage' <<<"$o"; ck $? "--vu-bench-test passes another image"
echo "vubench refusals: $pass passed, $fail failed"
[ "$fail" = 0 ]
