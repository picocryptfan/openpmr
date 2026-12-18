# coverage-update: docs/coverage.md brought up to date (16 Dec 2026)

Branch `coverage-update`, brief `coverage-update` (in the job folder). No builds, no radio. Only status cells and the counts line changed.

## Counts
- The 3 Dec line said: done 0, built 33, in progress 7, planned 30, not planned 7 (77).
- Counted again from the cells before my edits (first state in a cell): 0, 34, 7, 29, 7. The 1 row of drift since 3 Dec is not found.
- Today: done 1, built 37, in progress 6, planned 26, not planned 7 (77).

## Rows whose state changed
1. Firmware update with rollback: in progress to done on the radio. README What works: update over the cable from the app and `pmr171 fw update` on 6 and 7 Dec 2026; stick install and back to stock V3.7.2, checked byte for byte, 7 Dec. The old cell said "not run on the radio; the cable route not built": wrong since 6 Dec.
2. PSK31, PSK63: planned to built. Commits 152d229e and 5e5fd91d (`firmware/decrx`, host-tested on generated signals). README: PSK31 chosen from a client on the radio showed no decode.
3. RTTY: in progress to built. Our encoder (cw-text) and receive (152d229e). README: the RTTY decoder ran on the radio on 10 Dec; no decoded signal is named.
4. Olivia, Contestia, MFSK, THOR, DominoEX: planned to built, for Olivia and Contestia only (merges olivia-glue-2 c8654604, olivia-tx-2 c779e640, reports olivia-host, olivia-glue, olivia-tx). MFSK, THOR and DominoEX stay planned, said in the cell.
5. FT2: planned to in progress. Core merged (7538b483, ft2-core report); the radio's part is open PR #5.

## Rows with the state unchanged and a note added
- SSB, AM, FM, NFM: receive modes read back by CAT and link (10 Dec, README); key-ups 9 and 15 Dec (README). Replaced "no key-up yet", wrong since 9 Dec. Not done: SSB TX at full power not measured, the radio's meters read wrong (README Known bugs).
- DMR (planned): groundwork merged (dmr-proto 6a496cd7, dmr-static-2 c6186213); README says groundwork only.
- CAT and Hamlib: Hamlib 4.7.2, model 40001, against the radio passed on 11 Dec (radio-check-12, receive only). flrig and the stock PC software: not known.
- USB audio (in progress): open PR #79; README: the USB audio panel drives nothing yet.
- ATU control and tune: open PRs #26, #27, #35, #38, #68, #69, #74; README: relays untested.
- SWR sweep: open PR #74. Browser panel: the Linux desktop app's USB-C control seen on the radio (README).
- APRS, NAVTEX: chosen from a client on the radio they showed no decode (README). JS8: never decoded a real signal (README Known bugs).

## Not known (cell unchanged)
- FreeDV 1600, 700D, 700E: freedv-screen and its settings group are in the log, but its report says panelsim did not pass and no merge of it is found; state not known.
- Audio over Bluetooth (closed route): the MUSIC app plays Bluetooth music (README test.9), but it is not clear this is the row's item; unchanged.
- Channel backup (in progress): README lists channel backup and restore as built; whether the stick part of the row exists is not known.
- Every other row: its cell already named a source and no newer source was found. The 352 merges since 3 Dec were searched by row keywords, not read one by one.

## Counting rule
A row counts by the first state in its cell after "stock;" or "UHSDR;". The SSB row and the SWR sweep row had a lead that fits no state; I counted both as built.
