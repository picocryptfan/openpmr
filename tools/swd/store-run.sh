#!/bin/bash
# store-run: the store-v2 device run (docs/briefs/store-run.md), one runner row per step.
# Usage: tools/swd/store-run.sh [--dry-run] NEW_ELF [OLD_ELF]
#   NEW_ELF  the store-v2 image; OLD_ELF the image to put back (default test.7's)
# Steps: 0 sectors 0, 14, 15 as the backup; 1 save sectors 10-13 (read twice) and a diag of the
# image running now; 2 write NEW_ELF, diag; 3 save 10-13 again: 10-11 must be unchanged (the
# migration never writes them), and storedump compare must find every setting, key and channel
# of step 1's stores in the CHS2 store; 4 a forced store fault and the words [4]-[6] after the
# restart; 5 step 1's sectors 10-13, then OLD_ELF, in one halted session with one reset (OLD_ELF
# never runs on the new store), diag, sectors 0, 14, 15 again.
# A failure in steps 0-1 stops the run (nothing written); from step 2 on it goes to step 5.
# Never writes sectors 0, 14, 15 or the serial EEPROM: the runner's bounds refuse them.
# Needs the owner at the radio and their OK for the writes. Audio stays muted; no key-up.
# STORE_DIR (default ~/Work/pmr171-re/swd, never the repository) and SWD_ARGS (extra runner
# options, such as --backup) may be set. --dry-run prints each row's openocd commands only.
# STOREDUMP: a built tools/swd/storedump (default: make -C firmware build/storedump, which needs
# the fork at uhsdr/).
set -u
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
dry=""
[ "${1:-}" = --dry-run ] && { dry=--dry-run; shift; }
new=${1:?usage: store-run.sh [--dry-run] NEW_ELF [OLD_ELF]}
old=${2:-$HOME/Work/rc/1.0-beta1-test.7/fw.1.elf}
store_dir=${STORE_DIR:-$HOME/Work/pmr171-re/swd}
case "$(realpath -m "$store_dir")/" in "$repo"/*) echo "store-run: $store_dir is in the repository: refused"; exit 2;; esac
for f in "$new" "$old"; do [ -f "$f" ] || { echo "store-run: no file $f"; exit 2; }; done
dump=${STOREDUMP:-$repo/firmware/build/storedump}
if [ -z "${STOREDUMP:-}" ]; then
    make -s -C "$repo/firmware" build/storedump > /dev/null 2>&1 < /dev/null ||
        { echo "store-run: can't build storedump (make -C firmware build/storedump; it needs the fork at uhsdr/): nothing written"; exit 2; }
fi
[ -x "$dump" ] || { echo "store-run: no storedump at $dump: nothing written"; exit 2; }
out=""
saved=""

run() {    # one runner row; its output printed and kept in $out
    echo "== $*"
    # shellcheck disable=SC2086
    out=$(python3 -I "$here/run.py" "$@" $dry --store-dir "$store_dir" ${SWD_ARGS:-} < /dev/null 2>&1)
    local rc=$?
    printf '%s\n' "$out"
    return $rc
}
wait_boot() { [ -n "$dry" ] || { echo "(30 s for the boot)"; sleep 30; }; }
no_problems() { [ -n "$dry" ] || grep -q '^problems: none$' <<< "$out"; }
saved_path() { sed -n 's/^saved: //p' <<< "$out" | tail -1; }

back() {   # step 5
    echo "== step 5: step 1's stores, then $old, in one halted session; one reset"
    if [ -n "$saved" ]; then
        run flash-boot-test "$old" --from "$saved" --write ||
            { echo "store-run: step 5 failed: run flash-boot-test $old --from $saved --write again, or restore-all --write"; exit 1; }
    else
        echo "(dry run: flash-boot-test OLD_ELF --from <step 1's sectors10-13.bin> --write; the app's part:)"
        run flash-boot-test "$old" --write || exit 1
    fi
    wait_boot
    run diag "$old" && no_problems || { echo "store-run: step 5: diag shows problems"; exit 1; }
    run verify-protected || { echo "store-run: step 5: sectors 0, 14, 15 differ from the backup"; exit 1; }
    echo "store-run: step 5 done: $old running on the stores of step 1"
}
step_fail() { echo "store-run: step $1 failed: $2; going to step 5"; back; exit 1; }

echo "== step 0: sectors 0, 14, 15 as the backup"
run verify-protected || { echo "store-run: step 0 failed: nothing written"; exit 1; }
echo "== step 1: sectors 10-13 saved, and the running image's diag"
run save-store --span 10-13 || { echo "store-run: step 1 failed: nothing written"; exit 1; }
saved=$(saved_path)
[ -n "$saved" ] || [ -n "$dry" ] || { echo "store-run: step 1: no saved file named: nothing written"; exit 1; }
run diag "$old" || { echo "store-run: step 1 failed at diag: nothing written"; exit 1; }
echo "== step 2: $new written"
run flash-boot-test "$new" --write || step_fail 2 "the write"
wait_boot
run diag "$new" && no_problems || step_fail 2 "diag shows problems (migration or store)"
echo "== step 3: the stores after the migration"
run save-store --span 10-13 || step_fail 3 "the save"
after=$(saved_path)
if [ -z "$dry" ]; then
    cmp -s -n $((2 * 0x20000)) "$saved" "$after" || step_fail 3 "sectors 10-11 changed by the migration"
    echo "sectors 10-11 unchanged; 12-13: $(cmp -s "$saved" "$after" && echo unchanged || echo changed)"
    echo "== storedump compare $saved $after"
    "$dump" compare "$saved" "$after" < /dev/null
    case $? in
        0) ;;
        3) step_fail 3 "the channels can't be checked: step 1's image holds no CHS1 store" ;;
        *) step_fail 3 "a setting, key or channel didn't come over (the lines above)" ;;
    esac
else
    echo "(dry run: storedump compare <step 1's sectors10-13.bin> <step 3's>)"
fi
echo "== step 4: a forced store fault, the words after the restart"
run store-fault "$new" --reset || step_fail 4 "store-fault"
wait_boot
run diag "$new" || step_fail 4 "diag"
back
echo "store-run: all steps done"
