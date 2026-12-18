# tuner-stock-read: the stock's tuner where we didn't know, read from its code

Brief `docs/briefs/tuner-stock-read.md`. Docs only, static, 16 Dec 2026 (UTC). No radio, no builds, no tests (no code changed).

## Source and method
- `tools/stock-ana.sh` on the SWD backup's app (linked at `0x08020000`), with the shared cache copied into this job's own scratch folder (deleted at the end), plus two small capstone scripts there (a call-site scan and a window reader), deleted too. Nothing from the image, no listing and no values from this unit are in the repository.
- Brief vs tools: the brief says never read anything under `vendor/` or `swd/` dumps, but the stock's code exists only there, and the brief names the stock analysis tools, which read the SWD backup's app. I read code only (the tuner routines and their callers), never the calibration sectors, EEPROM or TX IF numbers. If that reading of the rule is wrong, the coordinator should know.
- `ts` = `0x2405d3a0`, config struct `0x24017014`, match words `0x24036734`[band `ts+0xab`].

## Findings (also in `docs/stock-firmware.md` tuner bullet, commit dabe9a90)
1. Tune step and command 0x21 (row 76). `0x0805d81e` is inside `0x0805d7f0`, not a routine of its own. One direct caller: `0x08050db6` in the keyer `0x08050d6c` (needs `ts+0x142` set, `0x0804ee70` = 0, a non-zero argument). Order: `0x0805467c` (not identified); measure; copy float `0x24036730` to `0x2403672c`; recall the band's stored match if there is one; measure; at or under 1.05 x VSWR-TUNER store the match (state 1); else clear the match, state 2, bypass, measure, and run the search `0x0805d5f4` only when the float is above 0.1 (else end bypassed, return 0); after the search, measure and store when under the limit; set `ts+0x5e` = 1. Read in code. The search drives the relays itself (`0x0805cd58`); no 0x21 or send to a tuner board found on the path (`0x0805467c`'s callees read in part: low). So on this unit's image the main MCU searches; the collaborator's claim D (`docs/reports/fw-re-intake.md` #18) does not match it, and why (another version or model) is not known.
2. Band change. The match words are loaded only by `0x0805ced4`, `0x0805cef0`, `0x0805cf4c`, `0x0805d29c`, `0x0805d7f0`; the recall `0x0805cf4c` is called only from `0x0805d2de` (TUNE handler) and `0x0805d888` (tune step). A band change does not restore the band's match; the next TUNE press or tune uses it. Read in code (direct calls and loads; a call through a pointer not excluded).
3. On/off flag saved. No separate saved flag found. TUNE handler `0x0805d29c`: stored match and state not 1, recall (state 1); else bypass, then config byte `+0` non-zero clears the match and sets state 2, zero sets state 0 (read in code; byte 0's meaning not known). State `ts+0x143` is set to 0 by `0x0805d260` on the start-up path (row 45, medium): the tuner comes up bypassed (inferred).
4. Failed tune's trim. Halfword x 100 at `0x24017014+0x0c+2 x band`. Written by the search: 100 after a match under the limit (`0x0805d69a`), VSWR-TUNER x 100 / SWR on other exits (`0x0805d764`, `0x0805d790`, `0x0805d7c8`), each then storing the relays (bypass set too) as the match, state 1. The tune step's own trim write (`0x0805d96e`-`0x0805d9a2`) is unreachable (read in code). Reader: the SWR routine `0x08046868` (`0x08046914`-`0x0804691c`, read in code). Not read: the search's exit at `0x0805d7d6`, other readers, whether the trim words are saved.

## Docs changed (commit dabe9a90)
- `docs/stock-firmware.md` tuner bullet: the four answers appended.
- `docs/hardware-unknowns.md` row 76: the stock read added; its (a) step done; open: the collaborator's image, the float at `0x24036730`.
- Brief: a date fill-in that also hit the brief's own instruction text, put back.

## For the coordinator
- Tuner plan (PR #16, not mine) rows 1, 14 and 18 can now cite this: row 1 "not saved, comes up bypassed" (inferred), row 14 "no recall on band change" (read in code), row 18 "the trim is written by the search, in the config struct" (read in code).
- Not settled: whether a failed tune turns the T green (the search stores a match after a failure, and the icon is green with a match and state 1; the exit at `0x0805d7d6` not read), what `ts+0x5e` and the float at `0x24036730` are.

## Needs the owner
- Nothing for this PR. Row 76 (c): a TUNE watched by SWD needs a key-up with the owner there.

## Tests
- None: docs only.

## Next
- If wanted: read `0x0805d7d6` and `0x0805cf90`'s writes to `0x24036730` (about 5 calls) to settle the T colour after a failure and the 0.1 gate.
