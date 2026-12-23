#!/usr/bin/env bash
# Builds our side (static, so it runs in the container too) and the sound stand-in into the work folder: build.sh WORK
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); fw=$here/../../../firmware; w=${1:?work folder}; mkdir -p "$w/bin"
inc=(); for d in arena decrx fsk packet navtex dsc hell sstv wefax olivia rsmp sbflip; do inc+=(-I"$fw/$d"); done
(cd "$fw" && gcc -std=c11 -O2 -Wall -Wextra "${inc[@]}" "$here/ours.c" arena/arena.c rsmp/rsmp.c olivia/ol_core.c olivia/ol_tx.c olivia/ol_rx.c \
  decrx/{decrx,cwrx,rttyrx,pskrx}.c fsk/fsk.c packet/{afsk,ax25}.c navtex/navtex.c dsc/dsc.c hell/hell.c sstv/{sstv,sstv_rx}.c \
  wefax/wefax_rx.c -o "$w/bin/ours" -static -lm)
gcc -O2 -Wall -fPIC -shared "$here/feed.c" -o "$w/bin/feed.so"
cp "$fw/decrx/varicode.inc" "$w/bin/"
