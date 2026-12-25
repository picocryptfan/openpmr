#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# build.sh WORK: the radio's senders and decoders for this computer, codec2's own freedv_rx and freedv_tx, and the sound
# stand-in for fldigi, into WORK/bin. All static, so they run in the container of PC programs too.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); fw=$(cd "$here/../../firmware" && pwd); a=$fw/../uhsdr/mchf-eclipse/drivers
mkdir -p "$1/bin" "$1/o/stub"; w=$(cd "$1" && pwd); s=$w/o/stub
cd "$fw"
make -s build/test_fdv build/codec2-host/src/libcodec2.a > /dev/null
for h in $(sed -n 's/^#include "\(.*\)".*/\1/p' "$a"/audio/{rtty,psk}.[ch] "$a"/audio/softdds/*.[ch] "$a"/audio/filters/filters.h | sort -u); do
  case $h in rtty.h|psk.h|softdds.h|dds_table.h|textrx.h|filters.h|uhsdr_board.h) ;; uhsdr_types.h|arm_math.h) echo '#include "uhsdr_board.h"' > "$s/$h";; *) : > "$s/$h";; esac
done
inc=(-I"$here/stub" -I"$s" -I"$a/audio" -I"$a/audio/softdds" -I"$a/audio/filters" -Idecrx -Ihell -Isstv -I"$a/freedv")
def=(-DPMR171_BOARD -DPMR171_CAT -DUSE_RTTY_PROCESSOR)
# psk.c and softdds.c name no board header of their own: the radio's build gives it to them
for f in rtty psk softdds/softdds softdds/dds_table filters/fir_rx_interpolate_16; do
  gcc -std=gnu11 -O2 -w "${def[@]}" -include uhsdr_board.h "${inc[@]}" -c "$a/audio/$f.c" -o "$w/o/$(basename "$f").o"
done
dec=(decrx/rttyrx.c decrx/pskrx.c decrx/cwrx.c hell/hell.c sstv/sstv.c sstv/sstv_rx.c)
fdv=(build/fdv/*.o build/h7sin/*.o)
gcc -static -std=gnu11 -O2 -Wall -Wextra "${inc[@]}" "$here/send.c" "$here/fdv_trig.c" "${dec[@]}" "$w"/o/{rtty,psk,softdds,dds_table,fir_rx_interpolate_16}.o "${fdv[@]}" -o "$w/bin/send" -lm
gcc -static -std=gnu11 -O2 -Wall -Wextra "${inc[@]}" "$here/read.c" "$here/fdv_trig.c" "${dec[@]}" "${fdv[@]}" -o "$w/bin/read" -lm
for p in freedv_rx freedv_tx; do
  gcc -static -std=gnu11 -O2 -w -D_GNU_SOURCE -Ibuild/codec2-host -Ithird_party/codec2/src "third_party/codec2/src/$p.c" build/codec2-host/src/libcodec2.a -o "$w/bin/$p" -lm
done
gcc -std=gnu11 -O2 -w -U_FORTIFY_SOURCE -fPIC -shared "$here/feed.c" -o "$w/bin/feed-step.so" -ldl -lpthread
cp third_party/codec2/raw/ve9qrp_10s.raw "$w/speech.raw"
