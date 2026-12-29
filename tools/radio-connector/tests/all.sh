#!/bin/bash
# Everything once, on radios that don't exist. Needs python3, Hamlib's rigctl and rigctld, cc and node. The groups run four at a
# time, since the limits are in real seconds; then the copies with mistakes, about 15 minutes, which the word quick leaves out. The last line says how many failed.
# A simulated PMR-171, from OpenPMR's repository (it needs cc and make, no radio and no cable):
#   make -C firmware build/catsim
#   RADIO_SIM="$PWD/firmware/build/catsim 280" RADIO_SIM_MODEL=40001 bash tools/radio-connector/tests/all.sh quick
# 280 is how many seconds it lives. What it is told about sending it writes to its standard error, and it turns a key-up on 162.550 MHz down.
# RADIO_SANDBOX: a command that each run goes through. RADIO_SIM, RADIO_SIM_MODEL: a simulated radio of your own (with_radio.py).
set -u
cd "$(dirname "$0")/.." || exit 1
page=(--page-hold '{"what": "talk", "on": true}' --page-once '{"what": "message"}')
out=$(mktemp -d) || exit 1
trap 'rm -rf "${out:?}"' EXIT
n=100
group() {                               # a title, and what to run; each with a port of its own
    n=$((n + 1))
    while [ "$(jobs -rp | wc -l)" -ge 4 ]; do wait -n; done
    { echo "== $1"; RADIO_PORT=$((4400 + n)) ${RADIO_SANDBOX:-} timeout 280 "${@:2}" || { r=$?; echo "== FAILED: $1, exit $r"; echo > "$out/$n.failed"; }; } > "$out/$n" 2>&1 < /dev/null &
}
echo "== $(date -u '+%d %b %Y %H:%M UTC'), $(rigctl --version | head -1 | cut -d' ' -f1-3), $(python3 --version)"
sha256sum check.py example/connector.py hamlib/connector.py | cut -c1-12,65-
group "made-up radio" python3 -B check.py example --send "${page[@]}"
for kind in dummy kept shared ${RADIO_SIM:+sim sim-shared}; do
    group "Hamlib connector, $kind" python3 -B tests/with_radio.py "$kind" hamlib --send --hz 14200000
done
group "only listening" python3 -B tests/listen.py kept
[ -z "${RADIO_SIM:-}" ] || group "only listening, sim" python3 -B tests/listen.py sim
group "somebody else beside the Hamlib connector" python3 -B tests/others.py
group "one CW, or two" python3 -B tests/modes.py
group "one connector at a time, and none left" python3 -B tests/ends.py
group "the guard's own unit" python3 -B tests/units.py
group "a rigctl that doesn't end" python3 -B tests/gone.py
group "the computer's clock is set while it sends" python3 -B tests/clock.py
group "the example's page" node tests/page.js
wait
cat "$out"/???
if [ "${1:-}" != quick ]; then
    echo "== copies with one mistake each"
    n=$((n + 1))
    python3 -B tests/broken.py || echo > "$out/$n.failed"
fi
failed=$(find "$out" -name '*.failed' | wc -l)
echo "== end: $((n - 100)) groups, $failed failed"
[ "$failed" = 0 ]
