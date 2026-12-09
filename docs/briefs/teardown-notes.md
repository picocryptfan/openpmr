# teardown-notes: a public PMR-171 teardown against our hardware docs

Agent: pmr171-dev, Sonnet (docs). Call budget 35, hard: 12 for reading, 18 for writing, 5 for the commit and report. Never guess (a hard rule since 8 Dec 2026): mark each fact with its source; where the teardown and our docs disagree, say both and what would settle it, never pick one. Written 9 Dec 2026 by the coordinator.

## Why
The owner sent a public teardown of the PMR-171 on 9 Dec 2026: https://aramd.net/PMR-171-Teardown/ (by Aram, dated 27 Feb 2026 on the page). It names parts our docs list as unknown. The project rule (`CLAUDE.md`): unknown hardware is investigated and every chip, pin or bus not yet known goes on `docs/hardware-unknowns.md` with how it will be found out.

## Start
Worktree `/home/user/Work/pmr171-wt/teardown-notes`, branch `teardown-notes` (main only; leave `uhsdr/` alone). Fetch the page once (WebFetch is not among your tools: use `curl -sL` into `$CLAUDE_JOB_DIR/tmp/teardown/`, a folder of its own, and read the text with a short Python script run with `-I`; never commit the page, its images or passages from it). Read by search and ranges: `docs/hardware-reference.md` (the TX and RX chains, the Si5351, the expanders, PB9/PB12, the PA), `docs/hardware-unknowns.md`, `docs/reports/pa-study.md` §5, `docs/reports/tx-selftest-9dec.md`.

## What to write (own words, Canadian spelling, no copied text or images)
1. `docs/hardware-reference.md`: a short section "Third-party teardown (aramd.net, Feb 2026)" listing each part it names with its stated role (MCU, Ethernet PHY, codec, the TX audio stage, the switching mixer at the TX IF and its divide-by-4 clock, the IF filter, the upconversion mixer, the gain blocks, the RF switches, the I/O expander, the RX tuner, the FM broadcast chip, the audio amplifiers, the HF and VHF/UHF finals, the IMU), each marked confirmed by our own work (cite where), consistent, or in disagreement (say how). In particular: which oscillator gives the upconversion mixer's LO (the teardown says the MS5351M; our step 8 uses the BK4819 at dial + IF), CLK1's 22 MHz destination, the three TX sources at the TX path switch (superhet, BK4819 FM, DMR), and the analog switches near the codec as candidates for exp 1 bits 8-10 and PB9/PB12.
2. `docs/hardware-unknowns.md`: each row the teardown touches updated in one line with what it says and how we'd confirm it; new rows for named parts we had no row for (the unresolved transistors "BK 235" and "UFF 3E", the TX gain blocks' supply or enable, the LO filter), each with how it will be found out.
3. `docs/reports/pa-study.md` or the PA rows: the finals it names (one RD06HHF1 on HF, two RD15HVF1 on VHF/UHF) against the 21 W the stock gave at full on 40 m (the owner's meter, 8 Dec) and our default HF watt limit (21 W): a plain note that this needs checking on the board, no advice.

## Leave alone
Code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `uhsdr/`, `vendor/`, `swd/`. No device. Scratch under `$CLAUDE_JOB_DIR/tmp/teardown*`.

## Report
Commit each file and push the branch. `docs/reports/teardown-notes.md`, at most 15 lines: what was confirmed, what disagrees, the new unknown rows. Hand back at most 4 lines.
