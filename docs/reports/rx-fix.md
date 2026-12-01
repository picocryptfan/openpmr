# rx-fix: image G receives nothing

## Cause (confidence high, by elimination from the code and image G's record)
- Image G's `diag` (1 Dec 2026 13:54 UTC): 91 calls, 0 failed variant reads, last apply -1, last 145,018,000 Hz. UHSDR passes Hz (no x4 scale), and `rfp_target` fails only on an unknown variant: no band table gap.
- In the glue, 0 failed reads leave two exits before `rfp_apply`: row 0's bits 6-7 reading 3 (A not in the tables), or `pmr171_rfpath_model` above 7. The same record reads exp 0 inputs 0x4020: bits 6-7 are 0, A 2. So the model was above 7.
- How: fork 32965992 (28 Nov) made the model setting default to 0xFF ("not set"); f8ecbc8e (30 Nov) changed the default to 6. UHSDR saves every setting to the flash store, and its loader keeps a stored 0xFF because the entry's range is 0-0xFF. Every image since loads 0xFF, and the glue gave up on every tune.
- 2 m and 70 cm have targets: 145 MHz is entry 8, 435 MHz entry 11, low-pass left as is (the test checks both). The stock's reads there: row 7 0x1b4a and 0x1b2a, row 4 bit 11 high; ours differ in those bits (`expander-rx.md` item 3).

## Fix
- `rfp_variant_for` (firmware/rfpath): a saved model outside 0-7 gives the board's own (6 on the PMR-171; the TBR-119 and Q900 have none yet, so still nothing switched there). The glue uses it.
- Main e874b58: `test_saved_model` on today's rule, failing (7 frequencies x 4 checks). Main f67c3aa: the fix, the diag decoder and its test. Fork fdf9abe2: the glue.
- Not changed: the menu still shows "Not set" in red for a stored 0xFF while 6 switches (UI code, `ui-fix`'s area). Choosing "Not set" on the PMR-171 now means the board's model.

## Diag fields
- New fifth word in `pmr171_rfpath_diag`, decoded by `tools/swd/run.py` as `band path variant: row 0 <read state>, A <n>, model setting 0x<nn>, model used <n or none>`. Older images' 4-word symbol still reads.
- What else could give silence once rows 3, 4 and 7 move, and what tells it apart:
  - Rows 5 and 6 (source latch): image G's 0x4400 and 0x5ab4 equal the stock's at every tune read, but the latch takes a code only on its strobe's rising edge, which the shadow can't show. A pulse counter in the expander glue would; not added (next job).
  - Audio source: `dim_ticks` shows the audio interrupt runs, not that the codec sees signal. A peak of the receive input samples in the audio interrupt would; not added.
  - Antenna and VHF/UHF path: row 4 bit 11 and row 7 bit 12 (stock high at 70 MHz and up, ours low) are the likely 2 m and 70 cm path; the `expanders` line shows them.

## Tests
- `test_rfpath` all passed; `tools/swd/test_run.py` (new `test_diag_reads_the_band_path_variant`). job-checks on a42eef2: swd tests 170 passed, panelsim rc 0, firmware check test rc 2: the worktree has no ft8_lib or js8call submodule checkout (`ft8/constants.h`, `JS8.cpp` missing), not this change; the fork build was still running at hand-back.

## Next
1. The receive plan in `docs/device-runs.md` (rx-fix) on the next image.
2. If 2 m stays silent: trace row 4 bit 11 and row 7 bit 12.
