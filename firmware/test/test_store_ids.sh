#!/bin/sh
# store-id-check: the PMR-171 store ids pass the checker, and each broken copy of the header fails it, for its own reason.
# Usage: test_store_ids.sh CHECKER HEADER WORKDIR
set -u
CHK=$1 HDR=$2 DIR=$3
fail=0
mkdir -p "$DIR" || exit 1
python3 -I "$CHK" "$HDR" > "$DIR/real.txt" || { cat "$DIR/real.txt"; echo "store ids: FAIL, the header itself"; exit 1; }
tail -1 "$DIR/real.txt"

# broken NAME SED WORDS: a copy of the header changed by SED must differ from it and fail the checker, which says WORDS
broken() {
    sed -E "$2" "$HDR" > "$DIR/$1.h"
    if cmp -s "$HDR" "$DIR/$1.h"; then
        echo "store ids: FAIL, $1: the edit did not apply (an id moved?)"; fail=1; return
    fi
    if python3 -I "$CHK" "$DIR/$1.h" > "$DIR/$1.txt"; then
        echo "store ids: FAIL, $1: the checker passed a broken header"; fail=1
    elif ! grep -qF "$3" "$DIR/$1.txt"; then
        echo "store ids: FAIL, $1: not for its own reason ($3): $(head -1 "$DIR/$1.txt")"; fail=1
    else
        echo "store ids: $1 caught: $(head -1 "$DIR/$1.txt")"
    fi
}
broken same-id 's/^(#define EEPROM_PMR171_APP_USE_7 +)991\b/\1988/' 'clashes with'
broken in-range 's/^(#define EEPROM_PMR171_TUNER_SEARCH +)877\b/\1900/' 'clashes with'
broken past-end 's/^(#define EEPROM_FIRST_UNUSED +)[0-9]+/\1994/' 'reaches EEPROM_FIRST_UNUSED'
# moved NAME ID WORDS: "Hold TUNE" put on ID
moved() { broken "$1" "s/^(#define EEPROM_PMR171_TUNE_HOLD +)1013\b/\1$2/" "$3"; }
moved uhsdr-id 169 'a UHSDR setting has it'
for i in 7 672 674 876; do moved "old-value-$i" $i 'an older build stored a value there'; done
for i in 330 353; do moved "filter-path-$i" $i "a filter path's"; done
moved reserved 553 'reserved for'
moved claimed 990 'FX.25'
# the free ones under 432 pass
for i in 77 354 413; do
    sed -E "s/^(#define EEPROM_PMR171_TUNE_HOLD +)1013\b/\1$i/" "$HDR" > "$DIR/free.h"
    if cmp -s "$HDR" "$DIR/free.h" || ! python3 -I "$CHK" "$DIR/free.h" > "$DIR/free.txt"; then
        echo "store ids: FAIL, the free id $i refused: $(head -1 "$DIR/free.txt")"; fail=1
    fi
done
[ $fail = 0 ] && echo "store ids: all passed"
exit $fail
