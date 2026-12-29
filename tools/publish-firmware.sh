#!/bin/bash
# Publishes a firmware release on our repository (public since 6 Dec 2026), for the app's update flow (web/fwlib.js):
# a "testing" release is a GitHub pre-release, a "stable" one a release. Each carries FW-NEW.bin and manifest.json, and,
# when R has them, the source archives and SHA256SUMS (out/), the app's packages (app/*.deb, app/*.AppImage, and the Windows installers app/*-setup.exe and app/*.msi, each only when the file is there; with an installer the notes say
# the installers are not signed) and the
# tester zip (OpenPMR-*.zip). The tag goes on the main commit the source archive names (out/pmr171-open-source-<hash>).
# Usage: tools/publish-firmware.sh R testing|stable [--dry-run]
#   R: a release folder with out/FW-NEW.bin and out/manifest.json (name, version, file, size, sha256, model, variant).
# Refuses a repository that is neither public nor private, a release or tag that exists, a manifest that doesn't match
# the file, and a source archive whose commit this repository doesn't have.
# --dry-run checks everything (reads only) and prints the gh command instead of running it. Publishing needs the
# owner's word. GH names the gh to run (the tests pass a fake).
set -euo pipefail
REPO=picocryptfan/openpmr
GH=${GH:-gh}
die() { echo "refused: $*" >&2; exit 1; }
[ $# -ge 2 ] && [ $# -le 3 ] || { echo "usage: tools/publish-firmware.sh R testing|stable [--dry-run]" >&2; exit 2; }
R=$1 ch=$2 dry=0
case "${3:-}" in --dry-run) dry=1;; '') ;; *) die "unknown option $3";; esac
case "$ch" in testing|stable) ;; *) die "the channel is testing or stable, not $ch";; esac
bin=$R/out/FW-NEW.bin man=$R/out/manifest.json
[ -f "$bin" ] || die "no $bin"
[ -f "$man" ] || die "no $man"
why=$("$(dirname "$0")/not-test-image.sh" "$bin" 2>&1) || die "refused: $why"
version=$(python3 -I - "$bin" "$man" <<'PY'
import hashlib, json, re, sys
b = open(sys.argv[1], 'rb').read()
if b'PMR171_DEV_PEEK' in b: sys.exit('refused: FW-NEW.bin is a development build (PEEK reads its RAM)')
try: m = json.load(open(sys.argv[2]))
except Exception as e: sys.exit('refused: manifest.json is not JSON: %s' % e)
for k, t in (('version', str), ('size', int), ('sha256', str), ('model', str), ('variant', str)):
    if not isinstance(m.get(k), t) or m.get(k) in ('', None): sys.exit('refused: manifest.json has no %s' % k)
if m.get('file', 'FW-NEW.bin') != 'FW-NEW.bin': sys.exit('refused: manifest.json names %s, not FW-NEW.bin' % m['file'])
if m['size'] != len(b): sys.exit('refused: FW-NEW.bin is %d bytes, the manifest gives %d' % (len(b), m['size']))
if m['sha256'] != hashlib.sha256(b).hexdigest(): sys.exit('refused: FW-NEW.bin\'s SHA-256 doesn\'t match the manifest')
if not re.fullmatch(r'[0-9A-Za-z][0-9A-Za-z._+-]*', m['version']): sys.exit('refused: version %r can\'t be a tag' % m['version'])
print(m['version'])
PY
) || exit 1
why=$("$(dirname "$0")/image-has-name.sh" "$bin" "$version" 2>&1) || die "refused: $why"
tag=v$version
vis=$("$GH" repo view "$REPO" --json visibility -q .visibility < /dev/null) || die "can't read $REPO with gh"
[ "$vis" = PUBLIC ] || [ "$vis" = PRIVATE ] || die "$REPO is ${vis:-of unknown visibility}, not public or private"
if "$GH" release view "$tag" -R "$REPO" < /dev/null > /dev/null 2>&1; then die "release $tag exists on $REPO"; fi
if "$GH" api "repos/$REPO/git/ref/tags/$tag" < /dev/null > /dev/null 2>&1; then die "tag $tag exists on $REPO"; fi
files=()
for f in "$R"/out/*.tar.gz "$R"/out/SHA256SUMS "$R"/app/*.deb "$R"/app/*.AppImage "$R"/app/*-setup.exe "$R"/app/*.msi "$R"/OpenPMR-*.zip; do [ -f "$f" ] && files+=("$f"); done
notes="OpenPMR $version, $ch. FW-NEW.bin SHA-256 $(sha256sum "$bin" | cut -c1-64)."
win=0
for f in "${files[@]}"; do case $f in *-setup.exe|*.msi) win=1;; esac; done
[ $win = 0 ] || notes+=" The Windows installers are not signed."   # #82: nothing the workflow builds is signed
args=(release create "$tag" -R "$REPO" --title "OpenPMR $version ($ch)" --notes "$notes")
if [ "$ch" = testing ]; then args+=(--prerelease --latest=false); else args+=(--latest); fi
src=$(ls "$R"/out/pmr171-open-source-*.tar.gz 2>/dev/null | head -1 || true)
if [ -n "$src" ]; then
  h=${src##*-}; h=${h%.tar.gz}
  full=$(git -C "$(dirname "$0")/.." rev-parse --verify --quiet "$h^{commit}") || die "the source archive names $h, which this repository doesn't have"
  args+=(--target "$full")
fi
args+=("$bin" "$man" "${files[@]}")
if [ $dry = 1 ]; then printf 'dry run, would run:'; printf ' %q' "$GH" "${args[@]}"; echo; exit 0; fi
exec "$GH" "${args[@]}" < /dev/null
