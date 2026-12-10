# keyslot-fix: the "Key slot" setting's numbering, and a store verdict for radio checks

Agent: pmr171-dev, Opus high (encryption keys: the user's secrets, and a device tool). Call budget 45, hard: 10 for reading, 20 for the code and host tests, 8 for the builds, 7 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
radio-check-5 (`git show origin/radio-check-5:docs/reports/radio-check-5.md`) found: the "Key slot" setting runs 1-4 (`settings.c:427`) but reaches hop as the slot index, and the slots are 0-3 (fork `pmr171_uiapps_glue.c:628`, `pmr171_hop_glue.c:91`, `firmware/.../keyslot.c:21`), so setting 1 uses the second slot and setting 4 finds no key. It also found no command that says whether ours' settings store on the radio is valid (`tools/swd/run.py verify-store` only compares with the 27 Nov stock backup).

## Start
Worktree `/home/user/Work/pmr171-wt/keyslot-fix`, branch `keyslot-fix` in both repositories. Read by search: the places above, every reader of the Key slot setting (hop, encryption, the key loader over the link, the web app's key screen) and how each numbers slots; `docs/protocol.md` (KEY_SET and any slot field); the stock's own numbering if `docs/stock-firmware.md` says it (else not known: say so); `tools/swd/run.py` (`verify-store`, `flash-state`, how ours' store in sectors 12-13 is laid out and checked by the firmware's own store code).

## What to do
1. **Key slot**: one numbering end to end: the setting shows 1-4 and every reader turns it into slot index 0-3 in one place; the link's KEY_SET and the web app use the same slot the setting names. A store saved with the old meaning: say what a user who loaded a key under the old numbering would see after the fix and whether anything should move (no key bytes are ever logged, printed or committed). Host tests: each setting value reaches the right slot in hop and encryption; each fails with its line taken out.
2. **Store verdict**: a `tools/swd/run.py` command (read only) that reads ours' store sectors and says valid or not by the same checks the firmware's store code makes (magic, CRC, sequence: whatever it uses), with a host test on made-up sectors (valid, torn, blank). No flash write, no SWD write.

## Leave alone
TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write. Never write flash sectors 0, 14 or 15 or the serial EEPROM from any code path. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/ks-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them), `python3 -I -m pytest -q tools/swd` and `node --test web/test/` if those changed. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/keyslot-fix.md`, at most 25 lines. Hand back at most 4 lines.
