#!/bin/bash
# Checks on the first-boot merge result; summary only.
# Start it as: setsid -w nohup tools/merge-check.sh >/dev/null 2>&1 & echo $!  then wait on that pid (tail --pid).
# It writes build/merge-check.txt itself, and a second run while one is going stops at once.
cd ~/Work/pmr171-open-source
mkdir -p build
exec 9>build/merge-check.lock
flock -n 9 || { echo "merge check already running: $(date -u +%H:%MZ)" >&2; exit 1; }
exec >build/merge-check.txt 2>&1
echo "start $(date -u +%H:%MZ) $(git log --oneline -1 | cut -c1-50) fork $(git -C uhsdr rev-parse --short HEAD)"
git submodule update --init -q --depth 1 >/dev/null 2>&1; echo "submodules rc=$?"
for t in both firmware-pmr171 firmware-pmr171-boot firmware-pmr171-negtest firmware-pmr171-rx; do
  out=$(tools/build-uhsdr.sh $t 2>&1); rc=$?; w=$(echo "$out" | grep -o 'warnings=[0-9]*' | tail -1 | cut -d= -f2); wb=$(awk -v t=$t '$1==t{print $2}' tools/warnings-baseline); [ -n "$w" ] && [ -n "$wb" ] && [ "$w" -gt "$wb" ] && rc=9; echo "build $t rc=$rc $(echo "$out" | grep -o 'warnings=[0-9]* errors=[0-9]*' | tail -1) (want $(awk -v t=$t '$1==t{print $2}' tools/warnings-baseline)): $(echo "$out" | tail -2 | tr '\n' ' ' | cut -c1-160)"
done
py=~/Work/.venv/bin/python
elf=$(ls build/uhsdr/*pmr171-boot*.elf 2>/dev/null | head -1)
$py -I tools/check-pmr171-pins.py "$elf" >/dev/null 2>&1; echo "pin check on $elf rc=$? (want 0)"
$py -I tools/check-pmr171-pins.py --full --rx build/uhsdr/fw-i40h7-pmr171-rx.elf >/dev/null 2>&1; echo "pin check on fw-i40h7-pmr171-rx.elf rc=$? (want 0)"
$py -I tools/check-pmr171-pins.py build/uhsdr/fw-i40h7.elf >/dev/null 2>&1; echo "pin check on fw-i40h7.elf rc=$? (want non-zero)"
echo "flash free (B): $(for e in fw-i40h7-pmr171 fw-i40h7-pmr171-rx; do tools/check-pmr171-layout.sh build/uhsdr/$e.elf 2>/dev/null | awk -v e=$e '/^layout: bank 1/ { b2 = 262144 - $12; printf "%s bank 1 %d, sectors 8-9 %d, total %d; ", e, $7, b2, $7 + b2 }'; done)"
for c in tools/panelsim/check.py tools/rfswitch/check.py tools/boardio/check.py tools/boardchips/check.py tools/pinmap/check.py; do l=build/mc-$(basename $(dirname $c)).log; tools/capped.sh $py -I $c >$l 2>&1; r=$?; echo "$c rc=$r"; [ $r -eq 0 ] || grep -i -m3 -E "fail|error|cover" $l | cut -c1-200 | sed "s/^/  /"; done
tools/capped.sh python3 -I -m pytest -q -o tmp_path_retention_policy=failed tools/swd >/dev/null 2>&1; echo "swd tests rc=$?"
tools/capped.sh make -s -C firmware check test >/dev/null 2>&1; echo "firmware check test rc=$?"
tools/capped.sh timeout 600 make -s -C firmware hamlib >/dev/null 2>&1; echo "firmware hamlib rc=$?"
(cd pmr171 && ../tools/capped.sh ~/Work/.venv/bin/python -m pytest -q -o tmp_path_retention_policy=failed >/dev/null 2>&1); echo "pmr171 tests rc=$?"
tools/capped.sh timeout 300 node --test web/test/ >/dev/null 2>&1; echo "web tests rc=$?"
out=$(tools/capped.sh timeout 120 node tools/page-load.js 2>&1); r=$?; echo "web page load rc=$r: $(echo "$out" | tail -1 | cut -c1-200)"
(cd app && ../tools/capped.sh 8G timeout 2400 cargo test -q >/dev/null 2>&1); echo "app cargo tests rc=$?"
tools/capped.sh timeout 200 node tools/mockup-shot.js build/mockup-shot >/dev/null 2>&1; echo "mockup render rc=$? (every scene drawn, no script error)"
echo "fx_tx symbols in the rx image: $(arm-none-eabi-nm build/uhsdr/fw-i40h7-pmr171-rx.elf 2>/dev/null | grep -c fx_tx_) (want 0)"
echo "uhsdr dirty after: $(git -C uhsdr status --short | wc -l)"
# the verdict the pre-push guard reads: every rc as wanted, no fx_tx symbols, the fork clean
fails=$(awk '/\(want non-zero\)/ { if ($0 ~ / rc=0 /) { split($0, a, " rc="); print a[1] } next }
  / rc=[0-9]+/ { match($0, / rc=[0-9]+/); if (substr($0, RSTART + 4, RLENGTH - 4) != "0") { split($0, a, " rc="); print a[1] } next }
  /^fx_tx symbols/ { if ($7 != "0") print "fx_tx symbols"; next }
  /^uhsdr dirty after:/ { if ($NF != "0") print "uhsdr dirty"; next }' build/merge-check.txt | paste -sd ';')
if [ -z "$fails" ]; then echo "result pass"; else echo "result FAIL: $fails"; fi
echo "DONE $(date -u +%H:%MZ)"
