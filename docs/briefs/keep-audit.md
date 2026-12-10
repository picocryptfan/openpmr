# keep-audit: did we remove or disable something crucial? UHSDR, ours and the two stock firmwares compared

Agent: pmr171-dev, Opus xhigh (a review across four code bases; TX first). Call budget 90, hard: 65 for reading and tracing, 15 for writing, 10 for checks and the report. Static only. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every row with its evidence (file:line in UHSDR or ours, an address in each stock image and how it was found); inferences marked. Written 10 Dec 2026 by the coordinator.

## Why
The owner, 10 Dec 2026: "Compare uhsdr with the ours and the two stock to make sure we didn't remove something crutial". Found the same day: the PA key's Power panel in ours is stored only and reaches no TX call (`firmware/uikeys/uikeys.c:83`), so the radio's own keys can't change the TX power step (the app, CAT 0x28 and a channel's step can); a tester reports no HF output on test.9 (`docs/reports/tx-current.md`, branch `tx-current`). The purge (`docs/legacy-purge-plan.md`, jobs 1-7 done) removed much of UHSDR's UI; `purge-map-2` is mapping what's left to remove. Nothing more is removed until this audit is done.

## The four sources
- **UHSDR upstream**: the fork's base, `uhsdr/` commit `dcbebe5f` (merge-base of `pmr171` and `upstream/active-devel`), read with `git -C /home/user/Work/pmr171-open-source/uhsdr show dcbebe5f:<path>`.
- **Ours**: fork `pmr171` 0829f4cd (at `uhsdr/` in your worktree) and the main repository's `firmware/`; the release ELF `/home/user/Work/pmr171-open-source/build/flash/store-16-9de6ba87.elf` for what is actually linked.
- **Stock V3.7.2**: this radio's SWD backup app, through `tools/stock-ana.sh` (see `docs/reports/stock-sit.md` for how it was used).
- **Stock V3.7.7**: `/home/user/Work/pmr171-re/vendor/PMR-171/firmware-V3.7.7/V3.7.7/FW-NEW.bin` (another job, `stock-377`, is matching it to V3.7.2 now; reuse its branch's notes if pushed). Both stocks are UHSDR-derived: their strings and menu tables show which UHSDR functions they kept.
Stock material stays out of the repository: our own words, no listings.

## What to do
1. **A function table**, TX first, then protections, receive, control and calibration: for each UHSDR function or setting the stocks kept (or added), its state in each source: present, absent; and in ours: works (reaches the hardware, with the call path), stored only or no-op, removed. Cover at least: TX power control from the radio's keys and menus, power ranges, PA bias, ALC, mic gain and compressor, TX I/Q gain and phase balance, TX filters and audio sources, tune, CW keyer and break-in, VOX, split, RIT and XIT, TX timer, SWR, temperature and supply protections, AGC, NR, NB, notch, filters, preamp and attenuator, CAT commands, the menus' calibration rows (frequency, S-meter, power and SWR trims).
2. **Dead controls in ours**: every panel row (`firmware/uikeys/uikeys.c` rows with target NONE or "stored only") and every settings row that loads but drives nothing, with what each should drive per the stock.
3. **Findings**: everything the stocks have that ours removed, disabled or left stored-only, ranked by harm (TX and safety first), each with the fix it needs and its size. Mark the ones that could bear on the HF power fault.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no build, no `openocd`, no serial port. Scratch under `$CLAUDE_JOB_DIR/tmp/kaud-*`.

## Report
`docs/reports/keep-audit.md`, at most 70 lines: the table (compact), the dead controls, the ranked findings. Commit and push branch `keep-audit`. Hand back at most 4 lines: the worst findings first.
