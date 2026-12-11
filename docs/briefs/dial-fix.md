# dial-fix: stored dials quartered at every start; the link's tune leaves the band behind

Agent: pmr171-dev, Opus high (settings load and the band state behind TX choices). Call budget 55, hard: 10 for reading, 25 for the code and host tests, 9 for the builds, 11 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
radio-check-8 (`git show e0789e1d:docs/reports/radio-check-8.md`) row 3: after a restart every stored band dial came back at exactly a quarter (7.123 MHz came back as 1 780 750 Hz). Fork `ui_configuration.c:1004`-`:1007` divides each stored dial by 4 when `UiConfiguration_CompareConfigBuildVersions(2,11,00) == 1`, i.e. the store's version reads older than UHSDR 2.11.0, which ours always does. Before vfo-keep a quarter outside its band was reset to the band's default (the dial lost at every start); since vfo-keep (`:1027`) the quarter is kept, so the radio now starts on a frequency nobody chose. Also: the link's `STATE_SET` changes `df.tune_new` but never the band, so `ts.band` stayed on 80 m while tuned to 14.360 MHz and the saves went to 80 m's memory; and after the BAND key by the link the encoder turn tuned +500 Hz and the encoder press answered ERROR 3.

## Start
Worktree `/home/user/Work/pmr171-wt/dial-fix`, branch `dial-fix` in both repositories (based on merge 21). Read by search: the fork's `UiConfiguration_LimitFrequency` and `UiConfiguration_CompareConfigBuildVersions` (`ui_configuration.c:990`-`:1030`, `:1166`) and its other callers (`:1375`, `:1403`), where ours sets `ts.version_number_*`, `docs/reports/vfo-keep.md`; the link's `STATE_SET` in `firmware/oproto/` and the fork's glue, how the knob, keypad entry and CAT frequency set change the band (UHSDR's direct entry path), and every reader of `ts.band` that picks a TX or RF path value: the low-pass and band filters, TX power or drive per band, the TX range check, the SWR trip.

## What to do, in this order
1. **Safety first**: whether any TX or RF choice goes by `ts.band` rather than the frequency, so a link or CAT tune into another band could key with the old band's filter, power or range (file:line for each reader). If one does, fix it so the choice follows the frequency, with a host test.
2. The quarter: on the PMR-171 the store never held dials in UHSDR's old times-4 form, so skip that migration there (say why from our store's history: `docs/reports/` on the store, by search); check the other version-gated migrations the same way. A host test: a stored dial loads back unchanged.
3. The link's `STATE_SET` (and CAT's frequency set, if it has the same gap) moves the band with the frequency as the keypad entry does, so saves go to the right band memory. Host test.
4. The BAND key by the link: why the band list didn't take the encoder; fix if small, else say what it takes.
Each test fails with its line taken out. Nothing else changes: TX range, TX lock and every protection hold as they are.

## Leave alone
`firmware/txcarrier/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/df-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them), `tools/capped.sh python3 -I -m pytest -q pmr171` if the client changed. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/dial-fix.md`, at most 25 lines, with the receive-only radio rows that would confirm each item. Hand back at most 3 lines.
