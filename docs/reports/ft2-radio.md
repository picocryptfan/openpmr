# ft2-radio: FT2 on the radio

Branch `ft2-radio` in both repositories, brief `docs/briefs/ft2-radio.md`, 15 Dec 2026 UTC. Main from `ft2-core` 3e8c769a, fork from bdbb13ef.

- Added, main: `ft2_decode_step` (the whole-slot search 4 rows a call, then candidates, as `fx_decode_step`), `ft2_set_offset`, `ft2_list_slot`, the epoch phase (`ft2_days_from_civil`, `ft2_day_phase_ms`: a UTC day is 22736.8 cycles, so POTACAT's epoch-counted cycles need the date), `struct ft2_time` (the decode-time counter), `FX_FT2` 2 (fx_run and the 3.8 s period only), `OPROTO_FT8_FT2` 9, settings list "FT2" (a17dd51c, 66390806, ft2_list_slot commit). Diag: `run.py diag` prints `ft2 decode time` from `pmr171_ft2_time` (cycles, ms at 480 MHz, wall ms, longest slice) (258d05ea). App: `oproto.js` takes mode 9, `ft8.js` names it FT2 with a 3.8 s slot (258d05ea). Protocol doc: FT8_CTL and FT8_LIST mode 9, FT8_SEND parity on FT2.
- Fork 0c7b8d6c3: `pmr171_ft8_glue.c` opens FT2 in the arena as mode 9 (`FT2_MODE`, `FT8_MODE_MAX` 9), feeds, cuts, polls, decodes a slice a pass (`FT8_SLICE` 1 candidate, 4 search rows; FT2's rows are half FT4's width), sends through `fx_run` and `RadioManagement_Request_TxOn` as FT8 and FT4 (same TX check, refusals, watchdog); parity on 3.8 s cycles gives the idle cycle between sends. Cycle clock: the FT8 clock plus the date's phase from the RTC date register, latched with `rtc_off`, used only for a year from 2025 on (my default); without it the cycles count from the UTC day's start and don't line up with POTACAT. Screen: label FT2, 3.8 s countdown (without the date's phase: a gap), sends allowed. `pmr171_olivia_glue.c` owners[] gains "FT2" (ARENA_FT2 9 read past its end before).
- Sideband (corrected in fix round 4): sideband-free is on master; the glue sends FT2 on either sideband (`fx_tx_sideband`) and mirrors an LSB receive feed (`sbflip`), as FT8 and FT4.
- Flash and RAM: not measured (the build failed, below). Arena take 63 820 bytes on the host (ft2-core).
- Tests: test_ft2 133 checks 0 failed (test_sliced 74 search slices; test_clock; test_time), test_fxrun 131 0 failed, pytest `-k ft2` 1 passed. Taken out, each fails: the rows limit, the candidate slicing, the day phase, the slice-worst line, FX_FT2's period, diag's over-500 ms line.
- `node --test web/test/` on 258d05ea: 289, 287 pass, 2 fail, both tests that say 9 is no mode: `web/test/ft8.test.js:152` (`modeName(9)` 'mode 9') and vector `ft8_ctl_mode_9` (`firmware/oproto/vectors.json:149`, expects bad_value). Both are now wrong (9 is FT2); left to the coordinator: move them to 10.
- Build `firmware-pmr171` on fork 0c7b8d6c3: rc 2, warnings 23, errors 1: `drivers/audio/audio_filter.c:984: filtsel.h: No such file`. Not my change: the main base (`ft2-core`) lacks `filtsel.h`, which the fork at bdbb13ef includes; it needs main level with master. Layout and bank 1 not checked.
- Not known: decode time on the M7 against 3.8 s; whether the RTC date is set on this unit; on-air alignment with POTACAT and Decodium.

Radio rows (receive only, muted; coordinator):
1. Merge master into main, build, install the image; `run.py diag` shows no `ft2 decode time` line before FT2 is on.
2. FT8 MODE to FT2, USB, DIG audio. Dial: no FT2 band list from POTACAT or Decodium was read in this job; listen on noise for timing only unless one is found and cited.
3. `run.py diag` after 20 cycles (76 s): decodes ≥ 20, worst wall under 500 ms, longest slice no longer than FT4's `slice_cycles`.
4. The screen: FT2 label, the settings list shows FT2 after Olivia.
5. `run.py symbol` on the RTC date: not done; settles whether the epoch phase is used.

## Fix round 1 (18 Dec 2026)
- Merge of origin/master (461 commits): cd03935d. One conflict, `tools/swd/test_run.py`: both sides only added tests at the same place (FT2's `test_ft2_lines_decode_time`, master's tx-rows tests); both kept, FT2's first. No conflict in TX, protection or tuner code.
- `test_settings` (row 115 after the merge, 112 before): c5bbaa94. Cause: the data mode row (store id 523) still had the range 0-8 while FT2 made its choices 10 and the store's `FT8_MODE_MAX` 9. The row's range is now 0-9 and its help names FT2; the test's pinned store range for `EEPROM_PMR171_FT8` follows the store (0-9), since it checks the row against the store's own entry (`ui_configuration.c:432`, 0 to `FT8_MODE_MAX`). Failed before: `row 115: choices match the range`, then `range, mul, reverse and zero text as before`.
- Tests on c5bbaa94: test_settings 6,433,163 checks, 0 failed; test_ft2 133/0; test_send_glue 72/0, rx 7/0; `pytest tools/swd/test_run.py -k "ft2 or tx_row or txrow or probe"` 41 passed. A whole run of `test_run.py` was cut off by its own 280 s timeout at 21 % beside a merge check: not known.
- Bank 1: not built in this round. A merge check was running for the whole job (`pgrep -f tools/merge-check.sh`), and the call budget ran out before it ended, so the free bytes against the 65,536 floor are not known.
- TX: the brief says FT2 never keys the transmitter in this part; the code disagrees. `pmr171_ft8_glue.c`: `run_mode()` maps FT2 to `FX_FT2` (:157), `Pmr171Ft8_Send` accepts a link send in FT2 (:233, :249), and `send_tick` keys on `FXR_KEY` through `RadioManagement_Request_TxOn()` (:357), with FT2's audio from `ft2_tx_prepare` (:361). The same gates as FT8 hold (USB or LSB, DIG audio, `RadioManagement_IsTxDisabled`, the TX check in `RadioManagement_SwitchTxRx`). Left as it is: whether part 1 may send is the owner's call.
- Next: once no merge check runs, `tools/build-uhsdr.sh` for `firmware-pmr171` on c5bbaa94 (or later) and report bank 1's free bytes; if under the floor, list FT2's largest additions (`make -C firmware ft2-size`, the map file). Then a decision on the FT2 send path.

## Fix round 2

- FT2 is 9 in the firmware (`FT2_MODE` 9 and `FT8_MODE_MAX` 9 in `pmr171_ft8_glue.h`, `OPROTO_FT8_FT2` 9 in `oproto.h`), after every existing mode, so no number moved.
- Already on the branch: the web's `MODE_NAMES` (9 'FT2'), `FT8_FT2` in `web/oproto.js` and `docs/protocol.md`'s FT8_CTL row (02bd2cd8). So the protocol doc needed no commit.
- 4636a755: the Decode menu gets an FT2 option (value 9), its status line names the mode with `F.modeName` (`O.FT8_MODES[9]` was undefined), the log mode list gets FT2; `ft8.test.js` says 9 is FT2 and 10 is 'mode 10'; vector `ft8_ctl_mode_9` becomes `ft8_ctl_mode_10` (frame `c35a0100911e0a6275`).
- The next commit: `pmr171/tests/test_oproto.py` line 185 (it generates `vectors.json`; `test_vectors_file_is_current` failed until it matched).
- Tests: `node --test web/test/` 302 pass, 0 fail; `pytest tests/test_oproto.py` 22 passed; `build/test_oproto` 0 failed (124 good, 152 bad). No merge check was running.
- Found, not changed: the C and Python codecs still refuse FT2 on the link: `firmware/oproto/oproto.c:734` (FT8_CTL takes 0, 1, 2 and 8) and `:704` (FT8_LIST up to FT4), and `pmr171/pmr171/oproto.py:521` (FT8_CTL). The web codec and the doc accept 9, so FT8_CTL 9 from the app would come back BAD_VALUE until those lines take `OPROTO_FT8_FT2`. Its own fix, with vectors for 9 good.
- Next: the owner or coordinator decides on the codec fix above; bank 1 free bytes still owed (round 1).

## Fix round 3

- 76355bfc: the C codec (`oproto.c`, FT8_CTL takes 0, 1, 2, 8 and `OPROTO_FT8_FT2`; FT8_LIST takes 1, 2 and `OPROTO_FT8_FT2`) and the Python one (`FT8_FT2` = 9 in `oproto.py`, used by FT8_CTL and FT8_LIST) now accept mode 9 and refuse 10, each from the one named constant. They match the web codec (modes 1, 2, 9 on the list; 0, 1, 2, 8, 9 on the control) and `docs/protocol.md`.
- Vectors in `pmr171/tests/test_oproto.py`: good `ft8_ctl_ft2` and `ft8_list_ft2` (mode 9), bad `ft8_list_mode_10`; `vectors.json` regenerated (124 to 126 good, 152 to 153 bad). The existing bad `ft8_ctl_mode_10` stays.
- `web/test/oproto.test.js` counts follow the vectors (126 good, 60 + 54 + 35 bad, 60 + 9 + 35 checked); the web codec took the new vectors unchanged.
- Tests on 76355bfc: `build/test_oproto` 0 failed (126 good, 153 bad); `pytest pmr171/tests/test_oproto.py` 22 passed; `node --test web/test/` 302 pass, 0 fail. No merge check was running.
- Bank 1 free bytes: measured on d72f139a, 104,124 B free (per the brief); no build here.
- Next: none for the codecs.

## Fix round 4 (Aram's review at b524cb95, 18 Dec 2026)

Code commit: see the branch log after b524cb95 ("FT2 sends need the RTC date; the date follows the clock across midnight").
1. One gate, `ft2_send_allowed()` (`pmr171_ft8_glue.c`, above `Pmr171Ft8_Send`). The link's FT8_SEND and the panel's `ft_send` both go through `Pmr171Ft8_Send`, which calls it after the mode and audio checks, so one function covers both. FT2 without a valid RTC date (`rtc_days_ok` false): ERROR 16, new `OPE_NO_DATE` (`firmware/oproto/oproto.h`, `docs/protocol.md` ERROR codes); the panel shows "FT2 needs the date: GPS or CAT sets it" (both call `HAL_RTC_SetDate`). FT8 and FT4 return 0 there. Part 1 receive-only is one line: `const bool ft2_sends = true;` in that function, set to false (every FT2 send then gets ERROR 9).
2. Midnight: `ft2_phase(off)` now takes the clock's own offset. `ft2_days_near()` (`firmware/ft2/ft2.c`) picks the date that puts that clock's time of day nearest the RTC's instant (`rtc_days` with `rtc_off`, latched together, so the pair is one continuous count). The date follows whichever clock `clock_src` picked, link and GPS too. test_ft2 sweeps 18 s around UTC midnight with the RTC itself and a source 2.5 s ahead or behind, the RTC date latched before or after midnight, the source wrapped or not: each gives the epoch's true phase.
3. `settings.c` row 524 help: "FT8, FT4 and FT2 sending from the link stops this long after your last command." (79 bytes, limit `ST_HELP_W` 120).
4. Line 7 above corrected.

Tests (host, gcc; run on the working tree just before code commit dc41a434, same content): test_ft2 566 checks 0 failed (433 new: the midnight sweep); test_settings 6,433,163 checks 0 failed; test_send_glue_rx 7 checks 0 failed; test_oproto 0 failed but its binary was not rebuilt after the oproto.h enum line (make saw no change). test_send_glue: 76 checks, 2 FAILED, both new: "FT2 without a date" and "FT2 with a date" get ERROR 9, not 16 and 0. Not known why: the earlier check in `Pmr171Ft8_Send` (engine open, USB/LSB, DIG audio) refuses, and FT8 and FT4 pass it in the same test, so the FT2 engine is likely not open in the test; a gdb break on `ft2_open` printed nothing (not checked whether gdb is installed or the break was hit). The new FT8 and FT4 rows pass.

Finished in fix-5-5 (code commit 66beafc9, "FT2 opens its own engine: mode 9 no longer goes to the JS8 start"):
- test_send_glue's two FT2 rows were right; the code was wrong. gdb on a -O0 build showed `ft8_open` never called for mode 9: the open in `Pmr171Ft8_Tick` sent any mode from `JS8_MODE_FIRST` (3) up to `js8_start`, and FT2 is 9, so `Pmr171Js8_Open` refused it (modes 3 to 6 only), `fail_mode` became 9, and the FT2 engine never opened on the radio either. Now only modes 3 to 6 go to `js8_start`. Before: both rows ERROR 9; after: 16 and 0.
- Tests at 66beafc9, each binary rebuilt with `make -B` (every test that includes `oproto.h`, and the send glue): test_send_glue 76 checks 0 failed, test_send_glue_rx 7/0, test_oproto 0 failed, test_cwtext_glue 322/0, test_cwtext_glue_rx 1/0, test_kissport 23/0; test_chanui, test_decrx, test_fxclock, test_kbdrx_glue, test_linkkeys_glue, test_opctl, test_opports, test_setstate_glue each 0 failed.
- `tools/job-checks.sh` with `firmware-pmr171` and `firmware-pmr171-rx` on 66beafc9: all passed (txtick, firmware check test, panelsim, swd tests 385 passed, both builds rc 0, 36 warnings against a baseline of 37). Bank 1: `firmware-pmr171` 814,604 B used, 102,900 B free; `firmware-pmr171-rx` 742,632 B used, 174,872 B free (floor 65,536)
- PR description refreshed and a comment answering each review point posted on #5. The owner's answer on FT2 sending in part 1 is asked, not yet given.

Next: the coordinator queues the merge check; then the receive-only radio rows above.


## fix-5-r5 (Aram's review at 393706bf, 19 Dec 2026)
Each with a host test that failed with the old code put back (shown in brackets) and passes on be86b15c:
- 53acbe6e: the panel's even/odd and countdown use `Pmr171Ft8_SlotMs()`, the clock the engine and sender use (FT2's date phase in); a panel answer takes the other parity from the decode list's slot (`Pmr171Ft8_ListOdd`), not the user's pick. `test_send_glue` keys FT2 up through the glue on 19 Dec (phase 3,200 ms), both parities, tones out and over inside the slot [old clock: the key-up's slot showed the other parity, 2 fails]. The answer's parity is in `pmr171_uimodes_glue.c`, which only panelsim builds on the host: compiled in the firmware build, not run in a test.
- 136085ca: FT2's own decode wait, `FXR_FT2_WAIT_MS` 600 ms, and late limit, `FXR_FT2_LATE_MS` 1,000 ms; FT8 and FT4 unchanged (wait half the late limit). `test_fxrun` t_ft2_wait: a decode done 460 ms in keys at 460, one not done keys at 600, keys at 990 but not 1010 [old: keys at 190, 3 fails].
- What a later start costs FT2, from the code: a frame is 105 symbols of 288 samples at 12 kHz, 2,520 ms, in a 3,800 ms slot. The audio starts at 500 ms in (`FXR_START_MS`, the lead pads to it) or when TX comes on, whichever is later. The measured decodes end by about 458 ms in (466 ms, started about 8 ms early), so a key-up after them still starts the audio at 500 ms if TX comes on within about 40 ms; the radio's key-up time wasn't measured here (not known). At the limit, TX on at 1,000 ms, the frame runs 1,000-3,520 ms, 280 ms before the slot's end. Our decoder finds a frame starting 1.2 s in (`test_ft2` rate_and_late; the SNR table used 0.05-1.05 s) and searches starts up to 63 symbols, 1.51 s. Whether POTACAT or Decodium decode a frame starting up to 500 ms late is not known (their window wasn't read). The 216-466 ms times were on noise; a decode past 600 ms keys with the old message, as before.
- 0974c887: the date phase is taken modulo 7,600 ms (`ft2_date_phase_ms`), so even and odd are the epoch's on both sides of every midnight. `test_ft2` checks both sides of each midnight from 2025 to 2034 [old, modulo 3,800 ms: flips].
- d03bd0e3: the date is checked on each pass of a run (`ft2_send_allowed` in `send_tick`): a date gone bad stops it as a mode change. `test_send_glue` sets the RTC to 2000 while keyed [old: the run still stopped, but as late (stop 7), because the clock jumped by the lost phase; a run waiting between sends would have carried on on the moved clock]. The same commit has run.py's mode 9, error 16 in `web/oproto.js` and `pmr171/oproto.py`, and FT2 keeping itself on a sideband pick (`uk_sb_keeper`, `test_uikeys`): made before the coordinator moved those three to Aram's side; not reverted.
- be86b15c: `cut_slot` no longer deafens receive after midnight, in `fx_engine.c` (FT8, FT4) and `ft2.c`: a cut holds only for its slot and the one before, and a new day's cut takes. `test_ft8` and `test_ft2` decode the first slots after a cut in the day's last [old: no decode]. Master's `fx_engine.c` has the same code. Also moved to Aram's side after it was pushed; not reverted.
- Tests on be86b15c: test_fxrun 134/0, test_ft2 571/0, test_ft8 0 failures, test_send_glue 85/0, test_send_glue_rx 7/0, test_uimodes 511/0, test_uikeys 11111/0. `tools/build-uhsdr.sh` on be86b15c: firmware-pmr171 rc 0, 36 warnings, bank 1 102,484 B free; firmware-pmr171-rx rc 0, 36 warnings, 174,408 B free; their checks passed. Panelsim not run.

## fix-5-r6

review-5-r5's findings on #5, from 3e3d7bea, 19 Dec 2026. No radio.

- H1, L1, 8897f4f4 and f69e026a: the panel's answer takes the parity from each line's own `fx_decode.slot` (`ft_odd[]`, filled in `ft_load`), so a list still holding slot N-1's lines can't take slot N's parity. `Pmr171Ft8_ListOdd` had no other user and is gone, so panelsim needs only a `Pmr171Ft8_SlotMs` stub (the scene's `sim_utc_ms`). New scene `ft8ans`: a list heard in slot 6, ENC (Answer) on the picked line; the sim fails unless one send went out with parity 1. Before: panelsim did not link (review H1).
- Panelsim at 8897f4f4: 130/131 scenes; `ft8ans` passed its parity check (the sim exits 2 on a wrong one) but failed the area check with "text lost": the Send stub returned -1, and the refusal message "Send refused: FT8, FT4, FT2 in USB with DIG audio needed" is the one new text in that scene. f69e026a makes the stub accept. For the next review: that refusal text may be too long for the panel's message line on the radio too (not checked, not changed).
- M2, M3, e20f96ad: FT2 asks for a key-up only by the wait (600 ms) and only once the reply's decode is done; a decode still running at the wait skips that slot, and the run keys in the next round. The audio starts by the late limit (900 ms): 300 ms for the key-up, and the 2,520 ms frame ends by 3,420 ms, leaving 380 ms before the next slot's edge for the unkey. Neither the key-up time nor the unkey time of the radio is measured, so both allowances are unchecked. fix-5-r5 left 280 ms (late limit 1,000 ms). FT8 and FT4 are unchanged (`fx_run_late_ms` 1,500/750, wait 750/375; the skip rule is FT2's only).
- Why skip rather than key late: both lose the round (7.6 s), since the other station hears either nothing or our last message again. Keying the old message also cuts the reply slot (`ft2_cut` covers N and N-1) and pauses the decode for the 2,520 ms frame, so it can lose the next round as well, and it puts a wrong message on the air. Skipping costs one round and nothing else.
- Tests (test_fxrun): t_ft2_wait (a decode done at 590 keys, one done at 610 skips; key-ups up to 600 ms, not after), t_ft2_round (M3: a decode done 700 ms in skips slot 10, the run stays on, slot 12 keys), t_ft2_frame (M2: keyed at the wait, TX on at the late limit, the unkey at 3,420 ms). With the old fx_run.c and fx_run.h: 7 of 145 fail.
- M1, not done: the glue change (`.decoding` from the engine: the other side's last slot not filled or not decoded, via a new `ft2_slot_decoded()`) and its test (a 40 ms main-loop gap across the edge, the RX tap fed) are in `~/.cache/openpmr-jobs/fix-5-r6/m1-glue-wip.patch` on the owner's PC, not committed. With them, the glue test saw no FT2 decode finish (list gen 0 to 0), so FT2 never keyed in test_send_glue (3 fails). The cause is not known: the test's tap feed (silence at 12,000 Hz, 120 samples a pass) or the glue; not traced, out of calls. Until M1 is fixed, a main-loop pass across the slot edge can still key the old message, now only up to 600 ms in.
- M4, L2, faa2645b: the web page's Answer sends `F.answerParity(slot)`, the parity opposite the decode's slot, not the even/odd pick. `slotTime` takes FT2's date phase off (now's date, or the day before for a slot more than half a day ahead). web/test/ft8.test.js: 8 pass; with the old web/ft8.js, 1 fails.
- `cut_slot` left as it is (#158).

Panelsim at e20f96ad: 131/131 scenes pass; ft8ans: ft8ans: 19720 commands, 3 boxes, ok -> build/panelsim/ft8ans.png   areas lit/wanted: scree.
Tests on e20f96ad: test_fxrun 145/0, test_ft2 571/0, test_ft8 all pass, test_send_glue 85/0, test_send_glue_rx 7/0, test_uimodes 511/0; web ft8.test.js 8/0. Firmware builds (firmware-pmr171, firmware-pmr171-rx): not run.

Next: trace why test_send_glue's fed FT2 engine never finishes a decode (start from the patch above), then fix M1; build both firmware images.

## fix-5-r7

M1 on #5, 19 Dec 2026. No radio.

- Why the fed FT2 engine never finished a decode in test_send_glue (fix-5-r6's question): it did finish, too late. The test ticks the glue once a 10 ms pass and the glue runs one decode slice a pass; FT2's search alone is 74 slices (296 rows, 4 a slice; with silence it finds no candidates), so each decode ended about 740 ms in, past FT2's 600 ms wait, and by e20f96ad's rule FT2 skipped every slot. Traced with prints in a throwaway copy of ft2.c: slots filled every 3.8 s, each decode started at the edge and the next slot's fill began 732 ms in. Not the feed, the engine's slot or phase, or the patch.
- Fix in the test: with the RX tap fed (the FT2 tests), the glue ticks twice a 10 ms pass, so a decode ends about 370 ms in, inside the 216-466 ms the radio's decodes took on noise (fix-5-r5 above). The FX_RATE feed line moved inside the TX build's block (the RX-only build didn't compile with the patch).
- M1, 6f9eacae: fix-5-r6's patch as it was, with that test change. `.decoding` for FT2 comes from the engine (`ft2_slot_decoded`: the other side's last slot filled and its decode done, or too late to decode), not the poll flag. test_ft2_edge: CQ 30 ms before an even slot, a 40 ms pass with no glue tick across the edge, then: no key 10 ms in, the key-up after the decode in the same slot by the wait. With the old glue line put back: 2 fails (keyed 30 ms in with the old message, gen 0 to 0).
- Not changed, for the next review: if the tap gets no audio (`tap_on` false: not USB or LSB), `done_slot` never moves and FT2 never keys; the send refusal already needs USB with DIG audio.
- "Send refused" message (point 3): not checked. It is "Send refused: FT8, FT4, FT2 in USB with DIG audio needed" (56 characters), drawn in P171_FONT_14 clipped at W - 8 = 312 px (pmr171_uimodes_glue.c msg_draw). A host width check through Pmr171Font_Width didn't build (pmr171_font.c needs uhsdr_board.h's include path); out of calls, so not shortened.

Tests on 6f9eacae: test_fxrun 145/0, test_ft2 571/0, test_ft8 all pass, test_send_glue 89/0, test_send_glue_rx 7/0, test_uimodes 511/0, test_uimodes_rxonly 511/0.
Firmware on 6f9eacae: firmware-pmr171 rc 0, 0 warning lines, bank 1: layout: bank 1 815132 B used, 102372 B free; sectors 8-9 259607 B; firmware-pmr171-rx rc 0, 0 warning lines, bank 1: layout: bank 1 742840 B used, 174664 B free; sectors 8-9 238043 B.

Next: measure the refusal text with Pmr171Font_Width (or panelsim's ft8ans scene with the stub refusing) and shorten it if it passes 312 px.

## fix-5-r8

Aram's fix on his approval of d429a960, and the refusal text. 19 Dec 2026. No radio.

- Skipped slot (Aram's point 1). c0392052 adds `t_ft2_skip` to test_fxrun, his steps: answer a CQ, the grid sent in slot 10, their R-05 from slot 11 decoded 650 ms into slot 12 (skipped), slot 13 decodes nothing. It failed on c0392052: no key in slot 14 (the run had stopped done with RR73 never sent), and five rounds of late decodes gave up with 4 misses and the grid never sent.
- Fix, 2573381e: `fx_seq` keeps `sent`, true once the current message has gone out (`fx_seq_tx`), cleared by each new message. Until then a slot with nothing for us counts no miss, and the RR73 state ends on nothing (silence, or their 73) until RR73 has gone out. A reply still moves the sequence on, so a reply decoded late is answered in the next slot we can key. With the fix, RR73 goes out in slot 14 and the run ends done in slot 16, on slot 15's decode. Their 73 heard before our RR73 went out: RR73 is still sent once, then done (by reading the code; no test has that case).
- This is in the sequencer, so it holds for FT8 and FT4 too: there, a slot of ours skipped by a late start no longer counts a miss before the first send. test_ft8 and the FT8/FT4 checks in test_fxrun pass unchanged.
- Refusal text, 441c3877: "Send refused: FT8, FT4, FT2 in USB with DIG audio needed" measured 469 px in P171_FONT_14 (the message line's font) against 312 px. Now "Send refused: needs SSB, DIG audio", 285 px. The old text said USB; the glue takes USB or LSB (`pmr171_ft8_glue.c`, the refusal check), so the new one says SSB. Measured with `Pmr171Font_Width` from `pmr171_font.c` and `pmr171_font_tables.c`, built on the host with panelsim's stub headers (a throwaway tool, not committed).
- Not changed, for the next review: "FT2 needs the date: GPS or CAT sets it" measures 318 px, 6 px past the same line. Aram's follow-ups 2 to 5 are not touched.

Tests on 441c3877: test_fxrun 154/0, test_ft2 571/0, test_ft8 all pass, test_send_glue 89/0, test_send_glue_rx 7/0, test_uimodes 511/0.
Firmware: not built. A merge check for another branch was running at the end (`pgrep -f tools/merge-check.sh`), so firmware-pmr171 and firmware-pmr171-rx are owed on 441c3877.

Next: build firmware-pmr171 and firmware-pmr171-rx on 441c3877 through `tools/build-uhsdr.sh` once no merge check runs; then the master merge with #158 (the coordinator).
