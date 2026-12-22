# keyer-ui: the KEYER app, a 5 s minimum loop gap, clip room

Branch `keyer-ui`, from `audio-rec` fc2b8172 (#171). Brief: keyer-ui (the owner's answers of 19 and 20 Dec 2026). Draft pull request against `audio-rec`.

## Done
- b6aaa0cc. Gap: `KEYER_LOOP_GAP_MS_MIN` is now 5000u (`firmware/keyer/keyer.h`). With only that change, `test_keyer` failed 3 checks (a refusal mid-loop, the TX timer in the gap: both timed on a 1 s or 2 s gap) and `test_keyer_glue` failed 4 (loops timed on a 2 s gap). Those tests now use `KEYER_LOOP_GAP_MS_MIN` and wait 3 s longer per gap.
- b6aaa0cc. `firmware/keyerapp/`: the app's logic, portable. It maps the keys. `ka_step` makes any key stop a send, a loop, a play or a recording. It refuses SEND and LOOP on a received clip ("Received audio: listen only") and every action on an empty slot. The loop rows are sends 1-99 and the gap 5-120 s in 5 s steps. It builds the screen rows and the last stop's reason. Test: `test_keyerapp` (new).
- b6aaa0cc. The launcher: KEYER (code KYR) is the 15th app, with `UA_V_KEYER`, `UA_K_KEYER`, `UA_A_KEYER` and its key bar. In `test_uiapps`: the name tables, page 2 now holding apps 13-15, and KEYER's keys. The first run also caught an out-of-bounds write: the 15th app's use count went past `ua_app_use`. `use_put` now skips it.
- b6aaa0cc. The keyer glue:
  - Each slot records its source (`Pmr171Keyer_Src`).
  - `Pmr171Keyer_Send` refuses a slot recorded from received audio with `PMR171_KEYER_ELISTEN`. The glue checks this as well as the app.
  - PLAY to the speaker: `Pmr171Keyer_Play`, `_PlayStop`, `_Playing` and `_SpkAudio`. It is a second keyer over the same clips, and its key-up never keys. TX, a send or a recording ends it. Neither a send nor a recording can start while it plays.
  - New calls: `Pmr171Keyer_LoopSet`, `_Ms` and `_Sends`.
- b6aaa0cc. `audio_driver.c`: after the recorder's tap, `Pmr171Keyer_SpkAudio` writes the clip to `a_buffer[1]` while PLAY runs, and the output is unmuted.
- b6aaa0cc. `pmr171_uiapps_glue.c`: the KEYER screen has 7 rows: slots 1-4 with length and source, LOOP SENDS, LOOP GAP, and STATUS or LAST STOP. It shows the refusal and stop texts and redraws twice a second. Leaving the screen ends a play or a recording.
- b6aaa0cc and 9328a0bf. Aram's note on `moved()`: in RX the dial may still read the TX frequency (split) after TX drops. That reading no longer ends a loop while the unkey runs, or for up to `PMR171_KEYER_SETTLE_MS` after TX ends. 500 ms is my choice, not a measurement. Test: 5 new checks in `test_keyer_glue`.
- 9328a0bf. Panelsim: the scene `keyer`, with stubs (slot 1 received, slot 3 from elsewhere, a loop done), `keyerapp` in `mainbuild.py`, and its label and value areas. Not run: see Next.

## A test changed by the owner's rule
- In `test_keyer_glue.c`, "after the stop the clip sends" sent a clip recorded from received audio. Under the owner's answer (received audio is never sent), that send is now refused. The check expects `PMR171_KEYER_ELISTEN` with no key-up. It then plays the clip to the speaker (it must not be silent), checks that no send is allowed while it plays, and sends a filled clip instead. The coordinator should review this change.

## Defaults I chose
- The gap changes 5 s per LEFT/RIGHT step. The loop settings live in RAM only (no store id) and go back to keyer.h's defaults after a restart.
- KEYER's use count: store id 991 since keyer-ui-2 (below).
- Keys: the knob or UP/DOWN picks a row; LEFT/RIGHT sets the loop rows; 1 REC, 2 PLAY, 3 SEND, 4 LOOP; the knob press is PLAY; MENU held goes back.
- In the receive-only image the app is listed, but the glue stubs refuse REC and PLAY ("Not in this build").

## RAM (item 1): not finished
- Linker script `arm-gcc-link_h7_pmr171.ld`: `ram` is AXI SRAM, 512 KB at 0x24000000, holding .data, .bss and the stack (`_estack` at its top). `sram1` is 32 KB at 0x30000000. `fxarena` is 256 KB at 0x30008000, held by the mode arena alone. DTCM and SRAM4 are not declared in the script.
- The clip area is `clips[PMR171_KEYER_BYTES]`, 16000 B in .bss (in `ram`): 4 s in all at 4000 B/s, shared by the 4 slots. Unchanged.
- How much of `ram` is free is not known: it needs `arm-none-eabi-size` and the map of a build of this branch. A merge check (`merge-keep`, started 02:54 UTC) ran through this whole job, so no build was started.

## Tests (on 9328a0bf, host only)
- test_keyerapp ok, test_uiapps 67792 checks 0 failed, test_keyer 113 checks 0 failed, test_keyer_glue 230 checks 0 failed.
- Not run: the firmware builds (firmware-pmr171, firmware-pmr171-rx) and panelsim. Both are owed.

## Not done or not known
- Stereo: PLAY writes only `a_buffer[1]`. Whether the speaker path reads `a_buffer[0]` in stereo has not been checked.
- The recording's length on screen is counted with the main loop's clock from its start, not read from the clip.
- No radio steps were run (the brief says no radio).

## keyer-ui-3: the clip area in DTCM, 20 Dec 2026
- Commit a9e58ecd. `arm-gcc-link_h7_pmr171.ld`: region `keyerclip`, 0x20001000 to 0x2001efff (0x1E000 B), and a NOLOAD section `.keyerclip` (`_skeyerclip`, `_ekeyerclip`) holding only `clips` (`KEYER_CLIPS` in `pmr171_keyer_glue.c`, ARM builds only; the host tests keep a plain array).
- Margins: below it, the heartbeat's 11 words at 0x20000000 and the update handoff block (`FW_HANDOFF_SPACE`, 4 KB), so 4052 B clear above the heartbeat; above it, 3840 B clear below the fault words at 0x2001ff00.
- `PMR171_KEYER_BYTES` 16000 to 122880, the whole region: 30.72 s at 4000 B/s (4-bit ADPCM, 8 kHz), shared by the 4 slots (was 4 s).
- Zeroing (my choice, not at reset): the start-up code neither loads nor clears a NOLOAD section, and `startup_stm32h743xx.S` also serves UHSDR's other H7 linker scripts, which lack the symbols. `Pmr171Keyer_Init` clears the area with volatile word writes; every entry point calls it first (`if (!inited)`) or returns without touching them, so no read or byte write reaches it before (`pmr171_fault.c`: DTCM holds no valid ECC after a power-on).
- The update writer (`fwprog.ld`, DTCM from 0x20001000) overwrites the clips during an update; the update restarts the radio, so they are lost as at power-off.
- The boot test's script includes this one: `.keyerclip` is empty there and does not overlap `.pmr171_heartbeat`.

- The test finding (a recording sized to the old area) was fixed in fd0fde55; the builds and panelsim are in the coordinator's section below.

### Radio steps (not run: no radio in this job)
1. Power on, open KEYER at once: no fault, empty slots.
2. Record about 30 s across the slots, play each back.
3. `tools/swd/run.py heartbeat`: the words at 0x20000000 and 0x2001ff00 read as before.

## keyer-ui-2 (#190 review fixes), 19 Dec 2026
- Aram's review: leaving KEYER by a link key left a loop running. `ka_leave` now calls `ka_stop_all()` (send, loop, play, recording). Test: `test_keyer_glue` cuts `ka_stop_all` and `ka_leave` out of `pmr171_uiapps_glue.c` (Makefile, awk) and leaves the app while a 99-send loop runs, in its gap and mid-clip. Before the fix: 4 checks failed (the loop went on to 20 and 21 key-ups); after: 240 checks, 0 failed. Commit 6367dac3.
- CHANGELOG line: leaving KEYER stops a send or loop; SEND and LOOP refuse while every clip is received audio.
- Store id: `EEPROM_PMR171_APP_USE_7` 991 (KEYER is app 14, word 7), `EEPROM_FIRST_UNUSED` 992. 964-990 are claimed by open branches (relays-on 879 and 964-987, fx25-diag and fx25-tx up to 990; the highest `EEPROM_FIRST_UNUSED` on any remote branch is 991). 879 is free on master but relays-on takes it. `UA_USE_WORDS` 8; test_uiapps checks KEYER counts and sorts (not run before the change). hidden-settings.md lists it. Commit 6367dac3.
- Tests on 6367dac3, host only: test_keyer_glue 240/0 failed, test_uiapps 67793/0, test_keyer 113/0, test_keyerapp ok, test_settings 6433141/0, test_menuwalk ok.
- Not done (call budget): item 2, the builds and the clip area's growth; item 4, panelsim with the `keyer` scene (owed).
- Clip area facts for item 2 (coordinator, space study on master dfd90147): AXI `ram` has 162,716 B free above .bss, shared by stack and heap, peak stack depth not known. DTCM (0x20000000, 128 KB) is not linked, only 3 fault/heartbeat words by address (`pmr171_fault.c`, `pmr171_fault.h`). The clips are read and written only by the CPU through `struct keyer` (`keyer_init(&K/&P, ..., clips, sizeof clips)`, `pmr171_keyer_glue.c` lines 99, 181, 403): no DMA, so DTCM suits them. Not measured on this branch's build.
- Next: build firmware-pmr171 and -rx with `tools/build-uhsdr.sh` on this branch; move `clips` to DTCM above the fault words with a margin (a fixed address as `pmr171_fault.c` does, or a NOLOAD section in `arm-gcc-link_h7_pmr171.ld`), size `PMR171_KEYER_BYTES` for 4 slots, rebuild both, check `flash guard: ... 0 failed`; then panelsim `keyer` when no merge check runs.

## Coordinator build, 20 Dec 2026 20:22 UTC (fd0fde55)
- Both images rc 0, no keyerclip overflow, flash guard 59/0; `.keyerclip` 0x20001000 size 0x1e000 (0 in -rx); panelsim 131/131 incl. `keyer`; test_keyer 113/0, test_keyerapp ok, test_keyer_glue 240/0.

## keyer-ui-4 (Aram's review of 0ff1cd55), 20 Dec 2026
- a1388ef6: origin/master merged in (157 commits), one conflict, the `firmware/Makefile` test line: both sides kept (`$(CATPG_T)` and `build/test_keyerapp`). `EEPROM_FIRST_UNUSED` stays 992 (master has 964).
- 6c36643c, item 1: `Pmr171UiApps_Key` runs `ka_leave()` after `mu_leave()`, so a visit shorter than one 250 ms poll still ends a loop, a play or a recording. Item 3: new `keyer_gap_hold` (keyer core) restarts the gap while the glue is in `G_OFF` (unkey asked, TX not yet off), so the gap counts from TX off.
- Tests in `test_keyer_glue`: the Makefile cuts `Pmr171UiApps_Key` to `build/keyer_key_src.txt` and the test checks it calls `ka_leave();` after `ua_press(` (a source check: no host test builds `Pmr171UiApps_Key`); a short-visit sequence of `ka_leave` calls; a loop with TX going off 600 ms after the unkey gets 5000 to 5030 ms of receive before its next key-up. Run against the glue sources of a1388ef6: 249 checks, 2 failed (4400 ms of receive; no `ka_leave` in the key path). The short-visit sequence passes there too, since it drives `ka_leave` directly.
- fed0c135, item 2: PLAY copies `a_buffer[1]` to `a_buffer[0]` (`audio_driver.c`), so both channels carry the clip in stereo receive. No host test reaches `audio_driver.c`.
- 92b49d87, item 4: the `use_put` comment; the pull request's test and build lines updated.
- The loop whose link drops is unchanged (the owner's question).
- Tests on 92b49d87, host only: test_keyer 113/0, test_keyerapp ok, test_keyer_glue 249/0, test_uiapps 67793/0. No constant changed. Firmware builds and panelsim not run here: owed on this head (coordinator).
