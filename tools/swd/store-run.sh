#!/bin/bash
# store-run: the store-v2 device run (docs/briefs/store-run.md), one runner row per step.
# Usage: tools/swd/store-run.sh [--dry-run] NEW_ELF [OLD_ELF]
#   NEW_ELF  the store-v2 image; OLD_ELF the image to put back (default test.7's)
# Steps: 0 sectors 0, 14, 15 as the backup; 1 save sectors 10-13 (read twice) and a diag of the
# image running now; 2 write NEW_ELF, diag; 3 save 10-13 again: 10-11 must be unchanged (the
# migration never writes them); 4 a forced store fault and the words [4]-[6] after the restart;
# 5 OLD_ELF back, then sectors 10-13 from step 1's file, diag, sectors 0, 14, 15 again.
# A failure in steps 0-1 stops the run (nothing written); from step 2 on it goes to step 5.
# Never writes sectors 0, 14, 15 or the serial EEPROM: the runner's bounds refuse them.
# Needs the owner at the radio and their OK for the writes. Audio stays muted; no key-up.
# STORE_DIR (default ~/Work/pmr171-re/swd, never the repository) and SWD_ARGS (extra runner
# options, such as --backup) may be set. --dry-run prints each row's openocd commands only.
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
    echo "== step 5: $old and the stores back"
    run flash-boot-test "$old" --write || { echo "store-run: step 5 failed at the app's write: run it again, or restore-all --write"; exit 1; }
    if [ -n "$saved" ]; then
        run restore-store --from "$saved" --write || { echo "store-run: step 5 failed at the stores' write: run restore-store --from $saved --write"; exit 1; }
    else
        echo "(dry run: restore-store --from <step 1's sectors10-13.bin> --write)"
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
fi
echo "== step 4: a forced store fault, the words after the restart"
run store-fault "$new" --reset || step_fail 4 "store-fault"
wait_boot
run diag "$new" || step_fail 4 "diag"
back
echo "store-run: all steps done"
