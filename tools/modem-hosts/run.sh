#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# run.sh WORK rtty|shifts|psk|hell|freedv|sstv ... [clean]: builds, then reads our senders' sound with the PC programs in the
# container image localhost/decoder-refs (Debian 13: fldigi, qsstv, xvfb, python3-scipy), with no network. Lines go to WORK/out/results.txt.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$1"; w=$(cd "$1" && pwd); shift
"$here/build.sh" "$w"
exec nice -n 15 podman run --rm --pull=never --network none --cpus "${CPUS:-2}" --memory 2g --memory-swap 2g -e PYTHONDONTWRITEBYTECODE=1 \
  -e FEED_SO=/w/bin/feed-step.so -v "$here":/t:ro -v "$w":/w localhost/decoder-refs python3 /t/check.py "$@" < /dev/null
