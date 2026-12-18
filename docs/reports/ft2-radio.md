# ft2-radio: FT2 on the radio

Branch `ft2-radio` in both repositories, brief `docs/briefs/ft2-radio.md`, 15 Dec 2026 UTC. Main from `ft2-core` 3e8c769a, fork from bdbb13ef.

- Added, main: `ft2_decode_step` (the whole-slot search 4 rows a call, then candidates, as `fx_decode_step`), `ft2_set_offset`, `ft2_list_slot`, the epoch phase (`ft2_days_from_civil`, `ft2_day_phase_ms`: a UTC day is 22736.8 cycles, so POTACAT's epoch-counted cycles need the date), `struct ft2_time` (the decode-time counter), `FX_FT2` 2 (fx_run and the 3.8 s period only), `OPROTO_FT8_FT2` 9, settings list "FT2" (a17dd51c, 66390806, ft2_list_slot commit). Diag: `run.py diag` prints `ft2 decode time` from `pmr171_ft2_time` (cycles, ms at 480 MHz, wall ms, longest slice) (258d05ea). App: `oproto.js` takes mode 9, `ft8.js` names it FT2 with a 3.8 s slot (258d05ea). Protocol doc: FT8_CTL and FT8_LIST mode 9, FT8_SEND parity on FT2.
- Fork 0c7b8d6c3: `pmr171_ft8_glue.c` opens FT2 in the arena as mode 9 (`FT2_MODE`, `FT8_MODE_MAX` 9), feeds, cuts, polls, decodes a slice a pass (`FT8_SLICE` 1 candidate, 4 search rows; FT2's rows are half FT4's width), sends through `fx_run` and `RadioManagement_Request_TxOn` as FT8 and FT4 (same TX check, refusals, watchdog); parity on 3.8 s cycles gives the idle cycle between sends. Cycle clock: the FT8 clock plus the date's phase from the RTC date register, latched with `rtc_off`, used only for a year from 2025 on (my default); without it the cycles count from the UTC day's start and don't line up with POTACAT. Screen: label FT2, 3.8 s countdown (without the date's phase: a gap), sends allowed. `pmr171_olivia_glue.c` owners[] gains "FT2" (ARENA_FT2 9 read past its end before).
- Sideband: `sideband-free` isn't on origin/master; FT2 matches FT8 today: receive tap and sends in USB only. LSB is not done.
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
