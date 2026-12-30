#!/bin/bash
# The full checks on a pull request merged with master: a worktree at the head after master is merged into it, or
# tools/pr-check-prep.sh's detached worktree at the merge of master and the head; summary only (docs/working.md).
# Start it in the top folder of any worktree of this repository, with that worktree's own copy:
#   setsid -w nohup tools/merge-check.sh >/dev/null 2>&1 & echo $!  then wait on that pid (tail --pid).
# It checks that worktree's own files into its own build/, writes build/merge-check.txt, and records the commit
# and tree it checked (tools/check-record.sh), which tools/pr-merge.sh and the pre-push guard read. One runs at a
# time per clone: a second run while one is going stops at once. Job agents never run it.
root=$(cd "$(dirname "$0")/.." && pwd -P)
[ "$(pwd -P)" = "$root" ] && [ "$(git rev-parse --show-toplevel 2>/dev/null)" = "$root" ] || { echo "merge check: start it in $root's top folder with its own tools/merge-check.sh, not from $(pwd -P)" >&2; exit 2; }
unset PMR171_DEV_PEEK   # its images are never development builds
. tools/check-record.sh
py=${OPENPMR_VENV:-$HOME/Work/.venv}/bin/python
lock=${MERGE_CHECK_LOCK:-$(git rev-parse --path-format=absolute --git-common-dir)/merge-check.lock}
mkdir -p build
exec 9>"$lock"
flock -n 9 || { echo "merge check already running: $(date -u +%H:%MZ)" >&2; exit 1; }
# No check while a probe or the radio is on USB: a check runs its own branch's tests (tools/on-usb.sh says why).
. tools/on-usb.sh || { echo "merge check not started: no tools/on-usb.sh" | tee build/merge-check.txt >&2; exit 3; }
on_usb=$(on_usb)
if [ -n "$on_usb" ]; then  # the old check's result goes too: the queue runner reads that file
  echo "merge check not started: on USB:$on_usb; unplug it first" | tee build/merge-check.txt >&2; exit 3
fi
# Its builds wait up to 3 h for the build lock (tools/build-uhsdr.sh gives up after 25 min by default).
export PMR171_BUILD_WAIT=${PMR171_BUILD_WAIT:-10800}
exec >build/merge-check.txt 2>&1
# The check goes first on the build lock (mcq-speed-4): it holds this lock for its whole run, and a
# tools/build-uhsdr.sh outside it waits while it's held (its own builds have PMR171_MERGE_CHECK set).
export PMR171_MERGE_CHECK=1
exec 8>>"${PMR171_MC_LOCK:-${XDG_RUNTIME_DIR:-/tmp}/pmr171-merge-check.lock}"
flock -w 60 8 && echo "builds outside the check wait for it: yes" || echo "builds outside the check wait for it: no (lock not taken in 60 s)"
c0=$(git rev-parse HEAD); t0=$(git rev-parse 'HEAD^{tree}')
echo "start $(date -u +%H:%MZ) $(git log --oneline -1 | cut -c1-50)"
echo "checked commit $c0 tree $t0"
# a count of git status lines as rc=N; a failed git status gives its own non-zero rc, never a count of 0
gcount() { local o; o=$(git status "$@") || { echo "rc=$? (git status failed)"; return; }; echo "rc=$(printf '%s' "$o" | grep -c .)"; }
echo "files changed or untracked at start $(gcount --porcelain) (want 0: the record is for the commit's tree)"
git submodule update --init -q --depth 1 >/dev/null 2>&1; echo "submodules rc=$?"
# The phases that share no files or build outputs run side by side, in lanes (mcq-speed, 17 Dec 2026: one after
# the other took about 57 min). Each lane writes its own file, gathered into the record when all are done, in the
# order below; build/merge-check-times.txt gets the time each phase ended. The builds lane keeps the build lock
# (tools/build-uhsdr.sh, niced; PMR171_BUILD_CPU_WAIT=0, as the CPU load then is the other lanes'); the cargo tests start when the builds end, so the two biggest compiles never overlap.
L=build/mc-lanes; rm -rf "${L:?}"; mkdir -p "$L"; T=build/merge-check-times.txt; echo "$(date -u +%T) start" >"$T"
tm() { echo "$(date -u +%T) $1" >>"$T"; }
hostcheck() { local c=$1 l r; l=build/mc-$(basename $(dirname $c)).log; tools/capped.sh $py -I $c >$l 2>&1; r=$?; echo "$c rc=$r"; [ $r -eq 0 ] || grep -i -m3 -E "fail|error|cover" $l | cut -c1-200 | sed "s/^/  /"; tm $c; }
# failing RC LOG: a step that sent its output to LOG (build/mc-<step>.log, written anew each run) and failed gets at most 5
# of its failing lines (FAIL, error, not ok: the test names) under its rc line, cut to 200 characters; their " rc="
# is written " rc:", so the verdict reads only the step's own rc line
failing() { [ "$1" -eq 0 ] || grep -a -i -m5 -E "fail|error|not ok|panic" "$2" | sed "s/ rc=/ rc:/g" | cut -c1-200 | sed "s/^/  /"; }
lane_builds() {
  for t in both firmware-pmr171 firmware-pmr171-boot firmware-pmr171-negtest firmware-pmr171-rx; do
    out=$(PMR171_BUILD_CPU_WAIT=0 tools/build-uhsdr.sh $t 2>&1); rc=$?; w=$(echo "$out" | grep -o 'warnings=[0-9]*' | tail -1 | cut -d= -f2); wb=$(awk -v t=$t '$1==t{print $2}' tools/warnings-baseline); [ -n "$w" ] && [ -n "$wb" ] && [ "$w" -gt "$wb" ] && rc=9; echo "build $t rc=$rc $(echo "$out" | grep -o 'warnings=[0-9]* errors=[0-9]*' | tail -1) (want $(awk -v t=$t '$1==t{print $2}' tools/warnings-baseline)): $(echo "$out" | tail -2 | tr '\n' ' ' | cut -c1-160)"
    tm "build $t"
  done
}
lane_elf() {  # reads the builds' ELFs: runs after lane_builds
  elf=$(ls build/uhsdr/*pmr171-boot*.elf 2>/dev/null | head -1)
  $py -I tools/check-pmr171-pins.py "$elf" >build/mc-pins-boot.log 2>&1; r=$?; echo "pin check on $elf rc=$r (want 0)"; failing $r build/mc-pins-boot.log
  $py -I tools/check-pmr171-pins.py --full --rx build/uhsdr/fw-i40h7-pmr171-rx.elf >build/mc-pins-rx.log 2>&1; r=$?; echo "pin check on fw-i40h7-pmr171-rx.elf rc=$r (want 0)"; failing $r build/mc-pins-rx.log
  # a missing or unreadable ELF also gives a non-zero exit: only the check's own "pins FAIL" lines count as its failing
  $py -I tools/check-pmr171-pins.py build/uhsdr/fw-i40h7.elf >build/mc-pins-neg.log 2>&1; r=$?; w=; [ $r -eq 0 ] || grep -q '^pins FAIL' build/mc-pins-neg.log || { r=0; w=": no pins FAIL line, the ELF was not judged"; }
  echo "pin check on fw-i40h7.elf rc=$r (want non-zero)$w"
  ff=; fr=0; for e in fw-i40h7-pmr171 fw-i40h7-pmr171-rx; do  # rc=1 when the layout check or its awk fails or finds no bank 1 line
    o=$(tools/check-pmr171-layout.sh build/uhsdr/$e.elf 2>/dev/null) || fr=1
    s=$(printf '%s\n' "$o" | awk -v e=$e '/^layout: bank 1/ { b2 = $14; printf "%s bank 1 %d, sectors %s %d, total %d; ", e, $7, $11, b2, $7 + b2 }') && [ -n "$s" ] || fr=1; ff=$ff$s
  done; echo "flash free rc=$fr (B): $ff"
  b=$(ls -t build/flash/merge*.elf 2>/dev/null | head -1); out=$(timeout 300 $py -I tools/app-sizes.py --top 10 ${b:+--base "$b"} build/uhsdr/fw-i40h7-pmr171.elf 2>&1) && { echo "app sizes rc=0, top 10 (B), fw-i40h7-pmr171.elf against ${b:-no merge ELF}:"; echo "$out" | sed 's/^/  /'; } || echo "app sizes rc=1: failed: $(echo "$out" | tail -1 | cut -c1-160)"
  tm "pin checks, flash free, app sizes"
  for c in tools/rfswitch/check.py tools/boardio/check.py tools/boardchips/check.py tools/pinmap/check.py; do hostcheck $c; done
}
lane_panelsim() { hostcheck tools/panelsim/check.py; }  # the fork's sources into build/panelsim, no ELF of the builds
lane_fw() {  # firmware/build only (firmware/Makefile builds nothing next to its sources)
  # -j: no two targets of check or test write one file (mcq-speed-4); at most 4 jobs, the machine is shared
  local mj; mj=$(nproc 2>/dev/null) || mj=1; [ "$mj" -gt 4 ] && mj=4
  # then tools/make-twice.sh --lines (seconds): a second make in the folder compiles the same files as the first
  { tools/capped.sh make -s -j"$mj" -O -C firmware NEED_TAGS=1 check test && tools/make-twice.sh --lines; } >build/mc-fw-test.log 2>&1; r=$?; echo "firmware check test rc=$r"; failing $r build/mc-fw-test.log; tm "firmware check test"
  tools/capped.sh timeout 600 make -s -C firmware hamlib >build/mc-fw-hamlib.log 2>&1; r=$?; echo "firmware hamlib rc=$r"; failing $r build/mc-fw-hamlib.log; tm "firmware hamlib"
}
lane_host() {
  out=$($py -I tools/txtick/check.py 2>&1); echo "txtick check rc=$?: $(echo "$out" | tail -1 | cut -c1-200)"; tm "txtick check"
  tools/capped.sh env PMR171_MERGE_CHECK=1 python3 -I -m pytest -q -o tmp_path_retention_policy=failed tools/swd >build/mc-swd-tests.log 2>&1; r=$?; echo "swd tests rc=$r"; failing $r build/mc-swd-tests.log; tm "swd tests"
  tools/capped.sh python3 -I -m pytest -q -o tmp_path_retention_policy=failed development/hw-dump >build/mc-hw-dump-tests.log 2>&1; r=$?; echo "hw-dump tests rc=$r"; failing $r build/mc-hw-dump-tests.log; tm "hw-dump tests"
  tools/capped.sh $py -I -m pytest -q -p no:cacheprovider tools/txtick >build/mc-txtick-tests.log 2>&1; r=$?; echo "txtick tests rc=$r"; failing $r build/mc-txtick-tests.log; tm "txtick tests"
  : >build/mc-tool-script-tests.log; r=0; for t in tools/test-*.py; do $py -I "$t" >>build/mc-tool-script-tests.log 2>&1 || r=1; done; echo "tool script tests rc=$r"; failing $r build/mc-tool-script-tests.log; tm "tool script tests"
  tools/capped.sh $py -I -m pytest -q -p no:cacheprovider -o tmp_path_retention_policy=none tools/js8 >build/mc-js8-tests.log 2>&1; r=$?; echo "js8 word list tests rc=$r"; failing $r build/mc-js8-tests.log; tm "js8 word list tests"
  (cd pmr171 && ../tools/capped.sh $py -m pytest -q -o tmp_path_retention_policy=failed) >build/mc-pmr171-tests.log 2>&1; r=$?; echo "pmr171 tests rc=$r"; failing $r build/mc-pmr171-tests.log; tm "pmr171 tests"
  tools/capped.sh timeout 300 node --test web/test/ >build/mc-web-tests.log 2>&1; r=$?; echo "web tests rc=$r"; failing $r build/mc-web-tests.log; tm "web tests"
  out=$(tools/capped.sh timeout 120 node tools/page-load.js 2>&1); r=$?; echo "web page load rc=$r: $(echo "$out" | tail -1 | cut -c1-200)"; tm "web page load"
  out=$(tools/capped.sh timeout 480 node tools/layout-check.js --jobs 2 2>&1); r=$?; echo "web layout rc=$r: $(echo "$out" | tail -1 | cut -c1-200)"; tm "web layout"
  out=$(FACE_MAX=300000 tools/capped.sh timeout 320 node tools/face-check.js 2>&1); r=$?; echo "web keys rc=$r: $(echo "$out" | tail -1 | cut -c1-200)"; tm "web keys"
  tools/capped.sh timeout 200 node tools/mockup-shot.js build/mockup-shot >/dev/null 2>&1; echo "mockup render rc=$? (every scene drawn, no script error)"; tm "mockup render"
}
lane_cargo() { (cd app && ../tools/capped.sh 8G timeout 2400 cargo test -q >/dev/null 2>&1); echo "app cargo tests rc=$?"; tm "app cargo tests"; }
lanes="1-builds 2-elf 3-panelsim 4-host 5-fw 6-cargo"
# 8>&-: a process a lane leaves behind can't keep the check's place on the build lock after it ends
lane_panelsim >$L/3-panelsim.txt 2>&1 8>&- & p3=$!
lane_host >$L/4-host.txt 2>&1 8>&- & p4=$!
lane_fw >$L/5-fw.txt 2>&1 8>&- & p5=$!
lane_builds >$L/1-builds.txt 2>&1 8>&-; r1=$?
lane_cargo >$L/6-cargo.txt 2>&1 8>&- & p6=$!
lane_elf >$L/2-elf.txt 2>&1 8>&-; r2=$?
wait $p3; r3=$?; wait $p4; r4=$?; wait $p5; r5=$?; wait $p6; r6=$?
jr=0; for f in $lanes; do cat "$L/$f.txt" || jr=1; done  # a failed join (a full disk) fails the check
echo "lanes rc=$((r1 + r2 + r3 + r4 + r5 + r6)) (want 0: builds $r1, elf $r2, panelsim $r3, host $r4, fw $r5, cargo $r6)"
echo "lanes joined rc=$jr (want 0)"
tm "lanes gathered"
# no ELF, or one nm reads no symbols from, is a failure, never a count of 0
if s=$(arm-none-eabi-nm build/uhsdr/fw-i40h7-pmr171-rx.elf 2>/dev/null) && [ -n "$s" ]; then r=$(printf '%s\n' "$s" | grep -c fx_tx_) w=; else r=1 w=": no symbols read from fw-i40h7-pmr171-rx.elf"; fi
echo "fx_tx symbols in the rx image rc=$r (want 0)$w"
echo "uhsdr dirty after $(gcount --short -- uhsdr) (want 0)"
echo "head moved rc=$([ "$(git rev-parse HEAD)" = "$c0" ] && echo 0 || echo 1) (want 0)"
echo "tracked files changed at end $(gcount --porcelain --untracked-files=no) (want 0)"
# every result line is in build/merge-check.txt itself (only the verdict line starts with "result": the queue runner greps it), starts a line and has an rc=: a lane that stopped part-way, or
# a line lost in the writing (a full disk), fails the check, naming what's missing (the 28 phases, then the rest)
want="build both ;build firmware-pmr171 ;build firmware-pmr171-boot ;build firmware-pmr171-negtest ;build firmware-pmr171-rx ;\
pin check on build/;pin check on fw-i40h7-pmr171-rx.elf ;pin check on fw-i40h7.elf ;flash free ;app sizes ;txtick check ;\
tools/panelsim/check.py ;tools/rfswitch/check.py ;tools/boardio/check.py ;tools/boardchips/check.py ;tools/pinmap/check.py ;\
swd tests ;hw-dump tests ;txtick tests ;tool script tests ;firmware check test ;firmware hamlib ;pmr171 tests ;web tests ;web page load ;web layout ;web keys ;\
app cargo tests ;mockup render ;files changed or untracked at start ;submodules ;lanes rc=;lanes joined ;\
fx_tx symbols in the rx image ;uhsdr dirty after ;head moved ;tracked files changed at end "
miss=$(awk -v want="$want" 'BEGIN { n = split(want, w, ";") }
  { for (i = 1; i <= n; i++) if (index($0, w[i]) == 1 && $0 ~ / rc=[0-9]/) seen[i] = 1 }
  END { for (i = 1; i <= n; i++) if (!seen[i]) { sub(/ $/, "", w[i]); printf "%s%s", s, w[i]; s = ";" } }' build/merge-check.txt) || miss="the check itself failed"
echo "missing result lines rc=$([ -z "$miss" ] && echo 0 || echo 1) (want 0)${miss:+: $miss}"
# the verdict the pre-push guard reads: every rc as wanted, no fx_tx symbols, uhsdr/ clean
fl=$(awk '/\(want non-zero\)/ { if ($0 ~ / rc=0 /) { split($0, a, " rc="); print a[1] } next }
  / rc=[0-9]+/ { match($0, / rc=[0-9]+/); if (substr($0, RSTART + 4, RLENGTH - 4) != "0") { split($0, a, " rc="); print a[1] } next }
' build/merge-check.txt) || fl="verdict awk rc=$?"  # a failed awk must not read as no failures
# the join and the missing lines also count when their own line didn't make it into the file
fails=${fl//$'\n'/;}; add() { case ";$fails;" in *";$1;"*) ;; *) fails=${fails:+$fails;}$1 ;; esac; }
[ "$jr" = 0 ] || add "lanes joined"; [ -z "$miss" ] || add "missing result lines"
if [ -z "$fails" ]; then r=pass; else r="FAIL: $fails"; fi
echo "result $r"
# tools/pr-check-prep.sh's check commit (two parents, named by a refs/openpmr/check/* ref) records its parents, and
# tools/pr-merge.sh finds the record by its head; any other merge (master merged into a branch) records neither
b0= h0=; if [ -n "$(git for-each-ref --points-at "$c0" --format=x refs/openpmr/check/ 2>/dev/null)" ] &&
  git rev-parse -q --verify "$c0^2" >/dev/null && ! git rev-parse -q --verify "$c0^3" >/dev/null; then
  b0=$(git rev-parse "$c0^1") h0=$(git rev-parse "$c0^2"); fi
REC_BASE=$b0 REC_HEAD=$h0 rec_write merge-check "$c0" "$t0" "$r" && echo "record $(rec_dir)/$t0.merge-check" || echo "record not written"
echo "DONE $(date -u +%H:%MZ)"
