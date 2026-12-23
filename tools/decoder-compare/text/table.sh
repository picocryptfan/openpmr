#!/usr/bin/env bash
# One table: table.sh WORK MODE [--quick] [...]   MODE as in run.py, or hell, wefax. The result: WORK/out/MODE.log and .jsonl.
# Held still while a merge check runs on this computer, and not started beside one.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); w=$(realpath -m "${1:?work folder}"); m=${2:?mode}; shift 2
[ -x "$w/bin/ours" ] && [ -f "$w/bin/feed.so" ] || bash "$here/build.sh" "$w"
mkdir -p "$w/out" "$w/run"; n=dct-$m; busy() { pgrep -f '[t]ools/merge-check.sh' >/dev/null; }; nap() { read -r -t 5 <> <(:) || true; }
t=0; while busy; do nap; t=$((t+1)); [ $t -lt 2880 ] || { echo "merge checks for four hours: gave up"; exit 1; }; done
case $m in hell|wefax) s=hellfax.py;; verify) s=verify.py;; *) s=run.py;; esac
nice -n 15 podman run -d --rm --name "$n" --network none --cpus 3 -v "$here:/t:ro" -v "$w:/w" decoder-refs sh -c 's=$1; l=$2; shift 2; exec python3 "/t/$s" "$@" >> "/w/out/$l.log" 2>&1' x "$s" "$m" "$m" "$@" > /dev/null
held=0
while podman container exists "$n"; do
  if busy; then [ $held = 1 ] || { podman pause "$n" >/dev/null 2>&1 && held=1; }
  elif [ $held = 1 ]; then podman unpause "$n" >/dev/null 2>&1 && held=0; fi
  nap
done
tail -n 40 "$w/out/$m.log"
