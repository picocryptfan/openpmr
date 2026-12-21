# runner-30: the TX runner reads the image's top power step

Brief: `~/.local/state/openpmr/briefs/runner-30.md`. Branch `runner-22dec`, from `runner-21dec` 8a0e0e97. No radio, no build, no key-up.

## Done
1. `07d13aa7` txrows: `set_steps_top()` reads the top step from the ELF: `pmr171_step_levelsInfo` (or its one `.lto_priv.N` copy) by `nm -S`, its 8 loaded bytes from the ELF's PT_LOAD segments (`.levels`, `.count`), checked against `pmr171_step_levels`' address and size (count x 8 bytes). `STEPS` and `TUNE_KEEP` (PA_LEVEL_TUNE_KEEP_CURRENT, "past the PMR-171's N steps" in both trees' `radio_management.h`) are both set to it. Both start as None, and `row_step()` refuses while they are. `--steps-top N` sets the top only where the image's can't be read; a value that differs from the image's is refused. `do_row()` sets it straight after the ELF SHA-256 line, before any read or key-up, and the dry run prints it. Stop rules unchanged.
2. `5974b121` hfrows: `TOP` is set in `_main` from `set_steps_top()` (after the ELF check, before the records or any ladder). `fifths()` gives 1, 5, ... to the top, `max_step()` falls back to the top, `ladder()` and the unmeasured-band sequence go to the top, and `plan_line` prints the fifths. P16's own `FIFTHS` (its 25 measured steps) stays for `every_from()`. With TOP not set, `top_step()` refuses and names `--steps-top N`. This commit depends on the first.

## The top each ELF gives (read_steps_top)
- `sitting-22dec/build/uhsdr/fw-i40h7-pmr171.elf`: 30 (`pmr171_step_levels` 240 bytes).
- check-130, -135, -138, -158, -160 and -163 ELFs (each is master of its day merged with a PR head): 25 (200 bytes).
- An ELF built from today's master (91554efb) was not checked: none is built.

## Dry runs on the sitting ELF (nothing sent)
- `tx-row 1 ... --dry-run`: "dry run, nothing sent; power steps 1-30, level 30 - step: pmr171_step_levelsInfo.count in the ELF, pmr171_step_levels 240 bytes", then the fields line.
- `tx-row hf 40m cw ... --dry-run`: refused by the band's own records: "40m stopped at CW step 18: 2 key-ups in one row ...; the owner clears it". The top is read before that check, but its line prints only past the stop checks, so this run doesn't show the step. Not yet run: a band with no stop.

## Tests (touched files only, no full suite)
- test_run.py, `-k "top_step or guards_refuse_before_any_key_up or dry_run_caches"` on 07d13aa7: 33 passed. New: 4 dry-run cases (25, 30, flag agrees, flag on an image without the symbol), 1 refusal without the symbol, and 4 guard rows (30-step image step 4 read as 4; TUNE at 30 steps; missing top; a flag that differs). The `tx_rig` defaults stay at 25.
- An earlier `-k tx_row` run of the whole tx-row set (before the commit) was cut off by my own `timeout 280` while a merge check was running: result not known.
- test_hfrows.py, `-k "ladder or next_step or max_step or top"` on 5974b121: 55 passed, 1 failed: the new `test_ladders_reach_the_image_top`. The assertion that failed is in the commit after this report. Not fixed: out of calls.

## Next
- Find which assertion of `test_ladders_reach_the_image_top` fails (`pytest -q tools/swd/test_hfrows.py -k reach_the_image_top`). Fix the code if it is wrong; if the test's expectation is wrong, say why.
- Run the whole `-k tx_row` set of test_run.py and test_hfrows.py on 5974b121, while no merge check is running.
- A dry run of `tx-row hf 160m cw` on the sitting ELF, which shows the steps line and the ladder to 30.
