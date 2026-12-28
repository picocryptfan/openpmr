#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# build.sh WORK: the radio's senders and decoders for this computer, and the sound
# stand-in for fldigi, into WORK/bin. All static, so they run in the container of PC programs too.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); fw=$(cd "$here/../../firmware" && pwd); a=$fw/../uhsdr/mchf-eclipse/drivers
mkdir -p "$1/bin" "$1/o/stub"; w=$(cd "$1" && pwd); s=$w/o/stub
cd "$fw"
for h in $(sed -n 's/^#include "\(.*\)".*/\1/p' "$a"/audio/{rtty,psk}.[ch] "$a"/audio/softdds/*.[ch] | sort -u); do
  case $h in rtty.h|psk.h|softdds.h|dds_table.h|textrx.h|uhsdr_board.h) ;; uhsdr_types.h|arm_math.h) echo '#include "uhsdr_board.h"' > "$s/$h";; *) : > "$s/$h";; esac
done
inc=(-I"$here/stub" -I"$s" -I"$a/audio" -I"$a/audio/softdds" -Idecrx -Ihell -Isstv)
def=(-DPMR171_BOARD -DPMR171_CAT -DUSE_RTTY_PROCESSOR)
# psk.c and softdds.c name no board header of their own: the radio's build gives it to them
for f in rtty psk softdds/softdds softdds/dds_table; do
  gcc -std=gnu11 -O2 -w "${def[@]}" -include uhsdr_board.h "${inc[@]}" -c "$a/audio/$f.c" -o "$w/o/$(basename "$f").o"
done
dec=(decrx/rttyrx.c decrx/pskrx.c decrx/cwrx.c hell/hell.c sstv/sstv.c sstv/sstv_rx.c)
gcc -static -std=gnu11 -O2 -Wall -Wextra "${inc[@]}" "$here/send.c" "${dec[@]}" "$w"/o/{rtty,psk,softdds,dds_table}.o -o "$w/bin/send" -lm
gcc -static -std=gnu11 -O2 -Wall -Wextra "${inc[@]}" "$here/read.c" "${dec[@]}" -o "$w/bin/read" -lm
gcc -std=gnu11 -O2 -w -U_FORTIFY_SOURCE -fPIC -shared "$here/feed.c" -o "$w/bin/feed-step.so" -ldl -lpthread
