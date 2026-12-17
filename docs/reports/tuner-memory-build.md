# tuner-memory-build: a tuner match for each part of a band (16 Dec 2026)

Brief `~/.local/state/openpmr/briefs/tuner-memory-build.md`; design `docs/reports/tuner-memory.md`. Branch `tuner-memory-build`: #38 with #64 merged in (made for the job, no merge of my own). Host tests and one build; no radio.

## Done
1. Core, `firmware/tuner` (c76517c5). 24 matches (`tun_t.mem`): band, position in the band's unit, side, L and C; the SWR at the store is dropped (goals 1, 2). Reach: `reach_ppm` in the layout row keyed by model and variant, 5000 (±0.5 %) for the PMR-171. Recall: the match in use while the dial is in its reach (nothing moves), else the nearest on the band, else the band's carried-over match, else bypass. Store: the band's carried-over match or one within reach, else an empty slot, else the higher-frequency one of the two closest on one band (in reaches).
2. Try-first (goal 3, c76517c5; changed by the review, cac83bba): a tune at a miss reads bypass first (#38), then the nearest match; the match is kept and stored for the new part when it is at or under `tun_accept_x100` (VSWR-TUNER, +5 % with the stock search) and reads below bypass (a tie goes to bypass); else bypass when it is within the limit; else the selected search from its own start (the stock's from its first set, bypass read already). The try is a reading inside `tun_tick`: trips, PTT, stop, power, the 40 s cap, TOT and the step limit all hold; `tun_swr_trip_held` is 1 only while the tune runs. A tune within reach of a match clears it first and searches, as the band's match was cleared before. Auto trigger: once per part.
3. Old stores (goal 5, c76517c5, 40c800d4): mark `EEPROM_PMR171_TUNER_MEM` 879; without it, band b's record (ids 571+4b..574+4b) becomes a carried-over match in slot 2b, slot 2b+1 emptied; ids written highest first, the mark last; a band carried already (a power cut) is read as it is. An older build reads every new entry as no match. `EEPROM_FIRST_UNUSED` 880.
4. Glue (40c800d4): load and carry-over, save of changed ids only and never in TX; a dial move recalls only when the match to switch in changes; status shows the last reading's SWR (none is stored); `Pmr171Tuner_ClearMemory(slot or -1)` (refused in TX and during a tune) and `Pmr171Tuner_MemEntry(k, ...)` for the link.
5. Radio row "Clear tuner memory" (goal 4, 40c800d4): action row `ST_KEY_NONE + 61` (fix-83-5; was 50, which #6 keeps for Reset store) in the tuner group, ST_F_TX like the other tuner rows; the second press clears (the channel import's "press again"), any other key takes it back; refused in TX and during a tune.

## Review of #83, round 1 (Aram, 16 Dec 16:01 UTC, on 4f1ec8ca)
0. `origin/master` merged in (55f005d1, 18 commits): 3 conflicts, all id lines. `ui_configuration.h` keeps 877 tuner search, 878 PA temp limit (#48), 879 tuner memory, `EEPROM_FIRST_UNUSED` 880; test_fmapp pins 880 with both comments; test_settings' key bound `< 879u` (git's recorded resolution, checked by hand).
1. Blocking 1 (cac83bba): a tune that ends bypassed with a reading notes its band and frequency (`tun_t.nb_*`, RAM only); `tun_mem_pick` returns no miss within that tune's reach, so a dial step stays bypassed (the glue's `pick != slot` test is then -1 == -1) and a long TUNE starts a tune instead of recalling it. Each part's own match in its reach is still recalled. Cleared by a matched tune, a clear and a load. Test "rejected: ..." (4 checks failed on 4f1ec8ca's core).
2. Blocking 2 (cac83bba): bypass first, then the tried match, the lower kept (item 2 above). His case, saved 3.00 and bypass 1.00 at the default limit: `TUN_RES_BYPASS_OK`, 2 readings (failed before: result 1, matched). The existing try tests were changed to the new order: keep {4.00 bypass, 1.40}, 2 readings; the second miss {1.30, 5.00} ends bypassed; ours {5.00, 5.00, 1.10} 3 readings; new: neither within the limit runs the stock's search, 4 readings.
3. Follow-ups. Done: hysteresis (9bc87a12): at a miss, the match in use holds unless another is nearer by a quarter of the reach at the dial (20 m: about 17.6 kHz). Test: 10 dial moves at 14.174/14.176 MHz between 14.000 and 14.350 MHz, 0 relay moves (10 on cac83bba). Wait: the checksum (every bit of the 2 ids a slot is used, so it needs a third id a slot, beyond 571-618: new ids, a store change of its own) and auto tune remembering more than the last part (`auto_band`/`auto_hz` become a small list).

Tests on 1bbc1157 (code as 9bc87a12): test_tuner 959 checks, 0 failed; test_settings 6,426,368, 0 failed; test_fmapp ok; settings-rows-check 0 failing. `tools/build-uhsdr.sh firmware-pmr171` on 1bbc1157 through the lock: `layout ok`, no `warning:` or `error:` line; bank 1 808,896 B used, 108,608 B free.

## Ids (goal 5)
879 is free on this branch, master, `origin/pwr-watts` (its test checks 879 untouched) and `origin/pa-temp-limit` (878 there): checked by `git show` and `git grep` (one hit, a T9 table number). Only one new id was needed; 500-504 and 508-512 not used: `EEPROM_PMR171_FM_FREQ`'s comment says 495-512 are other jobs', not checked further.

## Tests (code on 40c800d4)
test_tuner 949 checks, 0 failed (918 before; new: store and recall by part, quantized position, reach, overlap holds, fallback, a part replaces it, clear one and all, eviction when full, try-first keeps, falls back to the stock and long searches, in reach no try, a trip during the try, auto once per part, the key, old store load, power-cut half-way, the mark, save round trip). test_settings 6,426,209, 0 failed. test_fmapp passed. test_uiapps 66,919, 0 failed. test_menuwalk ok. settings-rows-check 0 failing. `node --test web/test/` 302 pass, 0 fail.
- test_fmapp pins `EEPROM_FIRST_UNUSED`: it said 877 while this branch's base had 878 (#38 left it), so it failed on the base; now 880. test_settings' TX-flag list now runs to `ST_R_TUNER_CLEAR`.

## Review of #83, round 2 (Aram, 16 Dec 19:26 UTC, on 3cfadbeb), fixed in aee47120
1. Blocking: the note (`nb_*`) is now set the moment the tried match reads and is rejected (above the limit or not below bypass), before bypass or the search, so a tune that then ends through `end_abort` keeps it. Test: his case, bypass 5.00 and the match 9.00, the stop key, PTT, a trip, a power change and an unkey during the search's first reading, in the stock and the long search: each ends bypassed after 2 readings, the next dial step stays bypassed and a long TUNE starts a tune (10 checks, all failed on 3cfadbeb's core).
2. Done: a tried match with no reading of its own (`tun_t.try_open`) is not rejected and leaves no note, in `end_search` too. Test {1.50 bypass, no reading}: bypassed, the match still picked (failed before).
3. Done: the long search goes on after a rejected try unless bypass reads at or under 1.20 (`TUN_GOOD_X100`, its own stop); the stock's keeps stopping at bypass within the limit. Test {2.90, 5.00, 1.10}: matched, 3 readings (failed before: bypassed, 2).
4. Done: hysteresis at the rejected zone's edge: while bypassed the zone is a quarter of its reach wider. Test: 10 dial moves of 2 kHz across the edge at 14.070 MHz, 0 relay moves (10 before); recalled well past it, then back at the edge one move into the zone, then none (9 before).
5. Not done: a lasting note (removing the rejected match from the store, or keeping the note over a power cycle, a good tune elsewhere and a second rejection). Removing it loses that match at its own part, where it is good; keeping more notes needs a store change like the checksum's. Left for Aram and the coordinator to choose.

Tests on aee47120: test_tuner 984 checks, 0 failed (14 of the new ones fail on 3cfadbeb's tuner.c with the new tests). No other host test uses `tuner.h`'s struct (only comments in `mainview.h` and `oproto.h`). `tools/build-uhsdr.sh firmware-pmr171` on aee47120 through the lock: `layout ok`, no `warning:` or `error:` line, every check's count line 0 failing (its exit code was not captured); bank 1 808,992 B used, 108,512 B free (96 B less than 1bbc1157).

## Review of #83, round 3 (Aram, 16 Dec, on a8ee8200), fixed in 9d2a1a58
1. Blocking: a reading is now forward power at least `TUN_MIN_CALC_W` (averaged over the dwell), not `tun_swr_x100() != TUN_SWR_INF`, both for `got_reading` and for rejecting the tried match. A match that reflects all is a reading and is rejected; one with no forward power is not. Test: his case, bypass 1.50 and the saved match at 1.0 W forward, 1.0 W reflected: bypassed, the note set, the next 10 Hz step stays bypassed (failed on a8ee8200's logic). The round-2 "no reading" test now feeds zero forward power.
2. His answer on the lasting note: `tun_t.nb_hz[TUN_BANDS]`, one note per band in RAM (0 none), replacing `nb_set`/`nb_band`/`nb_hz`. Cleared only by a good tune on that band (matched, or the tried match kept); a new note on a band replaces that band's. No match is deleted. Tests: the note holds across dial moves on three bands, a good tune on 40 m and a stopped tune on 20 m; a good tune on 20 m clears it and the rejected match is still stored. With one shared note, as before, the 40 m and stopped-tune checks fail.
- Defaults I chose: clearing one match or all (`tun_mem_clear`) no longer clears the notes (his "cleared only by a good tune"); `tun_mem_load` (power-up) clears them, as they are RAM only.
- Not done: his follow-up (10 small moves where a match's own reach ends inside a rejected zone give 10 relay changes); not asked for in this round.

Tests on 9d2a1a58: test_tuner 989 checks, 0 failed (4 of the 5 new ones fail with the old reading test, 2 with one shared note). No other host test uses the note fields. `tools/build-uhsdr.sh firmware-pmr171` on 9d2a1a58 through the lock: `layout ok`, no `warning:` or `error:` line (its exit code was not captured); bank 1 808,960 B used, 108,544 B free (32 B more than aee47120).

## Build
`tools/build-uhsdr.sh firmware-pmr171` on 40c800d4, through the lock: `layout ok`; no `warning:` or `error:` line in the log; its checks print 0 failing. Bank 1: 807,440 B used, 110,064 B free; sectors 8-9 257,415 B. #64's report: 112,708 B free at 016a2de4, so 2,644 B less here; this branch also holds #38, so how much of that is this job's is not known (not built without it).

## Defaults I chose
- The search after a failed try runs from its own start ("as now", the brief), not from the neighbour's point through `begin_at` (the design report's idea).
- A carried-over match stays when a tune at a miss on its band fails (it is not that part's match); a positional match is preferred to it.
- When full, of the closest pair the higher frequency gives way.

## Not done (goal 4, the app's half)
- The link messages (list the 24 matches: band, kHz, side, L, C, carried-over flag; clear one or all, refused in TX and a tune) and the app page. The glue's `Pmr171Tuner_MemEntry` and `Pmr171Tuner_ClearMemory` are ready for them. Message ids and frames: not chosen; they follow `docs/protocol.md`'s rules.

## Device steps (goal 6; with the owner there, each key-up OK'd, ham bands, lowest step, once the relays are allowed)
1. Reach, 80 m and 20 m: tune at one frequency, then 3 s key-ups at 0.25, 0.5, 1 and 2 % above and below with no tune, reading the SWR each time; sets `reach_ppm`.
2. Carry-over: with a band match saved by today's build, flash this one, check the band's match comes back anywhere on the band, then "Clear tuner memory" and check bypass.

## Docs made out of date
`docs/settings-app.md` row added (this branch). `docs/protocol.md`: nothing yet. The design report's "Whether the settings table takes an action row: not checked": it does.

## Round 4: fit with #68 (Aram, 16 Dec 22:12 UTC; brief fix-83-4)
- Merge 7bd93035: `origin/tune-safety` (6a5ea7bf; #68 not yet on master when checked) merged with `--no-rerere-autoupdate`; no recorded resolution existed (git recorded preimages only). 3 conflicts: `ui_configuration.h` (878 PA temp, 879 the tuner memory mark, 880-963 #68's pwr-table), `test_fmapp.c` (its id pin), `tuner.c` (#68's `match_usable` over the per-band match dropped, #83's pick kept). test_tuner compiles again only from a284bd16 (#68's cap test read `T.match`).
- a284bd16, point 1, the SWR: each match keeps the SWR it was stored at (the search's best, the tried match's own reading, or the old band record's SWR at carry-over; an old record with none below 1.00 is dropped). Test: "old store: the SWR carried with its match", and #68's cap test now reads `T.mem[T.slot].swr_x100`.
- Point 2, #68's cap: `tun_mem_pick` takes only matches at or under `tun_trip_cap_x100`, so recall, the TUNE key and the try path never use one over it; it stays stored. Tests: #68's "recall under the cap" and "long TUNE under the cap" (unchanged), "over the cap: not picked, not tried". With the cap test disabled: 3 checks fail.
- Point 3, the try path: a dwell with no reading ends the tune (`TUN_RES_NO_READING`), bypass's or the tried match's, as #68 does for the search. Test: "try path, bypass unread" and "the tried match unread", keyed at most settle + dwell + 250 ms + 20. With the rule disabled: both fail.
- Point 4, the check: a third id per slot, C = SWR x100 (bits 9-0) and 6 check bits (15-10) from a CRC-16 over the slot number, A, B and the SWR. Checked in `tun_mem_decode` at load and in `mem_ok` on the RAM copy each time a match is picked, so before any relay moves; a bad check, or an SWR below 1.00 (a C never written), is no match. Tests: "no C", "a changed word", "slot 10's words in slot 6", "a match changed in RAM is never switched in". With `mem_ok`'s check disabled: 1 fails. The decode check alone disabled: that build failed (unused variable), so not measured.
- Ids: 964-987 `EEPROM_PMR171_TUNER_SWR` (slot k at 964+k), `EEPROM_FIRST_UNUSED` 988 (the store takes ids up to 1022). The glue writes C first: a power cut half-way fails the slot's check, never a wrong match.
- Defaults I chose: 6 check bits in one id, not 16 bits in a fourth (24 ids against 48 of the 59 left); a changed or swapped word passes about 1 in 64, the SWR floor catches a missing C every time. #83's own 2-id form (mark 1, never on master) loads with no C, so its matches drop: the test radio's are lost once. Over the cap: kept, not used (as #68).
- Tests on a284bd16: test_tuner 1013 checks, 0 failed; test_fmapp ok; test_tune, test_si5351, test_osc_own 0 failures. Full host suite not run (merge-check queue).
- Build: `tools/build-uhsdr.sh firmware-pmr171` on a284bd16 started 06:08 UTC; its log was still empty at 06:15 UTC (it was waiting in `flock`, on the build lock, seen with pstree), so I stopped it to leave nothing on the lock. Bank 1 free and the layout check: not known for this commit; the coordinator's merge check or a fresh build settles it.

## Round 5: fix-83-5 (Aram, 17 Dec 06:22 UTC)
- de921709: "Clear tuner memory" is `ST_KEY_NONE + 61`. Open PRs (38, `git grep` on each) take 50 (#6), 54-57 (master), 58-59 (#78), 60 (#66); 51-53 are free but were the power table's keys in 8fa72db9 until 7b7ab543, so not reused. test_settings failed at line 47 before; now 6433159 checks, 0 failed. test_uiapps 68260/0, test_tuner 1013/0 (on de921709).
- de921709: panelsim's `Pmr171Tuner_SimState` stores its match with `TUN_GOOD_X100` (1.20) as the sixth argument.
- The reserved-keys check of fix-66-9 (`origin/pwr-watts`) is not on this branch: only the key-50 check is; 58-61 go into it when #66 merges.
- Panelsim check on de921709: pid 3980338 still running at hand-back, log `~/.cache/openpmr-jobs/fix-83-5/panelsim-de921709.log`; result not known.

## Next
Aram's review of round 4. Then his follow-up at the zone edge, the auto-tune list, and the link messages and the app page (a job of its own).
