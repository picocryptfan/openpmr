# t9-text: predictive text on the radio's keypads, with a radio word list, host-tested

Agent: pmr171-dev, Opus high. Call budget 40, hard, host only: about 8 for the hand mic's keypad, 14 for the module and the word list, 6 for the mode alphabets and phrase keys, the last 12 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 23:16 UTC by the coordinator. Owner's request (29 Nov 2026): "there is a keyboard on the mic using abc styling typing. we could potentially use that for cw and js8 and ft8. can we include t9? pre encoded with ham or radio related shortening phrases, and abbreviations?" Roadmap 84, 36-38, 58, 59.

## Why

The panel and the hand mic both have phone-style keypads, and the stock types text by multi-tap only. Predictive text with a word list of ham abbreviations, Q-codes and phrases makes typed CW, FT8 and JS8 free text, APRS messages and channel names quick on the radio alone, with no phone or laptop.

## Read only

- `docs/stock-firmware.md` (search "multi-tap" and "hand microphone"), `docs/hardware-reference.md` (search "hand mic"), `docs/reports/keys.md`, `firmware/keys/` (the map and its "likely" entries).
- `docs/reports/cw-text.md` (the sender takes text and expands fields), `docs/briefs/ft8-host.md` (FT8 free text), `docs/roadmap.md` 59 (JS8).
- `$STOCK_ANA_DIR` (the stock image's analysis, read only): how the stock reads the mic's keys on ADC3 inputs 7 and 10.

## What to change

Worktree `~/Work/pmr171-wt/t9-text`, branch `t9-text` (the coordinator makes it and sets the commit identity). No fork changes.

1. The hand mic's keypad, from the stock image: which keys it has (digits, A-D, `*`, `#`, P1-P4, UP, DWN and the rest), how each is read (the level bands on inputs 7 and 10, or another path), long press and repeat, and whether a mic key gives the same code as the panel's. Facts into `docs/hardware-reference.md` with an evidence level each; change `firmware/keys`' map only where the trace is high, with its test.
2. `firmware/t9/` (new, portable C11, no allocation): predictive entry on 2-9 (the phone letter groups), 0 space, 1 punctuation; a key for the next match, accept, delete; multi-tap as a mode for callsigns and words not in the list, one key to switch; a digits mode. Ranked so the common radio word comes first for the same keys (TNX before UNX). Words typed by multi-tap are learned into a small fixed table (stored later by the glue). Multi-tap's timeout is a pure function of the time.
3. The word list, written for this project (copy no list from any other project and download none): Q-codes, the common CW and digital abbreviations (CQ, DE, TNX, FB, OM, RST, QTH, WX, ANT, PWR, HR, UR, ES, GM, GN, 73, 88 and the rest), prosigns, band and mode names, and a few hundred common English words. Phrase keys: a short key sequence gives a whole phrase with fields (`{CALL}`, `{GRID}`, `{RST}`, `{NAME}`), using `cwtext`'s field expansion where it fits. Under 16 KB of flash; say its size.
4. Mode alphabets: a filter per target so the entry never offers a character the mode can't send (CW's set, RTTY's ITA2, FT8's free-text set and its 13 characters, JS8's set, APRS), with a count of what's left for FT8.
5. `docs/roadmap.md` 84 and the coverage rows' notes (typed CW, FT8, JS8, APRS) point to the report.

## Tests (host)

`make -C firmware test`: key sequences to words in rank order, the next-match cycle, multi-tap and its timeout, learned words, phrase keys with their fields, each alphabet filter and FT8's limit, any keys map entry changed.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. `firmware/` other than the new module, `firmware/keys`' map and the Makefile. Nothing published. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, `make -C firmware hamlib`, `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin t9-text` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/t9-text.md` at your first commit and keep it current (items done with their commits, a Next line), pushed with each commit inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/t9-text.md` (at most 50 lines): commits, the mic keypad's facts with their evidence, each item with its tests, flash and RAM on M7 -Os, the word list's size and how to add to it, what the glue needs (key events from both keypads, the entry box on the screen, where learned words are stored), Next.

## After

The coordinator merges `t9-text` and writes its glue into the building lane with the CW keyer glue.
