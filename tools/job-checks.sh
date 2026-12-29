#!/bin/bash
# A job's checks in one run, summary only: tools/job-checks.sh [worktree] [build targets...]
# Start it detached and wait on its pid in one call, e.g.
#   setsid -w nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!   (-w keeps that pid alive for the whole run; never find it with pgrep)
#   timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt
# The summary is build/job-checks.txt, the logs build/jc-*.log. Builds wait their turn (one at a time).
# The build target "none" skips the builds (a job that changes no firmware). The venv is $OPENPMR_VENV (default ~/Work/.venv).
unset PMR171_DEV_PEEK   # its images are never development builds
# It doesn't start (exit 3) while a probe or the radio is on USB: it runs the worktree's own tests (tools/on-usb.sh).
here=$(cd "$(dirname "$0")" && pwd) || exit 2
cd "${1:-.}" || exit 2; [ $# -gt 0 ] && shift
targets=${*:-firmware-pmr171 firmware-pmr171-rx}
[ "$targets" = none ] && targets=
mkdir -p build; out=build/job-checks.txt; : > $out
say(){ echo "$*" | tee -a $out; }
. "$here/on-usb.sh" || { say "job checks not started: no tools/on-usb.sh"; exit 3; }
u=$(on_usb); [ -n "$u" ] && { say "job checks not started: on USB:$u; unplug it first"; exit 3; }
py=${OPENPMR_VENV:-$HOME/Work/.venv}/bin/python
say "start $(date -u +%H:%MZ) $(git log --oneline -1 | cut -c1-60)"
$py -I tools/txtick/check.py >build/jc-txtick.log 2>&1; say "txtick check rc=$? $(tail -1 build/jc-txtick.log | cut -c1-120)"
make -s -C firmware check test >build/jc-make.log 2>&1; say "firmware check test rc=$?"
$py -I tools/panelsim/check.py >build/jc-panelsim.log 2>&1; say "panelsim check rc=$?"
timeout 900 $py -m pytest -q -o tmp_path_retention_policy=failed tools/swd >build/jc-swd.log 2>&1; say "swd tests rc=$? $(tail -1 build/jc-swd.log | cut -c1-80)"
[ -n "$targets" ] || say "builds: none (skipped)"
for t in $targets; do
  w0=$(date +%s)
  while p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh'); do
    [ $(( $(date +%s) - w0 )) -gt 3000 ] && { say "build $t gave up: another build ran past 50 min (pid $p)"; exit 3; }
    timeout 300 tail --pid=$p -f /dev/null
  done
  tools/build-uhsdr.sh $t >build/jc-$t.log 2>&1; rc=$?
  wl=$(grep -o 'warnings=[0-9]* errors=[0-9]*' build/jc-$t.log | tail -1); w=${wl#warnings=}; w=${w%% *}
  wb=$(awk -v t=$t '$1==t{print $2}' tools/warnings-baseline)
  [ -n "$w" ] && [ -n "$wb" ] && [ "$w" -gt "$wb" ] && rc=9
  say "build $t rc=$rc $wl (baseline $wb)"
  grep -iE '[0-9]+ failed|FAIL' build/jc-$t.log | grep -v ' 0 failed' | head -3 | tee -a $out
done
say "done $(date -u +%H:%MZ)"
