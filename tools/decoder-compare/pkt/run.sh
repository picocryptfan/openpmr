#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# run.sh <work folder> <table> [quick]: builds the radio's decoders for this computer, then makes one table in the
# container of PC programs (localhost/decoder-refs, no network). Tables: aprs, sstv, dsc, freedv.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); fw=$(cd "$here/../../../firmware" && pwd)
w=$(mkdir -p "$1" && cd "$1" && pwd); t=$2; shift 2
img=${DECODER_REFS:-localhost/decoder-refs}
(cd "$fw" && cc -static -std=c11 -O2 -Wall -Wextra -Ifsk -Ipacket -Inavtex -Idsc -Ihell -Isstv -Iwefax -Idecrx \
  decrx/decrx.c fsk/fsk.c packet/afsk.c packet/ax25.c navtex/navtex.c dsc/dsc.c hell/hell.c \
  sstv/sstv.c sstv/sstv_rx.c wefax/wefax_rx.c "$here/rx.c" -o "$w/rx" -lm)
[ ! -x "$here/build-$t.sh" ] || "$here/build-$t.sh" "$w"
exec nice -n 15 podman run --rm --pull=never --network none -e PYTHONDONTWRITEBYTECODE=1 -v "$here":/t:ro -v "$w":/w "$img" python3 /t/"$t".py "$@" </dev/null
