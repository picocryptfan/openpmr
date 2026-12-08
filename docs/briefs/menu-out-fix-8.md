# menu-out-fix-8: menu-out-review-3's findings, the band scale rows first

Agent: pmr171-dev, Opus high (TX power). Call budget 40, hard: 4 for reading, 26 for the fixes and tests, 10 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/menu-out`, branch `menu-out` in both repositories (main 805e8b95, fork e93ef829). Read `docs/reports/menu-out-review-3.md` (each finding with its file:line), then the code it names.

1. **The band scale bits** (`FLAGS2_LOW_BAND_BIAS_REDUCE`, `FLAGS2_HIGH_BAND_BIAS_REDUCE`): their rows come out and both bits go on HELD with the reason (they change the power divisor from /400 to /100, so a toggle quadruples the drive against the calibration). The store's saved bits stay as they are. A test that fails if either bit gets a row again.
2. **Split TX neighbours**: fix-6's between-band factor takes its neighbours from the TX frequency, not `df.tune_old`. A test with RX and TX in different bands, failing before.
3. **Outside every band of the set** (below the lowest, above the highest): the factor comes from the nearest calibrated band, never UHSDR's defaults; say what the stock import sets for those bands. A test, failing before.
4. **The touch mirror bits**: off NOT_READ onto a list of their own in the rows check ("read only to set up a touch panel; none fitted"), so a future touch board shows up.
5. **The rows check** catches flag bits however they are written (not only `0x...`); a negative.

TX Lock's default and the TX range's default stay as they are; the SWR trip and every protection hold. Store ids and format stay; saved values untouched. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/mof8-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36 from the build log's own count, layout ok, legacy guard ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/menu-out-<fork hash>.elf`, checked to exist), `test_settings`, `test_menuwalk`, `test_uiapps` (from `firmware/`), panelsim scenes `txpwr` and `main`, your new tests, `node --test web/test/`, the rows check and its negatives. The whole panelsim and `make check test` are run by the coordinator. Commit and push after each step. Report: a section "Fix 8" in `docs/reports/menu-out.md`, at most 12 lines. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
