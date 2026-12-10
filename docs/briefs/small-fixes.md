# small-fixes: the decoders' mode frequency kept, the clock's zone, daylight and seconds, and the FM close retry's cap

Agent: pmr171-dev, Opus high (firmware code with host tests). Call budget 65, hard: 12 for reading, 33 for the code and host tests, 10 for the builds, 10 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 10 Dec 2026 by the coordinator.

## Why
`docs/reports/queue-audit.md` (branch queue-audit, `git show origin/queue-audit:docs/reports/queue-audit.md`) rows 7, 8 and 12 found three open items a job can do with no device:
- **Decoders come on with their mode** (the owner, 7 Dec 2026): done, but the per-mode last frequency is RAM only, lost at power off (`docs/reports/decoders-mode.md`), where the owner asked that it "starts there next time"; and the "No usual frequency" message is hidden on the FT8, JS8 and WSPR screens.
- **Time zone** (the owner, 7 Dec 2026: "we need to be able to adjust the GPS time for timezone"): the offset row is done (`settings.c:370`, `st_local_hm` `:836`); there is no daylight-time row, no show-seconds setting, and whether the main screen's clock (`pmr171_mainview_glue.c:737`-`:740`) uses the zone is not known.
- **FM close retry** (`docs/reports/image-review.md`): with a dead expander bus, FM's close retries without a cap (`fmchip.c:300`-`:304`).

## Start
Worktree `/home/user/Work/pmr171-wt/small-fixes`, branch `small-fixes` in both repositories. Read by search: the queue-audit rows, `decoders-mode.md`, the settings table and how a setting is saved (`firmware/settings/`), the per-mode frequency memory, the three decoder screens' message, the clock's draw and `LocalTime`, `fmchip.c:290`-`:310` and its tests, `image-review.md` on the FM close.

## What to do
1. **Mode frequency kept**: the per-mode last frequency is saved with the settings (new ids after the last used one, `EEPROM_FIRST_UNUSED` moved and its test updated) and restored at start; the "No usual frequency" message shows where it should. Host tests.
2. **Clock**: a daylight-time row (off or on: one hour added) beside the zone row; a show-seconds row (default as the clock draws now); the main screen's clock and every other shown time use the zone and daylight; GPS, FT8 slots, logs and anything sent over the air or the link stay in UTC (say each place you checked). Host tests, and the Settings app's and the web app's rows if they list settings.
3. **FM close**: the retry capped (a count or a time, with the reason), then a clear state the screen or `diag` can show, as image-review asked. Host tests with a dead bus.

## Leave alone
TX code, `firmware/txswitch/`, `firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/sf-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them), `node --test web/test/` if the web app changed. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/small-fixes.md`, at most 30 lines. Hand back at most 4 lines.
