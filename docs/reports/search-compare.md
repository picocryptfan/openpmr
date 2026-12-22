# search-compare: a radio row comparing the two tuner searches (17 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/search-compare.md` (tuner-gap J2). Branch `search-compare`. No radio used.

## Done
- `tools/swd/tunecompare.py`, reached as `run.py tune-compare ELF --owner-watching --write --antenna TEXT`: for the stock's search then ours, writes the RAM byte `pmr171_tuner_search` (0 stock, 1 ours) by SWD, checks the core took it (`tn.cfg.search`), waits for the owner's long TUNE press (the row never keys), polls `tn.state`, `tn.reads`, `tn.result`, `tn.relays`, `tn.best_swr`, `tn.byp_swr`, `last_swr`, and records readings, time, the match's and the bypass's SWR, result and relay bits. The byte is put back as it was, also after a failure (a failed put-back is said, with the menu as the fix). The row never writes the settings row (id 877), but the byte is in the settings table (`ui_configuration.c:643`) and the autosave may store it while the row waits: the row reads `pmr171_autosave[0]` at the start and after the put-back, and with a save during the row waits 15 s for the save of the byte put back, else fails saying the store may hold the other search.
- Refuses without `--owner-watching`, without `--write`, without `--antenna`, when the image has no `grp` table (relays off), when the radio keys, a tune runs, the byte is not 0 or 1, or the dial is outside 40 m or 20 m (2 m taken out: the tuner's range ends at 74 MHz, `firmware/tuner/tuner.c:15`).
- The owner's meter SWR: `run.py tune-compare --owner-swr-stock X --owner-swr-long Y --row-file FILE` adds it after.
- `run.py` dispatches `tune-compare` as it does `tx-row`; `standin_openocd.py` gained `mwb` (it had none). Row 11 added to `docs/reports/tuner-plan.md` § 2 (9 and 10 are tuner-rows-swd's).
- Tests (`tools/swd/test_run.py`, `-k tune_compare`): 10 pass on the fake target: both searches and the write sequence (set stock, set ours, put back), seven refusals with no write, `--write` and dry run, a no-start failure that still puts the byte back.

## Not known, and what would settle it
- Whether `grp` survives in a relays-on ELF's symbol table (LTO may rename or drop it; the row accepts `grp` and `grp.lto_priv.N` of 24 bytes). No relays-on ELF exists yet (#113 is open; the master image in `build/` is older). `run.py tune-compare ELF --owner-watching --dry-run` on the first #113 build settles it; if it refuses, the marker needs a one-line exported const in the glue.
- Whether gdb finds `tn.*` and `last_swr` (file statics) in the LTO image: the same dry run prints each field's address or "not found".
- Whether `tn.cfg.search` follows the byte within the row's 500 ms: `cfg_now` runs in the glue's idle tick (`pmr171_tuner_glue.c` ~l.368); the row now stops if it does not, so the first run at the radio settles it.
- The time is to the poll that saw the end; each poll is one openocd session (about a second, not measured). A tune shorter than one poll gap is caught by `tn.reads` changing and shown as under one poll.
- The `tn.relays` bits at the end are the set the tune left switched in (bypass after a failure).

## Review corrections made (Aram's review of #116, read at 32db0cee; all in 7f66f27f)
Until #113's bypass is fixed (the relays start from a bypass that is the inverse of the stock's, his review of #113), the row's results mean nothing.
1. 2 m out of `TX_BANDS`. Test: `test_2m_is_out_of_the_bands`.
2. Autosave: said in the start line, counted by `pmr171_autosave[0]` and checked after the put-back (above); a failed put-back is said. Tests: `test_no_save_during_the_row`, `test_a_save_during_the_row_then_one_after_the_put_back`, `test_a_save_during_the_row_and_none_after_fails`, `test_a_failed_put_back_is_said`.
3. The line shows `tn.best_swr` (match), `tn.byp_swr` (bypass) and `last_swr` as the last reading. Test: `test_the_match_swr_is_shown_not_the_last_reading`.
4. A recall (result `TUN_RES_RECALLED`, state matched, no readings, from `tun_key`/`tun_recall`) is reported as such and the row keeps waiting for a second long press; a recall alone fails as "no tune started (only a recall)". No SWD write clears a match. Tests: `test_a_recall_is_reported_as_such`, `test_a_recall_alone_is_no_tune`.
5. Only `state == 2` starts the clock; `tn.reads` changing catches a tune shorter than one poll; a PTT is ignored. Tests: `test_a_ptt_is_not_a_tune`, `test_a_tune_shorter_than_a_poll_is_caught_by_the_readings`.
6. `tn.cfg.search` read after each write; the row stops if it differs. Test: `test_core_not_taking_the_byte_stops_the_run`.
Tests: `tools/swd/test_tunecompare.py` (11, a made-up radio; all 11 fail on 32d98028's tool), and `test_run.py -k tune_compare` (10) with the stand-in fixture given the four new fields and the old "end SWR" text changed to the new SWR wording.

## Next
Run the dry run on #113's build (after its bypass fix), then the row at the radio with the owner (40 m, ATU, a load with a known mismatch, two long TUNE presses).
