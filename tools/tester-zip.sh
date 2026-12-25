#!/usr/bin/env bash
# Usage: tools/tester-zip.sh R
# Makes R/OpenPMR-<release>.zip (folder OpenPMR-<release>/, the name from uhsdr/'s pmr171_release.h) from the files tools/release-files.sh left
# in R/out: README.md (docs/tester-guide.md), firmware/ (FW-NEW.bin and its SHA256SUMS), app/ (web/ without web/test/,
# with app/firmware/: FW-NEW.bin again and manifest.json, its version, size and SHA-256, for the app's update flow),
# the two start scripts, source/ (the source archive, uhsdr/ inside, and its SHA256SUMS). Never the stock firmware, vendor/, swd/,
# a dump or a key. Refuses an R inside a repository, an existing zip, or an R/out that lacks the files.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_CEILING_DIRECTORIES
die() { echo "$1" >&2; exit 2; }
[ $# -eq 1 ] || die "usage: $0 R"
ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
r=$(realpath -m -- "$1")
up=$r; while [ ! -d "$up" ]; do up=$(dirname -- "$up"); done
if git -C "$up" rev-parse --git-dir >/dev/null 2>&1; then die "refused: $r is inside a repository"; fi
rel=$(sed -n 's/^#define PMR171_RELEASE_NAME "\(.*\)"$/\1/p' "$ROOT/uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h")
[ -n "$rel" ] || die "no PMR171_RELEASE_NAME in uhsdr/mchf-eclipse/drivers/pmr171/pmr171_release.h"
name=OpenPMR-$rel
zip_path="$r/$name.zip"
[ ! -e "$zip_path" ] || die "refused: $zip_path exists"
out="$r/out"
[ -f "$out/FW-NEW.bin" ] && [ -f "$out/SHA256SUMS" ] || die "no FW-NEW.bin and SHA256SUMS in $out"
! LC_ALL=C grep -qaF 'PMR171 UNKNOWN BOARD TEST IMAGE' "$out/FW-NEW.bin" || die "refused: FW-NEW.bin is the unknown-board test image (test row A9), never a release"
! LC_ALL=C grep -qaF 'PMR171 DEV BIAS TEST IMAGE' "$out/FW-NEW.bin" || die "refused: FW-NEW.bin is the bias test image (bias-offset), never a release"
mapfile -t arch < <(cd "$out" && ls *.tar.gz 2>/dev/null)
[ ${#arch[@]} -eq 1 ] || die "expected one source archive in $out, found ${#arch[@]}"
command -v zip >/dev/null || die "zip is not installed"
stage=$(mktemp -d "${CLAUDE_JOB_DIR:-${TMPDIR:-/var/tmp}}/tester-zip.XXXXXX")
trap 'rm -rf -- "${stage:?}"' EXIT
d="$stage/$name"
mkdir -p "$d/firmware" "$d/app" "$d/source"
cp "$ROOT/docs/tester-guide.md" "$d/README.md"
cp "$out/FW-NEW.bin" "$d/firmware/"
( cd "$d/firmware" && grep ' FW-NEW.bin$' "$out/SHA256SUMS" > SHA256SUMS && sha256sum -c SHA256SUMS >/dev/null )
cp "$out/${arch[0]}" "$d/source/"
( cd "$d/source" && grep -E ' (\*)?(pmr171-[a-z-]+-[0-9a-f]+\.tar\.gz)$' "$out/SHA256SUMS" > SHA256SUMS && sha256sum -c SHA256SUMS >/dev/null )
# The app: tracked files of web/ only, none under web/test/.
git -C "$ROOT" ls-files -z web | while IFS= read -r -d '' f; do
  case "$f" in web/test/*) continue;; esac
  mkdir -p "$d/app/$(dirname "${f#web/}")"; cp "$ROOT/$f" "$d/app/${f#web/}"
done
# The firmware built into the app: the same FW-NEW.bin and a manifest the update flow checks it against.
mkdir -p "$d/app/firmware"
cp "$d/firmware/FW-NEW.bin" "$d/app/firmware/"
python3 - "$d/app/firmware" "${name#OpenPMR-}" "$out" <<'PY'
import hashlib, json, os, sys
d, version, out = sys.argv[1], sys.argv[2], sys.argv[3]
b = open(os.path.join(d, 'FW-NEW.bin'), 'rb').read()
m = {'name': 'OpenPMR', 'version': version, 'file': 'FW-NEW.bin', 'size': len(b), 'sha256': hashlib.sha256(b).hexdigest(),
     'model': 'PMR-171', 'variant': 'default'}
# the same manifest in out/, where tools/publish-firmware.sh takes it from
for p in (os.path.join(d, 'manifest.json'), os.path.join(out, 'manifest.json')): json.dump(m, open(p, 'w'), indent=1)
PY
[ "$(find "$d/app/firmware" -type f | wc -l)" = 2 ] || die "refused: app/firmware/ holds other files"
cp "$ROOT/tools/tester/start-linux.sh" "$ROOT/tools/tester/start-windows.bat" "$ROOT/tools/tester/start-windows.ps1" "$ROOT/tools/tester/50-openpmr-dfu.rules" "$d/"
chmod +x "$d/start-linux.sh"
# Refusals: nothing proprietary or private may be in the folder.
if find "$d" \( -name '*.pem' -o -name '*.key' -o -name 'flash_*.bin' -o -name '*.dump' -o -path '*/vendor/*' -o -path '*/swd/*' \) | grep -q .; then
  die "refused: a key, dump, vendor or swd file is in the package"
fi
[ "$(find "$d/firmware" -type f | wc -l)" = 2 ] || die "refused: firmware/ holds other files"
( cd "$stage" && zip -q -r -X "$zip_path" "$name" )
echo "$zip_path $(stat -c %s "$zip_path") bytes"
