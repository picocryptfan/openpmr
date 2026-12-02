# keys-review: which long presses earn their key

Agent: pmr171-dev, Opus xhigh (design: the radio's key map). Call budget 22, hard: about 8 for reading, 9 for the proposal, the last 5 for the report. Written 2 Dec 2026 00:23 UTC by the coordinator. Docs only: no code, no builds, no device calls.

## Why

The owner, 2 Dec 2026 about 00:22 UTC: "At some point we will have to look at the long press options and see if they make sense on that button or what would make more sense. Some things like cw settings and ctcss seem like they could be better off in a menu if it provides better access for something more important." Today the long presses mostly copy the stock firmware's (BAND long: CW settings; SPLIT long: CTCSS; and so on). MODE is settled: press steps the press list, double press opens the mode list, hold flips the sideband. Leave MODE as it is.

## Start

Your worktree is `/home/user/Work/pmr171-wt/keys-review`, branch `keys-review` (main d6383cd). Its code is older than master: read the current key map and reports read only from the coordinator's tree, `/home/user/Work/pmr171-open-source` (never write there).

## Read only

In the coordinator's tree: `firmware/uikeys/uikeys.c` (`map_main`: short, short in a panel, long, long in a panel, TX flag), `docs/reports/ui-keys.md`, `docs/reports/mode-key.md`, `docs/stock-firmware.md` (the key table and the keyboard line), `docs/coverage.md`, `docs/screen-plan.md` (by heading). The mockup's key line and panels in `docs/screen-mockup.html` by name, not the whole file.

## What to do

1. **Today's map:** one table, every key with its short, long and panel actions, and for each long press: how often an operator needs it while operating, whether it is needed fast (hands on the radio, mid-QSO), and where else it is reachable (SET, an app, the phone or laptop).
2. **The proposal:** which long presses move to a menu (CW settings and CTCSS first: say where each goes and how many presses it then takes), and what earns a long press instead. Weigh operating needs from `coverage.md` and common practice: for example dial lock, memory store, NB, notch, AGC, ATT or preamp, VOX, keyer speed, a voice or CW message, scan, dual watch, power. Say which keys have a long function printed on the case (from the stock key table) and whether moving it confuses that. Anything that can transmit stays behind a deliberate act (TUNE long and DOT long transmit today). Give two variants at most, your recommendation first.
3. **The cost:** for each change, the files it touches (`uikeys.c`'s map, the panels, the mockup's key line, tests) and a rough size, so the coordinator can brief it as one job.

## Leave alone

All code, the mockup and the panelsim. No stock manual text: describe keys in your own words. Commit nothing from `vendor/` or `swd/`.

## Report

`docs/reports/keys-review.md`, at most 60 lines: the table, the proposal, the cost, the questions only the owner can answer (one per line, with your recommendation). Branch `keys-review` pushed. Hand back at most 5 lines.
