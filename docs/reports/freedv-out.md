# No FreeDV on the radio (freedv-out)

Running record, 28 Dec 2026. Brief: `docs/briefs/freedv-out.md`. Branch `freedv-out`, from `master` 10426a874.
State: the firmware cut, the host tests, the object comparison, panelsim, the app and the words are done. The firmware build, the full host suite and the TX review are not.

## Done
| Item | Commit | Evidence |
|---|---|---|
| The firmware without FreeDV: modem, screen, MODE-hold panel, settings rows, TX path, build flags | a77842068 | `armsyn.sh`: 702 files, 0 with errors, on 82230c476 |
| The host tests' build without FreeDV: `test_fdv700`, `test_send_glue_fdv`, `test_fdvframe`, `test_fdvair`, `test_fdv` out; `test_voicelim` without its codec part (455,714 checks), every other mode's kept; `test_romtab` (6,349) and its data file generated anew, the same 1,919 words | "Host tests: ..." | each run passed |
| `test_pttend`, from `test_fdvtail`'s rows that were not about FreeDV: whoever holds the PTT, a release, a stop, a lost link, a refusal, CAT's power off and the TX timer, in DIGI, USB and CW. The same test on 10426a874's sources, with `USE_FREEDV` on, ends every over at the same ms | the same | 0 lines differ |
| Every other test that names FreeDV: 23 built and passed, among them `test_uikeys` (the Modes list has every mode once and not number 9), `test_settings` ("Mode" steps 8 to 10 and back, no FreeDV row) and `test_txchain` (codec 1 refused with crypt on as RTTY is, keyed without) | "Tests: ..." | each run passed |
| The sources nothing links: `drivers/freedv`, `freedv_uhsdr.*`, `freedv_test_data.c`, `pmr171_fdv*` | 82230c476 | the same run |
| `test_t9`: `t9_english.c` is generated and holds each radio word's byte offset in `t9_words`. Taking FREEDV out moved every later word by 7 bytes, and the table still had the old offsets and 273 words, not 272. Rebuilt with `make t9-table`; the test is unchanged. A radio built before this would have offered cut-off words | 6d0002613 | 102 checks failed on 67b741d4d; all pass |
| "Mode" set to 9 is refused from every mode, with nothing changed: `test_modeset_glue`, whose stand-in digital mode numbers were the old ones, so it had not built since the cut | 6d0002613 | with the refusal taken out of a copy, 74 lines fail |
| The 80 host tests whose rule names a changed file and that had not been built since the cut | on 6d0002613 | all pass (`test_ambench` with its readings file: 1,402 checks) |
| The app: `strip.js` `goneRead` asks once a session for "Mode" choice 9's name and hides FreeDV only when the radio names it something else. The settings page leaves out "-", and a saved file with FreeDV in it leaves the mode alone. No new capability bit | 9dd0c6ecc | 107 of 107 in the files it touches; of all 963 one failed before its test was mended (below) |
| Panelsim and the modem hosts without FreeDV | ef49944c4 (only two deleted files, its message claims more), 2fc5cb4c5, f248d7495, and the scenes' row counts after it | see Tests |

Tests changed because what they check changed: `oproto.test.js` (the radio's name for 9 is "-", the app keeps "FreeDV") and `settings-rows.test.js` (a select offers every choice but "-"). `settings-words.js` no longer lists "-" as a value a radio can store. Panelsim's `fdvlist`, `fdvrtty`, `fdvpsk` and `fdvam` are now `declist`, `decrtty`, `decpsk` and `decam`, from RTTY or PSK; `fdv`, `fdvns` and `fdvtx` are gone. `setbeacon` and `setkoch` step three rows fewer. Its second SWR sweep port had no split stand-in, a warning `master` has too and that fails the check: mended here.

## What used it (brief 1)
- The datac modem (`firmware/datac`) and `ldpc16` use `firmware/third_party/codec2`, not `drivers/freedv`. The submodule stays.
- The noise reduction shared FreeDV's buffer (`mmb`) and its `COMP` type: both are now in `audio_nr.h`. By the declarations `mmb` goes from 10,368 to 8,192 bytes; the four noise-reduction buffers are the same size.
- `pmr171_romtab` built three FreeDV tables at start (`hanning`, `gt_alpha5_root`, the 700D Q filter). They are out, and `test_romtab --emit` matches the data file. Its count of free words between the tables is 18, not 19: one 89-word table went.
- `firmware/fsk` is our own code and stays.

## Numbers kept
- `DigitalMode_Gone1` = 1, `UK_MD_FDV` = 9 and `ARENA_FREEDV` keep their places. RTTY and BPSK keep 2 and 3.
- Refusal 75 stays in the table; nothing sends it. Store id 562 and link items 4102 and 4103 are never to be used again. Id 562 stays defined as reserved in the store's list, so `tools/check-store-ids.py` keeps it taken.
- "Mode" choice 9 is named "-". `st_step` steps over it, and setting it is refused through `Pmr171ModeKey_Set`.

## A radio left in FreeDV
`fdv_gone()` in `pmr171_modekey_glue.c` runs at the end of the settings load, after both VFOs' band memories are read. A start-up mode or band memory in FreeDV becomes LSB if FreeDV's kept sideband pick was LSB, else USB. `test_modekey_glue` runs it for each side, each start-up codec and both VFOs' band memories: nothing else moves and nothing is keyed.
A channel record holds a stock CAT mode, and `set_cat_mode` starts plain DIGI for a DIGI one, so no channel path to FreeDV was found there. `test_chan_glue` and `test_chanrecall_glue` pass.

## For the TX review (xhigh)
- `radio_management.c`: the three FreeDV tail blocks in and around `RadioManagement_HandlePttOnOff`, `tail_on` and `RadioManagement_TailOn` are out. `RadioManagement_LettingGo` is now only "release asked for, not yet taken". `Released`, `TailStop` and `TailLinkGone` stay, for the closing tone and stops.
- `radio_management.c` key-up checks: the 700D check is out, and the crypt check always passes `PMR171_CRYPT_NO_DIGI`. `RadioManagement_IsTxAtZeroIF` lost its FreeDV term.
- `tx_processor.c`: the FreeDV case, its function and its lines in `TxProcessor_SoundClear` are out.
- `pmr171_vox_glue.c` `.ending` is 0; `pmr171_oproto_glue.c` no longer asks `TailOn` for `own`.
- `ts.digital_mode` 1 has no case in the TX processor. The digital-mode menu row and `UiAction_ChangeDigitalMode` step past it.

- Seen while testing, the same on 10426a874: the app's PTT on, sent in the same pass as another holder's release, does not hold the over: TX ends, and that PTT keys nothing (`test_pttend`'s first form of the check). Not changed here.
- 40dc91371 was pushed with 4 checks of the new `test_pttend` failing: the checks were wrong (the base failed the same 4), and the commit after it mends them.

### The objects, function by function
10426a874 against f248d7495, the 146 files of `drivers/audio`, `ui`, `pmr171`, `cat` and `src` both have, compiled with the radio's own lines but no LTO, so each function shows. The addresses of unnamed strings and tables are compared by section only. 126 files are the same; of 2,137 functions 2,070 are the same and 67 changed. By file:
- Source not changed, only settings row numbers 3 lower: `pmr171_acall_glue.c` (3), `pmr171_chan_glue.c` (`store_look`), `pmr171_menu_glue.c` (4). Only a table renumbered: `AudioDriver_GetTranslateFreq`, `Pmr171Wefax_Lpm`, `wefax_state_push`, `Pmr171Ft8_PanelEnded`, `clock_src`.
- FreeDV's buffers and filters out: `AudioFilter_SetTxHilbertFIR`, `AudioDriver_Init`, `TxProcessor_PrepareRun`, `mchfMain`.
- To read in the source, since the compiler laid them out anew: `TxProcessor_Run`, `AudioDriver_I2SCallback`, `RadioManagement_HandlePttOnOff`, `SwitchTxRx`, `Dial2TuneFrequency`, `IsTxAtZeroIF`, `LettingGo`, `TailStop`, `TailLinkGone`, `Pmr171TxRefuse_Tick`, `Pmr171Vox_Tick`, `radio` in `pmr171_oproto_glue.c`, `Pmr171Ft8_Tick`, `dec_rx_tick`. That these behave as before rests on the host tests and the review, not on this comparison.

## Flash and RAM (layout check)
| | Before | After |
|---|---|---|
| Flash, sectors 1-7 (bank 1) | 851,064 B used, 66,440 B free | 786,804 B used, 130,700 B free |
| Flash, sectors 8-11 | 395,619 B used, 128,668 B free | 347,807 B used, 176,476 B free |
| RAM, `.data` and `.bss` | 443,908 B | 432,608 B |
| Tables copied to the ITCM (`.romtab`) | 32,120 B | 25,360 B |

Before is the release image of master's code (built in #454's merge check; only documents changed up to 10426a874), after is fd67c4e20. The flash used falls by 112,072 B. The one memory block the modes share stays at 262,144 B.
The first build (f84015eda) failed at the link: the cut had taken out the file that held the noise reduction's buffers (`mmb`) and the copy of KISS FFT that FT8, FT4 and JS8 used. fd67c4e20 puts the buffers in `audio_nr.c` and links ft8_lib's own KISS FFT, the copy the host tests run. Both images then build with 0 errors.

## Tests
On f84015eda, with nothing uncommitted: `armsyn.sh` for the plain, receive-only and dev images, 200 files each, 0 with errors; `test_t9`, `modeset_glue`, `modekey_glue`, `uikeys`, `settings`, `pttend`, `txchain`, `pttover`, `vox_glue` and `uiapps` pass; the app's node tests 963 of 963.
On fe8ba76ec (the commits after it are documents only): panelsim 270 of 270 scenes, 0 warnings, its keyboard run 0 failed.
On 6d0002613: the 80 host tests in Done. The modem hosts were built, and an RTTY send read back right; the container run with PC programs was not done.

## Not done
- The firmware build and its flash and RAM figures; the full host suite (the merge-check queue); a radio.
- Other boards' project files (`.cproject`, `.project`, embitz) still list the removed sources.
- `tools/legacy-symbols.txt` keeps FreeDV's three names, as a guard. The FreeDV scenes in `tools/mockup-shot.js` are left: they draw the design page, `docs/screen-mockup.html`, which still has FreeDV.

## Next
1. The firmware build, by the coordinator's queue; fill in the flash and RAM table.
2. The TX review (xhigh), from the list above.
3. The merge check.
