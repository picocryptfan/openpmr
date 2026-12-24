#!/bin/bash
# Checks that the app's AppImage launches, headless, on each system named: a plain container of an official image
# with a display stub (Xvfb), a session bus and the libraries every desktop of that family has (GTK 3, fontconfig,
# mesa's GL, GLES and EGL), or "host", this machine itself with the display stub in a container. Never opens a window
# on the desktop.
# Usage: tools/check-app-launch.sh FILE.AppImage LOGDIR SYSTEM...   SYSTEM: ubuntu:22.04, debian:12, fedora:41,
#   archlinux:latest (any docker.io/library image of those families) or host.
# Pass: the app is still running after HOLD seconds (15 by default) and its output has no missing-library, GLIBC or
# crash line. One line per system; the exit code is the number of systems that failed. Logs in LOGDIR/<system>.log.
set -uo pipefail
[ $# -ge 3 ] || { echo "usage: tools/check-app-launch.sh FILE.AppImage LOGDIR SYSTEM..." >&2; exit 2; }
F=$(readlink -f "$1") L=$2; shift 2
[ -x "$F" ] || { echo "not an executable file: $F" >&2; exit 2; }
mkdir -p "$L"; L=$(cd "$L" && pwd)
HOLD=${HOLD:-15}
BAD='error while loading shared libraries|GLIBC_[0-9.]+. not found|GLIBCXX_[0-9.]+. not found|cannot open shared object|symbol lookup error|Segmentation fault|core dumped|panicked'
# Runs the app for HOLD s; rc 124 means it was still up when timeout stopped it.
RUN="dbus-run-session -- timeout $HOLD /app/OpenPMR.AppImage"
# Only what every desktop of the family has: the display stub and session bus, then GTK 3, fontconfig and mesa's GL,
# GLES, EGL, GBM and drivers (the libraries the AppImage expects from the host, and the GLES that its libepoxy opens).
inst_for() {
  case "$1" in
    ubuntu*|debian*) echo 'apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends xvfb xauth dbus libgtk-3-0 libfontconfig1 libgl1 libegl1 libgles2 libgbm1 libgl1-mesa-dri >/dev/null';;
    fedora*) echo 'dnf install -y -q xorg-x11-server-Xvfb xorg-x11-xauth dbus-daemon which util-linux gtk3 fontconfig libglvnd-gles libglvnd-egl libglvnd-glx mesa-libEGL mesa-libGL mesa-libgbm mesa-dri-drivers >/dev/null';;
    archlinux*) echo 'pacman -Sy --noconfirm --needed xorg-server-xvfb xorg-xauth dbus gtk3 fontconfig libglvnd mesa >/dev/null';;
    *) return 1;;
  esac
}
# The image with the stub added is kept, tagged by its install line, so a rerun needs no download and a changed
# install line never reuses an image an older one made (21 Dec 2026: an image made before GTK 3 was added was reused).
img_for() { echo "localhost/openpmr-launch-${1//[:\/]/-}:$(inst_for "$1" | sha256sum | cut -c1-12)"; }
judge() {  # $1 system, $2 rc, $3 log
  local why
  why=$(grep -m1 -E "$BAD" "$3")
  if [ "$2" -eq 124 ] && [ -z "$why" ]; then echo "$1: pass, up ${HOLD} s, $(grep -c . "$3") output lines"; return 0; fi
  echo "$1: FAIL, rc $2, ${why:-$(tail -1 "$3")}"; return 1
}
fails=0
# No container outlives the script, even when it is stopped (--init below passes the signal into a container).
trap 'podman rm -f -t 2 "openpmr-launch-$$" "openpmr-launch-prep-$$" "openpmr-xvfb-$$" >/dev/null 2>&1' EXIT
trap 'exit 130' INT TERM
for s in "$@"; do
  log=$L/${s//[:\/]/_}.log
  if [ "$s" = host ]; then
    # Xvfb in a container on the host's network: its abstract socket @/tmp/.X11-unix/X<n> serves this machine.
    n=87; while grep -q "@/tmp/.X11-unix/X$n\$" /proc/net/unix; do n=$((n + 1)); done
    x=openpmr-xvfb-$$
    xi=$(img_for ubuntu:22.04)
    podman image exists "$xi" || { echo "host: FAIL, run ubuntu:22.04 first (its image has the stub)"; fails=$((fails + 1)); continue; }
    podman run -d --rm --init --name "$x" --network host "$xi" Xvfb ":$n" -ac -nolisten tcp >/dev/null
    for _ in $(seq 120); do grep -q "@/tmp/.X11-unix/X$n\$" /proc/net/unix && break; timeout 1 tail -f /dev/null; done
    if ! grep -q "@/tmp/.X11-unix/X$n\$" /proc/net/unix; then
      echo "host: FAIL, the display stub did not start in 120 s"; fails=$((fails + 1)); podman rm -f -t 2 "$x" >/dev/null; continue
    fi
    # A clean environment: no Wayland or desktop session bus, a scratch home, so nothing reaches the desktop.
    h=$L/host-home; rm -rf "$h"; mkdir -p "$h/tmp"
    env -i PATH=/usr/bin:/bin HOME="$h" TMPDIR="$h/tmp" DISPLAY=":$n" GDK_BACKEND=x11 APPIMAGE_EXTRACT_AND_RUN=1 \
      dbus-run-session -- timeout "$HOLD" "$F" > "$log" 2>&1
    rc=$?
    podman rm -f -t 2 "$x" >/dev/null
    rm -rf "$h"
  else
    inst=$(inst_for "$s") || { echo "$s: FAIL, no install line for this family"; fails=$((fails + 1)); continue; }
    img=$(img_for "$s")
    if ! podman image exists "$img"; then
      podman run --init --name "openpmr-launch-prep-$$" "docker.io/library/$s" bash -c "$inst" > "$log" 2>&1 \
        && podman commit -q "openpmr-launch-prep-$$" "$img" >/dev/null
      podman rm -f -t 2 "openpmr-launch-prep-$$" >/dev/null 2>&1
      podman image exists "$img" || { echo "$s: FAIL, the display stub did not install: $(tail -1 "$log")"; fails=$((fails + 1)); continue; }
    fi
    podman run --rm --init --name "openpmr-launch-$$" -v "$F:/app/OpenPMR.AppImage:ro" -e APPIMAGE_EXTRACT_AND_RUN=1 \
      "$img" bash -c "xvfb-run -a $RUN" > "$log" 2>&1
    rc=$?
  fi
  judge "$s" "$rc" "$log" || fails=$((fails + 1))
done
exit $fails
