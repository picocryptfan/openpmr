#!/bin/bash
# Builds the Linux app's release packages, the .deb and the AppImage, in a container on Ubuntu 22.04
# (tools/app-portable.Containerfile), so they run on distros as old as that. Release builds are made this way:
# a build on the build machine's own system needs its newer glibc (21 Dec 2026: test.11's AppImage, built on a
# glibc 2.44 system, needed GLIBC_2.39 in its binary and up to GLIBC_2.44 in its bundled libraries).
# Usage: tools/build-app-portable.sh R     puts the packages in R/app/, where tools/publish-firmware.sh takes them.
# Builds this script's own checkout (app/, web/ and tools/test-images.txt, which app/src/stick.rs takes in), copied into the
# container; the checkout is not written to.
# Rootless podman. The image openpmr-app-build:<hash of the Containerfile> is built when missing. The cargo
# registry and the target folder are kept in ${XDG_CACHE_HOME:-~/.cache}/openpmr-app-portable between runs, with
# the last build's full log (build.log).
# Waits like tools/build-uhsdr.sh: while a merge check runs, then for the build lock, PMR171_BUILD_WAIT seconds in
# all (60 min by default). Memory capped at 8G (tools/capped.sh and the container's own limit).
set -euo pipefail
[ $# -eq 1 ] || { echo "usage: tools/build-app-portable.sh R" >&2; exit 2; }
R=$1
ROOT=$(cd "$(dirname "$0")/.." && pwd)
command -v podman >/dev/null || { echo "podman not found" >&2; exit 2; }
mkdir -p "$R/app"
OUT=$(cd "$R/app" && pwd)
CACHE=${XDG_CACHE_HOME:-$HOME/.cache}/openpmr-app-portable
mkdir -p "$CACHE/registry" "$CACHE/target"
CF=$ROOT/tools/app-portable.Containerfile
IMG=openpmr-app-build:$(sha256sum "$CF" | cut -c1-12)

# One heavy build at a time: a merge check first, then the build lock tools/build-uhsdr.sh uses.
w=${PMR171_BUILD_WAIT:-3600}
t0=$SECONDS
exec 8>>"${PMR171_MC_LOCK:-${XDG_RUNTIME_DIR:-/tmp}/pmr171-merge-check.lock}"
if ! flock -n -s 8; then
  echo "waiting: a merge check is running (at most $((w / 60)) min)"
  flock -w "$w" -s 8 || { echo "gave up: a merge check ran for $((w / 60)) min"; exit 3; }
fi
exec 8>&-
left=$((w - (SECONDS - t0))); [ "$left" -ge 1 ] || left=1
exec 9>"${XDG_RUNTIME_DIR:-/tmp}/pmr171-build.lock"
flock -w "$left" 9 || { echo "gave up: another build held the lock for $((w / 60)) min"; exit 3; }

if ! podman image exists "$IMG"; then
  echo "building the image $IMG"
  nice -n 10 "$ROOT/tools/capped.sh" 8G podman build --memory=8g -q -t "$IMG" -f "$CF" "$ROOT/tools" >/dev/null
fi
echo "building $(git -C "$ROOT" rev-parse --short HEAD)$(git -C "$ROOT" diff --quiet HEAD -- app web tools/test-images.txt || echo ' with uncommitted changes in app/, web/ or the list') in $IMG"
name=openpmr-app-build-$$
# The container stops with this script, even on Ctrl-C.
trap 'podman rm -f -t 5 "$name" >/dev/null 2>&1 || true' EXIT
nice -n 10 "$ROOT/tools/capped.sh" 8G podman run --rm --init --name "$name" --memory=8g --memory-swap=8g \
  -v "$ROOT/app:/src/app:ro" -v "$ROOT/web:/src/web:ro" -v "$ROOT/tools/test-images.txt:/src/tools/test-images.txt:ro" \
  -v "$CACHE/registry:/opt/cargo/registry" -v "$CACHE/target:/target" -v "$CACHE:/cache" -v "$OUT:/out" \
  -e CARGO_TARGET_DIR=/target -e MARK='OPENPMR ONE-TIME TEST BUILD, NOT TO BE GIVEN TO ANYBODY' "$IMG" bash -c '
    set -euo pipefail
    rm -rf /build && mkdir -p /build && cp -a /src/app /src/web /src/tools /build/
    rm -rf /build/app/target /target/release/bundle
    cd /build/app && { cargo tauri build > /cache/build.log 2>&1 || { tail -30 /cache/build.log; exit 1; }; }
    grep -E "Finished|Built application|Bundling .*(deb|AppImage)" /cache/build.log || true
    # app/link/src/far/once.rs: a program with this mark could be paired from away
    test -s /target/release/openpmr
    if grep -aqF "$MARK" /target/release/openpmr; then echo "this is a test build"; exit 1; fi
    test -n "$(ls /target/release/bundle/deb/*.deb /target/release/bundle/appimage/*.AppImage 2>/dev/null)"
    cp /target/release/bundle/deb/*.deb /target/release/bundle/appimage/*.AppImage /out/'
echo "packages in $OUT:"
ls -l "$OUT" | grep -E '\.(deb|AppImage)$'
( cd "$OUT" && sha256sum ./*.deb ./*.AppImage )
