#!/bin/sh
# store-id-check: the PMR-171 store ids pass the checker, and three broken copies of the header fail it.
# Usage: test_store_ids.sh CHECKER HEADER WORKDIR
set -u
CHK=$1 HDR=$2 DIR=$3
fail=0
mkdir -p "$DIR" || exit 1
python3 -I "$CHK" "$HDR" > "$DIR/real.txt" || { cat "$DIR/real.txt"; echo "store ids: FAIL, the header itself"; exit 1; }
tail -1 "$DIR/real.txt"

# broken NAME SED: a copy of the header changed by SED must differ from it and fail the checker
broken() {
    sed -E "$2" "$HDR" > "$DIR/$1.h"
    if cmp -s "$HDR" "$DIR/$1.h"; then
        echo "store ids: FAIL, $1: the edit did not apply (an id moved?)"; fail=1; return
    fi
    if python3 -I "$CHK" "$DIR/$1.h" > "$DIR/$1.txt"; then
        echo "store ids: FAIL, $1: the checker passed a broken header"; fail=1
    else
        echo "store ids: $1 caught: $(head -1 "$DIR/$1.txt")"
    fi
}
broken same-id 's/^(#define EEPROM_PMR171_APP_USE_7 +)991\b/\1988/'
broken in-range 's/^(#define EEPROM_PMR171_TUNER_SEARCH +)877\b/\1900/'
broken past-end 's/^(#define EEPROM_FIRST_UNUSED +)[0-9]+/\1994/'
[ $fail = 0 ] && echo "store ids: all passed"
exit $fail
