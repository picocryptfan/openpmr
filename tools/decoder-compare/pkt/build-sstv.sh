#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# the SSTV sender for sstv.py, from firmware/sstv
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../../firmware"
cc -static -std=c11 -O2 -Wall -Wextra -Isstv sstv/sstv.c "$here/tx.c" -o "$1/tx" -lm
