#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# fdv.c against the radio's codec2 (test_fdv's objects, with the H7 library's sine) and, in the container, Debian's
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../../firmware"
make -s build/test_fdv
cc -static -std=gnu11 -O2 -Wall -I../uhsdr/mchf-eclipse/drivers/freedv "$here/fdv.c" "$here/fdv_trig.c" build/fdv/*.o build/h7sin/*.o -o "$1/fdv_ours" -lm
podman run --rm --pull=never --network none -v "$here":/t:ro -v "$1":/w "${DECODER_REFS:-localhost/decoder-refs-pkt}" gcc -O2 -Wall -DDEBIAN /t/fdv.c -o /w/fdv_deb -lcodec2 </dev/null
