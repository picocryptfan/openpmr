#!/bin/bash
# test_mode_parts.sh [LOGDIR]: test_mode_send.py and test_mode_guard.py whole, in parts that share nothing, two at a time.
# Every test with a made-up radio runs on two images, test.15 and batch-12c: one part each. The rest, and the watchdog's, go with the
# first. The counts of the parts are checked against the whole's, so none is left out. PYTEST_RUN: what goes before python3, a sandbox
# or a memory cap. The last line is "0 failed" or what is wrong; the exit code says the same.
set -uo pipefail
cd "$(dirname "$(readlink -f "$0")")" || exit 2
D=${1:-$(mktemp -d)}; mkdir -p "$D" || exit 2
read -r -a RUN <<< "${PYTEST_RUN:-}"
FILES="test_mode_send.py test_mode_guard.py"
OPT="-q -p no:cacheprovider -o tmp_path_retention_policy=none"
count() { "${RUN[@]}" python3 -m pytest $OPT --collect-only "$@" $FILES < /dev/null 2>/dev/null | grep -c '::'; }
all=$(count); a=$(count -k "not batch-12c"); b=$(count -k "batch-12c")
[ "$all" -gt 0 ] && [ $((a + b)) -eq "$all" ] || { echo "the parts hold $a and $b tests, the whole $all"; exit 1; }
"${RUN[@]}" python3 -m pytest $OPT -k "not batch-12c" --basetemp "$D/tmp-a" $FILES > "$D/a.log" 2>&1 < /dev/null & pa=$!
"${RUN[@]}" python3 -m pytest $OPT -k "batch-12c" --basetemp "$D/tmp-b" $FILES > "$D/b.log" 2>&1 < /dev/null & pb=$!
wait $pa; ra=$?
wait $pb; rb=$?
rm -rf "${D:?}/tmp-a" "${D:?}/tmp-b"
grep -h '^FAILED\|^ERROR' "$D/a.log" "$D/b.log" | cut -c1-200 | head -40
tail -qn 1 "$D/a.log" "$D/b.log"
done_n=$(tail -qn 1 "$D/a.log" "$D/b.log" | grep -oE '[0-9]+ (passed|skipped)' | awk '{n += $1} END {print n + 0}')
[ $ra -eq 0 ] && [ $rb -eq 0 ] && [ "$done_n" -eq "$all" ] && { echo "$all tests in two parts: 0 failed"; exit 0; }
echo "$all tests, $done_n passed or skipped, the parts ended $ra and $rb"
exit 1
