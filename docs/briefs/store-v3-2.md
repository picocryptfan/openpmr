# store-v3-2: finish store-v3: the HELLO_ACK bit, store-check for CHS2, mutants and the checks not run

Agent: pmr171-dev, Opus high (the stores hold every user's settings, keys and channels). Call budget 50, hard: 6 for reading, 22 for the code and tests, 14 for checks and mutants, 8 for builds and the report. Run times on this busy machine: a build 3-6 min, `test_chs2` about 8 min, panelsim over 10 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write exactly what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Never print, copy or keep key slot bytes; host tests use made-up keys. Written 11 Dec 2026 by the coordinator.

## Why
`docs/reports/store-v3.md` (this branch) § Next lists what store-v3 left: the full tests on its final commit, the mutants, item 3 (HELLO_ACK reports CHS2), `tools/swd/run.py store-check` reading CHS2, panelsim, and the web client's test for TX reason 17 (`TXR_STORE`). An xhigh review follows this job, then a radio run.

## Start
Worktrees `/home/user/Work/pmr171-wt/store-v3-2` and its `uhsdr/`, branch `store-v3-2` in both (on store-v3: main 63b32bfb, fork 2c42d6fa). Read by search: `docs/reports/store-v3.md`, `firmware/chanstore/chs2.[ch]` (`header_kind`, `scan_log`, the reserve, `set_ext`), the HELLO_ACK capability bits (`firmware/oproto/`, `docs/protocol.md`, `web/oproto.js`, `pmr171/pmr171/oproto.py`), `tools/swd/run.py` store-check (`chs_header` and the layout 3 code from `storecheck-l3`) and its tests in `tools/swd/test_run.py`, the TX refusal texts in `web/` and their test.

## What to do
1. **HELLO_ACK bit**: the radio reports CHS2 when its store is CHS2 (the later cable rule: an image past sector 9 only to a radio reporting it); `docs/protocol.md`; both clients parse and show it; tests in firmware, web and `pmr171/`, each failing with its line taken out.
2. **store-check**: reads a CHS2 store (header 0x83, base, inline map, the log's entries including the 4- and 5-word chan+ext ones), judged by the firmware's own checks, and still layouts 2 and 3; names what it found. Read only, no SWD write. Host tests on made-up sectors: a valid CHS2 with every entry kind, a torn entry, the never-released 0x82 base (read only), layouts 2 and 3 still valid, an unknown layout (rc 3).
3. **TX reason 17**: the web app names it, with its test; the `pmr171/` client too if it lists reasons.
4. **Mutants**: the five in store-v3's Next item 2, each under `tools/capped.sh`, each failing a test; any that survives gets a test.
5. **Checks on the final commit**: `make -C firmware test check` (under `tools/capped.sh`), `tools/capped.sh python3 -I -m pytest -q tools/swd` to the end, `node --test web/test/`, `node tools/page-load.js`, the `pmr171/` tests, panelsim, and `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, bank 1 free).

## Leave alone
The TX path and protections (the reason text only), the calibration code and the serial EEPROM, sectors 0, 14, 15, the update tools' sector limits, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/sv32-*`.

## Report
Add a `## store-v3-2` section to `docs/reports/store-v3.md` (at most 15 lines): each item, test counts, mutants, bank 1, and anything still left. Commit and push after each item, in both repositories. Hand back at most 3 lines, naming every check not run.
