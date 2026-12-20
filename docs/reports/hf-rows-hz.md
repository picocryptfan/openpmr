# hf-rows-hz (job hf-rows-5): a frequency the person picks, 60 m and 30 m CW only (20 Dec 2026)

Brief `~/.local/state/openpmr/briefs/hf-rows-5.md`. Branch `hf-rows-hz` from `hf-rows` at 18735df9 (#196, stacked on it). No radio: host tests and `--dry-run` only. The brief names `docs/reports/hf-tx-plan.md`; that file is not on 18735df9 (it is in commits 265bf991 and f341aa1f elsewhere), so I read `docs/reports/hf-rows.md` and `docs/reports/tx-plan.md` instead.

## Commits
- 37bb9d05: `--hz`, the edges table, 60 m and 30 m CW only, and 11 tests.

## What it does
- `run.py tx-row hf BAND MODE ELF --hz N`: the row keys at N Hz, the clear frequency the person picked after listening. N must be above the band's lower edge and below its upper edge; else one line, `refused: --hz N: 40m rows take above 7000000 and below 7300000 Hz (the band's edges)`, and nothing is sent.
- Edges (`hfrows.EDGES`), from the firmware's Region 2 band table, `uhsdr/mchf-eclipse/drivers/ui/radio_management.c` lines 127-139 (tune to tune + size), as `bandInfo_region2` (line 203) lists them: 160 m 1.810-2.000, 80 m 3.500-4.000, 40 m 7.000-7.300, 30 m 10.100-10.150, 20 m 14.000-14.350, 17 m 18.068-18.168, 15 m 21.000-21.450, 12 m 24.890-24.990, 10 m 28.000-29.700 MHz. 60 m: only 5358500 Hz (the firmware's 60 m entry, 5.250-5.450 MHz, is not used).
- With no `--hz`, the defaults are unchanged. The brief's list matches the runner's `HZ` exactly (no difference found); a test holds both.
- The frequency used goes into the dial guard (it accepts the band's test frequencies plus the row's `--hz`), the record's `hz` column, and `word_stops`' frequency check. The stop lines name it: "(that row at N Hz)" when a stopped band refuses, "(at N Hz)" on the record line, "(step S at N Hz)" after the owner's readings.
- 60 m and 30 m: an FM row is refused with one line, `refused: 60m FM: CW rows only on 60 m and 30 m; an FM carrier row there waits on the owner's word`, before any other check.

## Defaults chosen (not in the brief)
- The edges themselves are refused (strictly inside), so a carrier is never set on an edge.
- `--hz` with the owner's readings or `--owner-stop` is ignored: those attach to the band's last record, whose `hz` was set at its key-up.

## Tests
- New, in `tools/swd/test_hfrows.py`: the edges against the C table (parsed from the file) and the defaults; a keyed 40 m row at `--hz 7012345` and its record; the dial guard and a stop line with the `--hz` used; six refusals (40 m both edges and below, 60 m off-channel, 30 m upper edge, 10 m FM upper edge), dry run and keyed; 60 m and 30 m FM refused, CW still dry-runs. On 18735df9's `hfrows.py` (put in place, then `git checkout --`): 11 failed, 59 deselected. txrows.py is unchanged.
- On the uncommitted tree that became 37bb9d05: test_hfrows.py 70 passed.

- On the committed head e5d36e6f: not run. A merge check was running (5 `tools/merge-check.sh` processes in `~/Work/pmr171-wt/check-172`, seen at 07:55 UTC) when I started `test_run.py -k tx_row`; I stopped it (its group checked empty) without a result. Counts on the head are owed.

## Not done: stopped at the call budget (29 of 35 used)
- Item 3: `tools/build-uhsdr.sh firmware-pmr171` started 07:52 UTC and was still in the guard's wait ("waiting: CPU 55% in use (at most 20 min)") at 07:59. My first stop took only the setsid wrapper: the script (its own group, pid 463374) went on waiting until about 08:00, when I stopped it too, its group and session checked empty; nothing waits on the lock. No ELF was built, so no dry runs: the one-line-per-band table is owed.
- Item 4's last part: test_hfrows.py and `test_run.py -k tx_row` on the committed head.

## hf-rows-7 (20 Dec 2026): trimmed by hf-rows-10; read it in this file at 0be719b2

## hf-rows-8 (20 Dec 2026): the field lookup
Brief `~/.local/state/openpmr/briefs/hf-rows-8.md`. No radio.
- Item 1, cause: hf-rows-7's lookup (11 fields in one gdb, GNU gdb 18.1) run 3 times on the tune-power ELF from 08:54 UTC, load 4 to 8, no merge check: 33.9 s, 31.2 s, 37.6 s, exit 0, every field answered on stdout, nothing on stderr. The misses did not come back.
  - Timeout: not the cause in these runs (gdb's limit was 300 s). dry.sh's own `timeout 120` around each run.py can cut off a run of two gdb lookups at load 9, as with hf-rows-7's 80m CW.
  - Partial output: not seen; the answers come on stdout in the order asked. Why hf-rows-7's runs missed fields is not known. This gdb indexes the debug info with 8 worker threads (`maint show worker-threads`), which was not tested as a cause. A miss now prints gdb's own answer, so the next one shows why.
- Item 2, code (8f67f11c): resolve() keeps every field found in a cache named by the ELF's full SHA-256 and asks gdb only for the fields not in it, so a dry run after one complete lookup runs no gdb. A miss is never cached, and the cache is written by rename.
  - One gdb asks each field's address and size. For `var.member` fields it also asks sizeof(var) and `ptype /o` at each level. The address then also comes from the one symbol-table variable (`var` or `var.lto_priv.N`) whose size equals sizeof(var), plus the member offsets; if both answers exist and differ, the field is a miss.
  - On the tune-power ELF: sizeof st is 544, which picks `st.lto_priv.0` (0x220) of three; sizeof meters is 140, which picks `meters.lto_priv.0`. `ptype /o` gives rx at 532, temp_c at 40 and have_temp at 29.
  - The gdb limit is now 900 s (`PMR171_GDB_TIMEOUT_S`). Past it, the run refuses with "gdb took longer", never "not found".
- Dry runs (`tx-row hf` and `tx-row N`) print every line, then refuse (exit 2) with one line that names each missing field and gdb's answer.
- Real rows not changed (the brief vs the code): tx-row N's rows already refuse each missing field by name (test_run.py, "the power step could not be read" and others). The hf tests also encode the missing-PA refusal "the PA temperature is not read live". A missing tick still lets a real row run. Left to the coordinator.
- Tests: 3 new in test_hfrows.py: a missing field fails the dry run; the second dry run runs no gdb; a 1.5 s gdb against a 0.5 s limit refuses as a timeout and writes no cache, then passes with a 30 s limit.
  - Changed tests: one asserted a dry run exits 0 with pa_c not found; it now asserts exit 2, as the brief asks. Five dry runs that need every field now get the stand-in's full field set (`FULL`), and the stand-in gdb can sleep (`STANDIN_GDB_SLEEP`).
  - The nm and `ptype /o` path has no stand-in test (the stand-in nm lacks these symbols). It was checked only by its parser on the real ptype print.
- Test runs on the uncommitted tree: test_hfrows.py 76 passed, 5 failed (dry runs short of fields). After the `FULL` change the 6 tests selected passed; the whole file was not run again. A merge check was running by the end of the first run. On the committed head: not run.

## Coordinator's run on 12f4363d (20 Dec 09:23-09:30 UTC, no merge check running)
- test_hfrows.py 81 passed; `test_run.py -k tx_row` 84 passed, 302 deselected.
- Dry runs on the tune-power ELF and check-172's (master plus #172), 44 runs: 36 exit 0 with every field found (`pa_c`, `pa_ok` and `tick` (`uwTick`) included): 160, 80, 40, 20, 17, 15 and 12 m in CW and FM; 60, 30 and 10 m in CW; 40 m CW at `--hz 7012345`. The 8 others refuse as they should: 60 m and 30 m FM (CW only), 10 m FM before 10 m CW's step 1 readings, and `--hz 7300000` (on the band's edge).
- Left: Aram's review of #196 and then #197; hf-rows (#196) at 8e157f2d is not merged in here yet.

## hf-rows-10 (20 Dec 2026): #196's head merged in, the --hz lock, follow-up 1; stopped at the call budget
- d0290220: Merge hf-rows (8e157f2d). Two files conflicted: hfrows.py's record line (hf-rows' `swap()` kept, with this branch's "(at N Hz)") and test_hfrows.py (both sides' tests kept); markers checked before the commit. test_hfrows on d0290220: 85 passed, 2 failed: `test_hz_inside_the_edges...` (FULL fields, an uptime that never rises, so hf-rows' reset rule stops it) and `test_a_cleared_stop_with_nothing_keyed...` (its last dry run refuses an image without uwTick, since hf-rows-8).
- 2869bdad, #197 (Aram at 0be719b2): a row whose `--hz`, or the band's default when it's left out, differs from the `hz` of the mode's ladder lines is refused in one line. `--clear-stop --hz N` ends the old ladder (each line's cleared column logs "a new ladder at N Hz") and `state()` leaves those lines out, so the new ladder starts at step 1 and the 7 % and SWR rules compare one frequency.
- 2869bdad, #196 follow-up 1: `reset_seen()` None after a row whose count was 0 before stops the band (`NO_TICK_ROW`), for rows past the key prompt; a row never prompted keeps today's rule. `hf_rig` now defaults to FULL fields, an uptime rising an hour per read and the PA at 30 C; the two tests above take that or `fields=dict(TXF, **PA)`, and the second checks `state()` instead of a dry run.
- New tests `test_a_new_hz_inside_a_ladder_is_refused_until_the_owner_starts_a_new_one` and `test_an_unread_uptime_after_a_row_from_count_0_stops_the_band`: both failed with d0290220's hfrows.py and passed with 2869bdad's.
- ca19d54e: a line with no `hz` (from before `--hz`) is at the runner's default for its band and mode (`HZ`): no column records the dial frequency, so that source is used for every such line (`line_hz()`; test `test_a_line_from_before_hz_counts_at_the_band_default`). The 4 failures at 2869bdad: `test_the_owner_clears_a_stop_and_corrects_a_reading` (`rec()` lines with no `hz` read as an unknown frequency: fixed by `line_hz()`); `test_keyed_step_1_record_answers_and_stops` (`hf_rig`'s new default reads the PA, so the step that checks "PA not read live" went on to key and `hf_run`'s call raised: the PA's read flag is now set off there); `test_pa_fields_not_in_memory_are_asked_again_and_a_miss_is_not_cached` (its case is gdb not finding the PA fields: it now passes fields without them); `test_a_key_prompt_with_the_count_still_0_stops_the_band` (its case is no uptime read: it now passes fields without uwTick). No check removed or loosened.
- b4d51c9e, point 4, waits on the owner's word: one 45 C PA rest, read live before every row (a band's first too), and a PA stop holds every band until then; `--clear-stop` and `--correct` refuse without `--key-by owner` on the command (no default; a row's default stays owner). Tests `test_clear_stop_and_correct_need_key_by_owner_typed` and `test_no_band_starts_until_the_pa_reads_45_c_or_less`; the 8 `--clear-stop`/`--correct` calls in older tests gained `--key-by owner`, and the hold test's text is the new rule's.
- Tests: test_hfrows on ca19d54e 90 passed; on b4d51c9e 92 passed; `test_run.py -k tx_row` on b4d51c9e: 84 passed, 302 deselected in 179.40s (0:02:59). dry.sh: not run (out of calls).
- Default: `--hz` left out is the band's default and is refused when the ladder is elsewhere (Aram's suggestion, the ladder's own frequency, not done). Refused by the safety check: a detached test run whose `bash -c` removed its own basetemp; the runs went in the foreground instead. Next: `bash ~/.cache/tmp/coord-dry/dry.sh > ~/.cache/tmp/coord-dry/dry-summary-10.txt 2>&1`.
