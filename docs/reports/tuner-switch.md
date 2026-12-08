# tuner-switch: report

Branch `tuner-switch` in both repositories: main 2034d001 (code), fork 1dbfa733, from 430f5f88/8a915088.

## Item 0 (settings-g89's Next 1-2), on an export of 430f5f88/8a915088 with the submodules
- panelsim: 88/88 scenes pass (57054cee's link fix holds). `make -s -C firmware check test`: rc 0. Nothing to fix.
- With both settings-g89 edits out in one run: 87/88, set fails at its first: "row 99: a TX row: written while transmitting" (`ST_F_TX` off row 409). The low voltage edit alone (setter writing the whole byte): a second run, pid 2672746, log tmp/ts-run-mut2, not finished at hand-back. Edits made in a scratch export only.

## What the stock does, what was built
- 1, short TUNE: the stock's on/off flag; off bypassed, on the band's stored match (outside TX). Already in the glue; now through `tun_key` (firmware/tuner), messages "Tuner on" / "Tuner off". Row 566 (store, Settings, link) unchanged.
- 2, the T: the stock shows T green on a good tune, grey on a failed one. `tun_icon`: off dim grey (0x55524b), on white (MV_FG), matched, tuned or recalled, green (0x5fd35f), a tune that ended with no match grey (MV_DIM), kept until a new tune, a recall or a band change. Drawn by the main view glue in a fixed box left of the volts; redrawn from the tuner's tick when it changes. panelsim scenes tunoff, tunon, tunmatch, tunfail: each checks 6+ pixels of its colour in the T's box (new `some` line) and none of the other three.
- 3, long TUNE: as the stock's handler, the band's stored match first (no carrier), else a tune; with the match already in use, a new tune (our choice: the stock keeps matches in RAM only, ours are saved, so re-tuning must stay possible). Any press stops a running tune. While tuning, `Pmr171Tuner_SwrHeld` feeds txprotect's `swr_scan`, so the SWR trip is held off as the stock's keyed flag does; the TX timer still trips (test_txprotect line 193-198) and the tuner's own time cap uses it. The tune stays held off: long TUNE says "Tune held off: relays untested" and keys nothing.
- Settings: the stock has VSWR-TUNER alone (1.5-8.0, 0.1, default 3.0), as row 568 already is. Auto (off by default, which is the stock: it never tunes by itself), time (20 s) and readings (160) have no stock row; left as they are. SWR trip lowest 2, no off: already so (row 426 2-10, TXPR_SWR_MIN 2; test_settings 159, test_txprotect 188).
- Lifting the tune hold, one line: `#define PMR171_TUNER_RELAYS` at the top of `pmr171_tuner_glue.c` (or `-DPMR171_TUNER_RELAYS` in the fork's pmr171 CFLAGS).

## Tests, each failed with its behaviour out (edit named)
- test_tuner +21 checks (573): recall branch out, off branch out, `tun_swr_trip_held` returning 0, failed-grey out, matched-green out, the held branch out: each failed. test_mainview: the green colour swapped for MV_FG failed. The glue's wiring (`swr_scan`, the redraw) has no host test; panelsim's scenes cover the T's drawing.

## Checks on main efb28ca9 (code 2034d001), fork 1dbfa733
- Build rc 0, 36 warnings, layout ok, bank 1 82,036 B free (floor 65,536); ELF `build/flash/tuner-switch-1dbfa733.elf` (9,278,564 B). web: 263 pass, 0 fail. panelsim: 88/92, FAIL: the four T scenes (tunoff, tunon, tunmatch, tunfail) show no T: the sim's tunicon guard (no box, or the icon not the scene's) tripped, most likely because the sim's board is not identified, so `Pmr171Tuner_Icon` is none (a guess, not traced). `make -s -C firmware check test`: still running at hand-back (chain pid 2639396, log tmp/ts-final/make.log, summary tmp/ts-final/sum.txt).

## Next
- Out of calls. 1: find why the sim has no T (`rfp_board_known(&pmr171_board)` in the sim; the scenes may need the board set as PMR-171 before `Pmr171Tuner_SimState`), fix, rerun panelsim. 2: read tmp/ts-final/sum.txt for make's result and tmp/ts-run-mut2/sum.txt for the low voltage edit (expect set to fail on "the enable bit and the threshold's"). 3: then delete tmp/ts-mut.
