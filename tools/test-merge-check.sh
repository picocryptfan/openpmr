#!/bin/bash
# Tests tools/merge-check.sh's verdict with stub tools, from a copy under another name (tools/mc-under-test.sh) in a
# temp git repository: never the real script, no build, no build lock, a few seconds a case. Also tests
# tools/build-uhsdr.sh's busy() with stub CPU and memory readings. Usage: tools/test-merge-check.sh [REV]: the scripts
# from commit REV, or from the working tree. One line per case, then "N of M ok"; exit 1 when any case fails.
root=$(cd "$(dirname "$0")/.." && pwd -P); rev=${1:-}
src() { if [ -n "$rev" ]; then git -C "$root" show "$rev:$1"; else cat "$root/$1"; fi; }
T=$(mktemp -d "${TMPDIR:-/tmp}/test-mc.XXXXXX") || exit 2; trap 'rm -rf "${T:?}"' EXIT
R=$T/repo; mkdir -p "$R/tools" "$R/pmr171" "$R/app" "$R/firmware" "$T/venv/bin" "$T/bin" "$T/checks"
src tools/merge-check.sh >"$R/tools/mc-under-test.sh" && src tools/check-record.sh >"$R/tools/check-record.sh" &&
  src tools/job-checks.sh >"$R/tools/jc-under-test.sh" || exit 2
src tools/on-usb.sh >"$R/tools/on-usb.sh" 2>/dev/null || rm -f "$R/tools/on-usb.sh"   # an older REV has none
REALCAT=$(command -v cat) REALAWK=$(command -v awk) REALGIT=$(command -v git); export REALCAT REALAWK REALGIT
# one stub for every tool: STUB_FAIL, STUB_KILL (kills the lane that runs it) and STUB_TRUNC (empties the fw lane's
# file, so that lane still exits 0) match against "tool args @folder"; the negative pin check exits 1, as it should
stub='#!/bin/bash
a="$(basename "$0") $* @$(basename "$PWD")"
# as the real ones: the pin check and nm exit 1 on a missing ELF, with no "pins FAIL" line; STUB_FX: nm lists an fx_tx_ symbol
for f in "$@"; do case "$f" in build/uhsdr/*.elf) case "$a" in *check-pmr171-pins.py*|arm-none-eabi-nm*) [ -e "$f" ] || { echo "No such file: $f"; exit 1; } ;; esac ;; esac; done
case "$a" in *" build/uhsdr/fw-i40h7.elf"*) echo "pins FAIL: PD4"; exit 1 ;; arm-none-eabi-nm*) echo "08000000 T main"; [ -z "$STUB_FX" ] || echo "08000010 T fx_tx_run" ;; esac
[ -n "$STUB_KILL" ] && [[ $a == *"$STUB_KILL"* ]] && kill -9 $PPID
[ -n "$STUB_TRUNC" ] && [[ $a == *"$STUB_TRUNC"* ]] && : >build/mc-lanes/5-fw.txt
[ -n "$STUB_FAIL" ] && [[ $a == *"$STUB_FAIL"* ]] && { if [ -n "$STUB_FAIL_LINE" ]; then for i in 1 2 3 4 5 6 7; do echo "$STUB_FAIL_LINE"; done; else echo "1 failed"; fi; exit 1; }
# STUB_LOG: each call, and for each build whether the merge-check lock is held and PMR171_MERGE_CHECK is set
[ -n "$STUB_LOG" ] && { echo "$a"; case "$a" in build-uhsdr.sh*) flock -n -s "$PMR171_MC_LOCK" true && echo "mclock free" || echo "mclock held, merge check ${PMR171_MERGE_CHECK:-unset}" ;; esac; } >>"$STUB_LOG"
echo "warnings=0 errors=0"
case "$a" in check-pmr171-layout.sh*) echo "layout: bank 1 x x x 1000 x x x x 2000" ;; esac
exit 0'
for f in "$T/venv/bin/python" "$T"/bin/{python3,make,node,cargo,arm-none-eabi-nm} "$R"/tools/{build-uhsdr.sh,check-pmr171-layout.sh,make-twice.sh}; do echo "$stub" >"$f"; done
# a join that loses the lines matching STUB_JOIN_DROP from lane STUB_JOIN and fails, as a full disk would
printf '%s\n' '#!/bin/bash' 'if [ -n "$STUB_JOIN" ] && [ $# -eq 1 ] && [ "$1" = "build/mc-lanes/$STUB_JOIN.txt" ]; then "$REALCAT" "$1" | grep -vF "$STUB_JOIN_DROP"; exit 1; fi' 'exec "$REALCAT" "$@"' >"$T/bin/cat"
# the verdict's awk (the one whose program names "want non-zero") fails with STUB_AWK set
printf '%s\n' '#!/bin/bash' '[ -n "$STUB_AWK" ] && [[ "$*" == *"want non-zero"* ]] && exit 2' 'exec "$REALAWK" "$@"' >"$T/bin/awk"
# git status on uhsdr/ fails with STUB_GIT set
printf '%s\n' '#!/bin/bash' '[ -n "$STUB_GIT" ] && [ "$*" = "status --short -- uhsdr" ] && exit 128' 'exec "$REALGIT" "$@"' >"$T/bin/git"
printf '%s\n' '#!/bin/bash' 'case "$1" in [0-9]*[GM]) shift ;; esac' 'exec "$@"' >"$R/tools/capped.sh"
printf '%s 0\n' both firmware-pmr171 firmware-pmr171-boot firmware-pmr171-negtest firmware-pmr171-rx >"$R/tools/warnings-baseline"
chmod +x "$T"/venv/bin/* "$T"/bin/* "$R"/tools/*; echo build/ >"$R/.gitignore"
git -C "$R" init -q && git -C "$R" add -A && git -C "$R" -c user.name=t -c user.email=t@example.invalid commit -qm t || exit 2
n=0; ok=0
ck() { n=$((n + 1)); if [ "$1" = ok ]; then ok=$((ok + 1)); echo "ok   $2"; else echo "FAIL $2${3:+: $3}"; fi; }
# case NAME RESULT-PATTERN LOG-PATTERN [VAR=VALUE...]: the record's result must match RESULT-PATTERN (a glob) and
# build/merge-check.txt must have a line matching LOG-PATTERN (grep -E; "" for none)
case_() {
  local name=$1 want=$2 log=$3 got; shift 3
  rm -rf "${R:?}/build" "$T/lock"; rm -f "$T"/checks/*
  mkdir -p "$R/build/uhsdr"  # the pin check finds the boot ELF by name; STUB_GONE=NAME: the builds left no NAME.elf
  for e in fw-i40h7 fw-i40h7-pmr171 fw-i40h7-pmr171-boot fw-i40h7-pmr171-rx; do case " $* " in *" STUB_GONE=$e "*) ;; *) : >"$R/build/uhsdr/$e.elf" ;; esac; done
  (cd "$R" && env "$@" PATH="$T/bin:$PATH" OPENPMR_VENV="$T/venv" OPENPMR_CHECKS="$T/checks" MERGE_CHECK_LOCK="$T/lock" PMR171_MC_LOCK="$T/mclock" MERGE_CHECK_USB="$T/usb" \
    timeout 120 bash tools/mc-under-test.sh </dev/null >/dev/null 2>&1)
  got=$(sed -n 's/^result //p' "$T"/checks/*.merge-check 2>/dev/null)
  if [[ $got != $want ]]; then ck no "$name" "result \"$got\", want \"$want\""
  elif [ -n "$log" ] && ! grep -qaE -- "$log" "$R/build/merge-check.txt"; then ck no "$name" "no line matching $log"
  else ck ok "$name"; fi
}
case_ "all pass" "pass" ""
# a probe or the radio on USB: nothing starts, exit 3, and the file names it in place of the last check's result
for u in "0483 3748 ST-Link" "0483 374b ST-Link" "1366 0101 J-Link" "5680 5740 radio" "046d c52b -"; do
  read -r v p w <<<"$u"; mkdir -p "$T/usb/1-1" "$T/usb/1-0"; echo "$v" >"$T/usb/1-1/idVendor"; echo "$p" >"$T/usb/1-1/idProduct"
  if [ "$w" = - ]; then case_ "another USB device ($v:$p) is no matter" "pass" ""
  else
    echo "result pass" >"$R/build/merge-check.txt"; rm -f "$T"/checks/* "$T/stub.log"
    (cd "$R" && env PATH="$T/bin:$PATH" OPENPMR_VENV="$T/venv" OPENPMR_CHECKS="$T/checks" MERGE_CHECK_LOCK="$T/lock" PMR171_MC_LOCK="$T/mclock" \
      MERGE_CHECK_USB="$T/usb" STUB_LOG="$T/stub.log" timeout 120 bash tools/mc-under-test.sh </dev/null >/dev/null 2>&1); r=$?
    [ $r = 3 ] && grep -q "not started: on USB: .*$w ($v:$p)" "$R/build/merge-check.txt" && ! grep -q '^result' "$R/build/merge-check.txt" &&
      [ ! -e "$T/stub.log" ] && [ -z "$(ls "$T/checks")" ] && ck ok "refused with $w $v:$p on USB" || ck no "refused with $w $v:$p on USB" "exit $r, $(head -1 "$R/build/merge-check.txt")"
  fi
done; rm -rf "${T:?}/usb"
case_ "all pass, nothing on USB" "pass" ""
case_ "hw-dump tests fail" "FAIL: hw-dump tests" "^hw-dump tests rc=1" STUB_FAIL="development/hw-dump"
# tools/job-checks.sh: the same refusal, in its own file; without a device its steps run
jc() { (cd "$R" && env PATH="$T/bin:$PATH" OPENPMR_VENV="$T/venv" MERGE_CHECK_USB="$T/usb" STUB_LOG="$T/stub.log" PMR171_MC_LOCK="$T/mclock" \
  timeout 120 bash tools/jc-under-test.sh . none </dev/null >/dev/null 2>&1); }
for u in "0483 3748 ST-Link" "1366 0101 J-Link" "5680 5740 radio" "046d c52b -"; do
  read -r v p w <<<"$u"; mkdir -p "$T/usb/1-1"; echo "$v" >"$T/usb/1-1/idVendor"; echo "$p" >"$T/usb/1-1/idProduct"
  mkdir -p "$R/build"; echo "swd tests rc=0" >"$R/build/job-checks.txt"; rm -f "$T/stub.log"; jc; r=$?
  if [ "$w" = - ]; then
    [ $r = 0 ] && grep -q '^swd tests rc=0' "$R/build/job-checks.txt" && grep -q 'pytest.* tools/swd' "$T/stub.log" && ck ok "job-checks runs with another USB device" || ck no "job-checks runs with another USB device" "exit $r"
  else
    [ $r = 3 ] && grep -q "not started: on USB: .*$w ($v:$p)" "$R/build/job-checks.txt" && ! grep -q 'rc=' "$R/build/job-checks.txt" && [ ! -e "$T/stub.log" ] &&
      ck ok "job-checks refused with $w $v:$p on USB" || ck no "job-checks refused with $w $v:$p on USB" "exit $r, $(head -1 "$R/build/job-checks.txt")"
  fi
done; rm -rf "${T:?}/usb"
# without tools/on-usb.sh neither can tell, so neither starts
mv "$R/tools/on-usb.sh" "$T/on-usb.off" 2>/dev/null; rm -f "$T/stub.log"; jc; r=$?
[ $r = 3 ] && [ ! -e "$T/stub.log" ] && ck ok "job-checks refused without on-usb.sh" || ck no "job-checks refused without on-usb.sh" "exit $r"
mv "$T/on-usb.off" "$R/tools/on-usb.sh" 2>/dev/null
# only the verdict starts with "result": the queue runner reads ^result (pass|FAIL)
c=$(grep -c '^result' "$R/build/merge-check.txt"); m=$(grep -c '^missing result lines rc=0 (want 0)$' "$R/build/merge-check.txt")
[ "$c $m" = "1 1" ] && ck ok "only the verdict line starts with result" || ck no "only the verdict line starts with result" "$c lines start with result, $m missing-lines lines"
# the fw lane's make runs at -j (nproc, at most 4) with its output kept per target; the check holds the
# merge-check lock while its builds run, marks them as its own, and lets it go at its end
mj=$(nproc); [ "$mj" -gt 4 ] && mj=4; rm -f "$T/stub.log"
case_ "all pass, calls logged" "pass" "^builds outside the check wait for it: yes" STUB_LOG="$T/stub.log"
c=$(grep -c "^make -s -j$mj -O -C firmware check test @" "$T/stub.log"); h=$(grep -c '^mclock held, merge check 1$' "$T/stub.log"); f=$(grep -c '^mclock free' "$T/stub.log")
flock -n "$T/mclock" true && e=free || e=held
[ "$c $h $f $e" = "1 5 0 free" ] && ck ok "fw lane at -j$mj; the merge-check lock held through its builds, free after" || ck no "fw lane at -j$mj; the merge-check lock held through its builds, free after" "make -j$mj -O lines $c, builds seeing it held $c/$h, free $f, after the check $e (want 1 5 0 free)"
case_ "a failing phase" "FAIL: *swd tests*" "^swd tests rc=1" STUB_FAIL=tools/swd
# a failing step keeps its output in build/mc-<step>.log, and at most 5 of its failing lines reach the record, their
# rc= written rc: so the verdict names only the step
case_ "a failing step's lines reach the record" "FAIL: firmware check test" "^  FAIL test_stub rc:3$" STUB_FAIL="check test" STUB_FAIL_LINE="FAIL test_stub rc=3"
c=$(grep -c '^  FAIL test_stub rc:3$' "$R/build/merge-check.txt"); l=$(grep -c '^FAIL test_stub rc=3$' "$R/build/mc-fw-test.log" 2>/dev/null)
[ "$c $l" = "5 7" ] && ck ok "at most 5 failing lines, the whole output in build/mc-fw-test.log" || ck no "at most 5 failing lines, the whole output in build/mc-fw-test.log" "record lines $c, log lines $l (want 5 7)"
case_ "a second make that compiles other files" "FAIL: firmware check test" "^firmware check test rc=1" STUB_FAIL=make-twice
case_ "a killed lane" "FAIL: *lanes*" "^lanes rc=[1-9]" STUB_KILL=tools/swd
case_ "a lane that exits 0 with a phase missing" "FAIL: *missing*" "fw 0, cargo" STUB_TRUNC=hamlib
case_ "a failed join that loses a failing line" "FAIL: *" "" STUB_FAIL=tools/swd STUB_JOIN=4-host STUB_JOIN_DROP="swd tests"
case_ "a failed verdict awk" "FAIL: *" "" STUB_AWK=1
case_ "a failed layout check under flash free" "FAIL: *flash free*" "" STUB_FAIL=check-pmr171-layout
case_ "a failed git status under uhsdr dirty" "FAIL: *uhsdr dirty*" "" STUB_GIT=1
# a check that reads a build's ELF fails when there is none (23 Dec 2026: fx_tx counted 0 symbols in no file)
case_ "an fx_tx symbol in the rx image" "FAIL: fx_tx symbols in the rx image" "^fx_tx symbols in the rx image rc=1 \(want 0\)$" STUB_FX=1
case_ "no rx ELF" "FAIL: pin check on fw-i40h7-pmr171-rx.elf;fx_tx symbols in the rx image" "^fx_tx symbols in the rx image rc=1 .*no symbols read" STUB_GONE=fw-i40h7-pmr171-rx
case_ "no OVI40 ELF for the pin check to fail" "FAIL: pin check on fw-i40h7.elf" "^pin check on fw-i40h7.elf rc=0 .*not judged" STUB_GONE=fw-i40h7
case_ "no boot ELF" "FAIL: *missing result lines" "^missing result lines rc=1 .*pin check on build" STUB_GONE=fw-i40h7-pmr171-boot
# the record of a one-parent HEAD has no base or head line; a two-parent HEAD (tools/pr-check-prep.sh's merge of master
# and a pull request's head) records its parents as base and head, between the tree and result lines
grep -q '^base \|^head ' "$T"/checks/*.merge-check && ck no "a one-parent HEAD writes no base or head line" || ck ok "a one-parent HEAD writes no base or head line"
c1=$(git -C "$R" rev-parse HEAD); tt=$(git -C "$R" rev-parse 'HEAD^{tree}'); gi() { git -C "$R" -c user.name=t -c user.email=t@example.invalid "$@"; }
s1=$(gi commit-tree "$tt" -p "$c1" -m side) && mg=$(gi commit-tree "$tt" -p "$c1" -p "$s1" -m merge) && git -C "$R" checkout -q --detach "$mg"
case_ "a two-parent HEAD no check ref names" "pass" ""
grep -q '^base \|^head ' "$T"/checks/*.merge-check && ck no "a merge no check ref names writes no base or head line" || ck ok "a merge no check ref names writes no base or head line"
git -C "$R" update-ref refs/openpmr/check/7 "$mg"
case_ "a check commit named by refs/openpmr/check/7" "pass" ""
bh=$(sed -n '/^tree /,/^result /{/^base \|^head /p}' "$T"/checks/*.merge-check | tr '\n' ' ')
[ "$bh" = "base $c1 head $s1 " ] && ck ok "a check commit records base and head" || ck no "a check commit records base and head" "got \"$bh\""
git -C "$R" checkout -q --detach "$c1"
# busy(): at 99 % CPU a build waits, unless PMR171_BUILD_CPU_WAIT=0 (the merge check's builds); low memory still waits
b=$(src tools/build-uhsdr.sh | sed -n '/^busy() {/,/^}/p')
bz() { ( eval "$b"; cpu_ticks() { local t; t=$(( $(cat "$T/ticks") + 100 )); echo $t >"$T/ticks"; echo "$t 0"; }
  sleep() { :; }; pgrep() { return 1; }; awk() { echo "$mem"; }; echo 0 >"$T/ticks"; busy && echo busy || echo free ); }
r=$(mem=16 bz) r0=$(mem=16 PMR171_BUILD_CPU_WAIT=0 bz) rm=$(mem=2 PMR171_BUILD_CPU_WAIT=0 bz)
[ "$r $r0 $rm" = "busy free busy" ] && ck ok "busy(): CPU wait only for builds outside the merge check" || ck no "busy(): CPU wait only for builds outside the merge check" "default $r, merge check $r0, low memory $rm (want busy free busy)"
# mc_wait(): a build outside a merge check waits while one holds the lock, gives up at its cap, and the check's own
# builds (PMR171_MERGE_CHECK set) don't wait
m=$(src tools/build-uhsdr.sh | sed -n '/^mc_wait() {/,/^}/p'); rm -f "$T/took"
mw() { env "$@" mclock="$T/mclock" bash -c "$m"'; mc_wait $W; echo rc=$?' | tr '\n' ' '; }
( exec 7>"$T/mclock"; flock 7; : >"$T/took"; sleep 3 ) </dev/null >/dev/null 2>&1 & hp=$!
for i in $(seq 50); do [ -e "$T/took" ] && break; sleep 0.1; done  # at most 5 s for the holder to take the lock
w1=$(mw W=1) w2=$(mw W=1 PMR171_MERGE_CHECK=1) w3=$(mw W=10); wait $hp; w4=$(mw W=1)
want="waiting: a merge check is running (at most 0 min) gave up: a merge check ran for 0 min rc=1 |rc=0 |waiting: a merge check is running (at most 0 min) rc=0 |rc=0 "
[ "$w1|$w2|$w3|$w4" = "$want" ] && ck ok "mc_wait(): waits for a merge check, gives up at its cap, not for the check's own builds" || ck no "mc_wait(): waits for a merge check, gives up at its cap, not for the check's own builds" "got \"$w1|$w2|$w3|$w4\""
echo "$ok of $n ok"; [ "$ok" = "$n" ]
