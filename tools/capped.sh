#!/bin/bash
# Runs a command in its own memory-capped systemd unit, so a runaway is killed alone instead of the whole session
# (3 Dec 2026: a looping web test took about 40 GB and systemd-oomd killed the terminal, every agent with it, twice).
# Usage: tools/capped.sh [SIZE] cmd args...   SIZE like 4G or 1500M, default 4G. Every test, simulator and runner
# goes through this. No core files: qemu-user wrote 181 of them, 76 GB, into a worktree on 5 Dec 2026. Exit code is the command's; when the unit fails, a last line gives its result and memory peak.
size=4G
case "$1" in [0-9]*[GM]) size=$1; shift;; esac
[ $# -gt 0 ] || { echo "usage: tools/capped.sh [SIZE] cmd args..." >&2; exit 2; }
# CAPPED_WEIGHT (1 to 10000, 100 without it) is its share of a busy processor beside other units: a merge check asks for more,
# as its tests have time limits (29 Dec 2026).
# No systemd user manager (a CI runner's container, issue #9): a plain cap on the address space (ulimit -v) and no
# core files instead. Where systemctl --user answers, as on a maintainer's machine, nothing below this changes.
# The address-space cap stops Chromium and qemu-arm-static at their start (4G, 22 Dec 2026), so the CI workflow runs
# the browser checks and panelsim under timeout instead.
if ! systemctl --user show-environment >/dev/null 2>&1; then
  n=${size%[GM]}
  case $n in ''|*[!0-9]*) echo "capped.sh: without systemd, SIZE must be whole megabytes or gigabytes (like 4G)" >&2; exit 2;; esac
  case $size in *G) kb=$((n * 1048576));; *) kb=$((n * 1024));; esac
  ( ulimit -v "$kb" && ulimit -c 0 && exec "$@" ); exit $?
fi
unit="capped-$$-$(date +%s%N | tail -c 7)"
systemd-run --user --wait --pipe --quiet --same-dir --unit="$unit" \
  -p MemoryMax="$size" -p MemorySwapMax=0 -p OOMPolicy=kill -p LimitCORE=0 ${CAPPED_WEIGHT:+-p CPUWeight="$CAPPED_WEIGHT"} \
  --setenv=PATH="$PATH" --setenv=HOME="$HOME" ${CLAUDE_JOB_DIR:+--setenv=CLAUDE_JOB_DIR="$CLAUDE_JOB_DIR"} \
  ${VIRTUAL_ENV:+--setenv=VIRTUAL_ENV="$VIRTUAL_ENV"} -- "$@"
rc=$?
if [ $rc -ne 0 ]; then
  res=$(systemctl --user show -p Result --value "$unit" 2>/dev/null)
  peak=$(systemctl --user show -p MemoryPeak --value "$unit" 2>/dev/null)
  [ -n "$res" ] && [ "$res" != success ] && [ "$res" != exit-code ] && echo "capped.sh: $res, memory peak $((${peak:-0}/1048576)) MB of $size" >&2
  systemctl --user reset-failed "$unit" 2>/dev/null
fi
exit $rc
