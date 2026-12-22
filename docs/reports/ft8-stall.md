# ft8-stall: the long main-loop passes around FT8

19 Dec 2026, branch `ft8-stall` from master 4ba3bc82. Static trace only: no radio, no build, no code change. Source of the figures: Aram's #151 (`docs/reports/cpu-idle.md` on `feat-cpu-idle`, receive only, dummy load): the longest pass rose from 34 ms to 83 ms when FT8 opened, and to 153 ms between the last FT8 read and the first read after it closed. #151 doesn't say whether FT8 was opened from the MODE key (the FT8 screen too) or by an SWD write (the engine alone).

## Result
The cause isn't settled, so no code changed. The leading candidate for the 83 ms is the FT8 screen's first draw, which isn't split across passes. The engine's own open and close look small. The 153 ms close gap isn't traced to one call. The measurement plan below settles both.

## What runs at FT8 open (one pass)
| Part | Where | Time |
|---|---|---|
| Screen's first draw: `open_screen` then `draw()` then `draw_ft8()` | `pmr171_uimodes_glue.c` 517-536, from `Pmr171UiModes_Poll`, called at `pmr171_uikeys_glue.c:1062` | estimate 58 ms of fills plus text, see below |
| Engine open: `ft8_open` then `fx_open`: arena claim, clears of `struct fx`, 3840 floats (15 KB) and the hash table, a FIR of up to 49 taps (`sinf`/`cosf` each), and `kiss_fftr_alloc` for a 3840-point real FFT (twiddles for 1920 plus 960 points) | `pmr171_ft8_glue.c` 388, `firmware/ft8/fx_engine.c` 127-193 | not timed; no cycle estimate made for the libm calls |
| `fx_ring_init` | glue 397 | not timed |

The fill estimate: linked-off (`docs/reports/linked-off.md`, measured on the radio) timed the uncover's clear at 36 ms total for a 320-wide clear, at most 12 ms a band. If that clear covered all 240 rows, the LCD fills about 0.47 us a pixel (an estimate from that measurement). `draw()` fills the whole 320 x 240 screen (about 36 ms), then the strip 320 x 20 (3.0 ms), the bar 320 x 2 (0.3 ms), the send line 320 x 16 (2.4 ms) and 10 list rows of 216 x 16 (16.2 ms), all estimates; the text glyphs and `bar_draw` add more and aren't estimated. That is about 58 ms plus text, which fits the 83 ms, but the fit isn't proof.

## While FT8 runs (each pass)
`Pmr171Ft8_Tick`: up to `FT8_DRAIN` (2048) samples into `fx_feed` (a FIR per output sample when decimating, and a 3840-point real FFT plus 2 x bins `log10f` for each 960-sample subblock), then one decode slice: a search step of `FX_SEARCH_ROWS` rows, or `FT8_SLICE` (1) candidate's LDPC decode, host-timed at 1.4 ms at most (the glue's own note). Not timed on the radio, but the glue already keeps the longest decode slice in cycles (`slice_max`, sent as `slice_cycles` by `Pmr171Ft8_State`). The screen redraws only parts after that (`pmr171_uimodes_glue.c` 752-760): the strip when the seconds left change (a 320 x 20 fill, estimate 3 ms plus text), the bar when its width changes, and the whole list (`ft_load`, `ft_list`: 10 row fills, estimate 16 ms plus text) at 759-760.

## At FT8 close
`ft8_close` is constant time: silence for the send, `fx_close` (an arena release), flags. The screen close (`close_screen`) uses `Pmr171UiKeys_UncoverClear`, already split one part a pass by linked-off-2 and linked-off-3 (40-row bands, the frame, scale, refresh, frequency and spectrum parts each a pass). From the MODE key, the same press also runs `UiDriver_SetDemodMode` and the mode's frequency and decoder picks (`pmr171_modekey_glue.c` 205-215). Which of these makes the 153 ms is not known: no part of that gap was timed.

## Can the radio be keyed during these passes
- The MODE key is refused while keyed or tuning (`pmr171_modekey_glue.c:151`), so the key path can't open or close FT8 during TX. A PTT press that lands in a long pass is acted on in the next pass (`ui_driver.c` 8240-8244), so the key-up comes up to one pass late, before any RF.
- Other ways to change the mode: the link's `OP_FT8_CTL` (`pmr171_oproto_glue.c:1088`) and the apps setting (`pmr171_uiapps_glue.c:840`). Whether they refuse a change while keyed was not checked.
- Closing FT8 unkeys its own send in the same pass, as read: `ft8_close` sets the send's audio to silence at once, then `send_tick` sees no engine, calls `fx_run_stop(FXR_S_MODE)` (sets `unkey` if it was keying), and `fx_run_tick` returns `FXR_UNKEY`, which calls `RadioManagement_Request_TxOff`. JS8's send is ticked when closed too, for the same reason.
- The protections run in the main loop every 10 ms by `HAL_GetTick` (`ui_driver.c` 8256-8264; its comment says "on SysTick", but the code is in the loop). Not changed here (Aram's #152).

## Measurement plan (receive only, `run.py diag` from #151)
Read before and after each step: the longest pass (#151's cpu lines), and from `pmr171_linkdiag`: `max_pass_ms`, `max_uikeys_ms` (the longest `Pmr171UiKeys_Poll`, which calls the FT8 screen's poll), and the uncover words `uc_max_ms`, `uc_clear_ms`, `uc_frame_ms` (linked-off-3's list). Each step from a fresh restart, so the peaks start low.
1. Engine alone: set `pmr171_ft8_mode` to 1 by SWD, wait one 15 s slot, read. Then 0, read. If the longest pass stays near 34 ms, the engine's open and close aren't the cause.
2. Screen and engine: open FT8 from the MODE key, read. If the longest pass and `max_uikeys_ms` both read about 83 ms, the screen's first draw is the cause: split `draw()`'s full-screen fill and the list rows across passes, as the uncover does.
3. Running: leave FT8 on a band with signals for 5 minutes, read `slice_cycles` and the longest pass.
4. Close from the MODE key, read. If `uc_max_ms` or `max_uikeys_ms` holds the 153 ms, it's the uncover or the mode change inside the key poll; if neither does, the long pass is outside the key poll and needs a counter around `UiDriver_SetDemodMode` and the main loop's other calls.
5. Close by SWD alone (as step 1's second half) after step 2, to separate the engine close from the screen close.

## Kept clear of
#158 (`fix-ft8-midnight-cut`) changes `fx_engine.c` near master's lines 231-241 (the end of `spectro_step` and `subblock_done`) and 288-294 (`fx_cut`), `js8_modem.c` and the two tests; nothing here touches them.

## Checks
None run: no code changed. No radio.

## Radio run (ft8-stall-radio, 19 Dec 2026, receive only)
Our radio, #151's receive-only image (`fw-i40h7-pmr171-rx.elf` at d08dddc8), installed with `run.py flash-boot-test ELF --write` at 19:06 UTC (sectors 1-9, read back ok). That image links no FT8 send (`ft_send`, `Pmr171Ft8_Send`, `fx_run_start`: checked with `arm-none-eabi-nm`), so nothing could key. Audio: `ts.rx_gain[0].value` read 0 at every reading. The install's reset was the one restart. Before each step, the since-boot maxima were zeroed by an SWD RAM write: `pmr171_cpuload.pass_max` (word 17) and `pmr171_linkdiag` `max_uikeys_ms`, `max_pass_ms`, `uc_max_ms`. `uc_clear_ms` and `uc_frame_ms` hold the last uncover's values and were read after each step. The decode slice's maximum (`slice_max`, cycles at 400 MHz) wasn't zeroed and was read as it stood. Readings 5 s after each step unless noted.

| Step (UTC) | Longest pass | `max_uikeys_ms` | Uncover (`uc_max`/`clear`/`frame`, ms) | Slice max |
|---|---|---|---|---|
| Idle, FM 3.9 MHz, read back right after a zero (19:07) | 46.6 ms | 0 | - | - |
| 1 open: `pmr171_ft8_mode` 1 by SWD, FM 3.9 MHz, 16 s (19:07:54) | 46.7 ms | 1 | 0/0/0 | 0 |
| 1 close: back to 0 by SWD (19:08:05) | 45.6 ms | 1 | 0/0/0 | 0 |
| Band pick 80 m to 20 m, FM, no FT8 (19:08:29, 14.200 MHz) | 95.6 ms | 95 | 16/0/6 | 0 |
| 2: FT8 opened with MODE, the Modes list and MENU (19:08:58, USB 14.074 MHz) | 93.1 ms | 93 | 0/0/6 | 0 |
| 3: FT8 running 5 min on 20 m (19:09-19:14) | 55.8 ms | 55 | 0/0/6 | 8.51 ms |
| 4: FT8 closed with MODE, back to FM (19:14:31) | 205.3 ms | 205 | 17/40/5 | 8.51 ms |
| 5: reopened with MODE (20 s), then `pmr171_ft8_mode` 0 by SWD alone (19:15:24) | 59.6 ms | 10 | 10/36/5 | 8.50 ms |
| Put back: MODE to FM, BAND to 80 m (19:16:11) | 92.9 ms | 92 | 16/36/5 | - |

Which branch the readings take:
- Engine alone (step 1): no. Its open and close stay at the idle peak (about 46 ms on FM). `slice_max` read 0 after 16 s on FM, so whether any decode slice ran is not known.
- Open (step 2): inside the key poll (93 of 93 ms). That poll does both the mode change and the FT8 screen's first draw, so they aren't split. A band pick with no FT8 takes 95 ms in the same poll, so the mode or frequency change alone can account for it. The screen draw isn't shown to be the cause.
- Running (step 3): 55.8 ms passes, all inside the key poll. The longest decode slice is 8.5 ms, so the screen's redraws (the list, at most 55 ms) are the long part, not the engine.
- Close (step 4): 205 ms, all inside the key poll. The staged uncover's longest pass was 17 ms, so the mode change or the FT8 screen's close inside the key poll causes it, not the uncover. This is longer than #151's 153 ms.
- Engine close alone (step 5): 59.6 ms, outside the key poll (10 ms). An uncover ran (up to 10 ms a pass); the other 50 ms is outside both, and isn't traced.

What a fix should split, with counters first: inside `Pmr171UiKeys_Poll` on a mode or band pick, time `Pmr171ModeKey_Set` (with `UiDriver_SetDemodMode`), the frequency set and the FT8 screen's `open_screen`, `close_screen` and `draw()` separately; while FT8 runs, the list redraw (`ft_load`, `ft_list`). Then spread the long one across passes, as the uncover does. Not known: whether 20 m had decodable signals (the decode count wasn't read), and what makes FM idle passes about 46 ms when USB with FT8 shows 7 ms.

Left: #151's rx image, FM on 3.900 MHz, `pmr171_ft8_mode` 0 (FT8 closed), audio gain 0. The key log's last event was our MENU press. No TX, no send. Flash writes: the one install only. RAM writes: `pmr171_ft8_mode` and the four maxima above.

## Fix (ft8-stall-2, 19 Dec 2026, code b814cdff, no radio)
What can run while keyed, from a read of the code at c2785edd (fork paths under `drivers/pmr171/`):
| Path | Keyed before | Now |
|---|---|---|
| `Pmr171ModeKey_Set` (MODE key, Modes list, apps mode row, FT8 panel) | refused, `pmr171_modekey_glue.c:151` | as before |
| CAT mode and frequency | refused, `pmr171_cat_glue.c` `glue_set_mode`, `glue_set_freq` | as before |
| Link STATE_SET frequency and mode | refused, `pmr171_oproto_glue.c` `set_state` | as before |
| Link `OP_FT8_CTL` | ran: a new decoder opens the FT8 screen (93 ms measured from MODE, same draw) | refused with BUSY while keyed or tuning, but 0 (a stop) |
| Setting 523 (`ST_R_FT8`, apps and the link's SET_VALUE, `row_set`) | ran, a row with no TX flag | the same rule, "Not while transmitting" |
| FT8 screen reopened back from the apps or a list during a send | ran: `draw()` whole screen (93 ms from MODE, measured with the mode change) | waits for receive |
| FT8 list redraw on new decodes during a send | ran: all ten rows in one pass (55.8 ms pass measured while running) | a row a pass (one 216 x 16 fill plus text, estimate 2 ms) |
| FT8 list move by a key (SEL, sort) | all ten rows | staged while keyed or tuning, at once in receive |

Still runs keyed, not split here: a stop (link 0 or setting off) closes FT8 while keyed: `ft8_close`, then `close_screen`'s staged uncover (17 ms at most a pass, measured); step 5's 59.6 ms pass outside the key poll is in that path and isn't traced. Band picks by the BAND key while keyed: not checked whether the key line refuses them (`band_to` itself only skips the band memory in TX); the 95 ms band pick could be keyed exposure.

New `pmr171_linkdiag` words 48-54, each the longest since boot, kept by the HELLO clear: `mode_set_ms` (all of `Pmr171ModeKey_Set`), `demod_ms` (its `UiDriver_SetDemodMode`), `freq_set_ms` (its LO update and `Pmr171UiKeys_TuneBand`), `ft_open_ms`, `ft_close_ms`, `ft_draw_ms`, `ft_list_ms` (one list pass). `tools/swd/run.py` still reads 48 words (`LKD_WORDS`): the next radio run reads these by offset, or a later change adds them there with 48 kept as the older size.

Not changed: where or how the protections run (#152), #158's lines. No host test: the FT8 screen glue isn't built by a host test, only by panelsim, which wasn't run.

Checks on b814cdff: `tools/build-uhsdr.sh` firmware-pmr171 rc=0 (190 s, 36 warnings, 0 errors) and firmware-pmr171-rx rc=0 (113 s, 36 warnings, 0 errors), each with its checks passed. No host tests run (none build this code).

Next: the radio run, receive only, reads words 48-54 over steps 2, 4 and 5 and a band pick; then split the long one.
## ft8-stall-3: review-176's three changes, the band change while keyed (19 Dec 2026, code 8a6ab9b8)
- One test, `txr_keyed` (`firmware/txrefuse`, host-tested), through `Pmr171TxRefuse_Keyed`: TX switched (mic PTT, CAT, keyer, FT8's send, beacon), `ts.ptt_req`, CAT's, the link's and Bluetooth's PTT, VOX holding, tune. Used by FT8_CTL, JS8_CTL (new: `OPE_BUSY` keyed, a stop goes through), setting 523, the reopen, the list key, the mode-change block, the band refusal; `txr_mode_busy` and `txr_band_busy` hold the two rules. #165's voice keyer hold (`Pmr171Keyer_Holding`) is not on master: add it to `txr_keyed_t` when #165 merges.
- Mode-change block (`pmr171_uimodes_glue.c` 702): keyed, `close_screen()` (the staged uncover, as the main-home case already did) instead of `draw()`; the open at 706 draws the new screen at receive. `up = false` alone would leave the main view hidden (`open_screen` hides it).
- Counter: `pmr171_linkdiag.fx_switch_ms`, word 55 (byte 220), the decoder close and open in `Pmr171Ft8_Tick`; `tools/swd/run.py` still reads 48 words, unchanged. The ft8 glue's keys header include moved out of `#ifndef PMR171_RX_ONLY` so the RX-only build counts too.
- Band change keyed, found: `band_to` skips the band memory in TX (`pmr171_uikeys_glue.c` 259) and tunes through `RadioManagement_ChangeFrequency` (`radio_management.c` 962-1013): a move outside the TX policy or off the key-up's TX switch band unkeys; a move that would switch a filter relay or path bit is refused, the dial goes back, TX goes on; only a move inside the same filter goes on. So no relay switches under a carrier today, but a band pick keyed either unkeys or bounces.
- Behaviour change: keyed or tuning, a BAND list pick or typed frequency on another band (`RadioManagement_GetBand` differs from `ts.band`) is refused with "No band change while sending"; the dial and typed moves inside the band go on. The link's and CAT's frequency sets are unchanged.
- Panels and apps grid keyed: not changed. Their open costs were never measured (keyed or not), so whether they are long is not known; the next radio run should time them before a deferral is written.
- Conflicts: #5 changes `pmr171_ft8_glue.c` 490, 495 and 497; the counter's lines sit at 488 and 500, with unchanged lines between, and the include move (27-29) is clear of #5's 15-20 hunk; #5's uimodes hunks (51, 115, 293) are clear. #165 changes `other_holds` (ft8 glue 300-303), not touched here.
- Tests on 8a6ab9b8: test_txrefuse ok, test_send_glue 72/0 failed, test_send_glue_rx 7/0 (both given linkdiag stubs), test_setstate_glue ok, test_linkkeys_glue ok, test_txchain 0 failed, test_acall_glue 85/0. Panelsim got a `Pmr171TxRefuse_Keyed` stub; not run. Builds: firmware-pmr171 rc=0 138s warnings=36 errors=0; firmware-pmr171-rx rc=0 175s warnings=36 errors=0; script exit 0.
- Next: a radio run (receive and keyed by the owner's rules) reading words 48-55, timing the BAND panel and apps grid opens keyed.

## ft8-stall-4: Aram's review of #176 (19 Dec 2026, code 11b9917c, no radio)
1. `test_modeset_glue` builds and passes: the Makefile cuts `mk_set` out too, and the test stubs `HAL_GetTick`, `pmr171_linkdiag` and `Pmr171LinkDiag_Span`. 2. Panelsim: `stubs.c` gains `Pmr171LinkDiag_Max` and `_Span`; 130/130 scenes pass. 3. The typed frequency's and the band pick's refusal compares `RadioManagement_GetBand(o.hz)` with `RadioManagement_GetBand(df.tune_new)`, not `ts.band`.
4. New `test_refuse_glue` cuts each site out of the glue by name and runs it: the link's FT8_CTL and JS8_CTL, setting 523, `UK_A_SET_FREQ`, `UK_A_SET_BAND` and `kp_keyed_refuse`; each refuses while keyed and lets a stop through, and the band case has `ts.band` on 40 m with the dial on 20 m. With `ts.band` put back the test fails (line 105). Not built on the host: `apply`'s call of `kp_keyed_refuse`, and CAT's band set in `radio_management.c`.
5. The A/B hold is the separate job ab-copy-keyed. 6. CAT's PTT after a refused key-up: not changed here; Aram asks for #162 first, and merge order is the coordinator's. 7. Selected row first and 8. JS8's one-pass list: not done in this job; the pull request's description is left as it is (the brief).
Counters (radio-2's next): words 56-63 count the calls of words 48-55 (`Pmr171LinkDiag_Span`). `freq_set_ms` is now timed inside `band_to`, so the keys' band moves count too (Aram, group 20:05 UTC). Words 64-77, longest ms and calls each: the key poll's whole open and close, `draw_list`, `draw_panel(-1)` with `panel_load`, `Pmr171UiApps_Open`, `apply`'s `uncover()` and `Pmr171UiModes_Cover`; word 78 counts refusals. `run.py diag` reads 48 words (`LKD_WORDS`), so these need an `mdw` read; not changed.
Behaviour change: while keyed or tuning, the BAND and Modes lists, a panel and the apps grid don't open, and a list or panel doesn't close, with "Not while sending" (the staged split of their draw isn't done). A pick from the BAND list closes it, so it's refused while keyed too. Not covered: the apps grid's own close inside `Pmr171UiApps_Key`.
Tests on 11b9917c: test_modeset_glue, test_refuse_glue, test_txrefuse, test_modekey_glue, test_uikeys pass; panelsim 130/130; both firmware targets built through tools/build-uhsdr.sh (firmware-pmr171 and firmware-pmr171-rx, exit 0). Next: a radio run reading words 56-78; the staged draw for list and panel opens; points 7 and 8.

## ft8-stall-5 (19 Dec 2026): Aram's points 7 and 8, test_send_glue, lists and panels while keyed

- `test_send_glue` links again: a `Pmr171LinkDiag_Span` stub (44eddda5). Before: link error, no stub. All 151 host test binaries build (`make -k`, exit 0, on 44eddda5).
- Lists, panels and the apps grid open and close while keyed again, as on master: `kp_keyed_refuse` and its call taken out (44eddda5), as Aram asked. The open and close timers stay; `kp_refused` (linkdiag offset 78) is no longer counted but kept so the later offsets hold. Its four checks in `test_refuse_glue` went with the function; the decoder and band refusals and their checks stay.
- Point 7: staged redraws draw the selected row first (`um_stage_row` in `firmware/uimodes`, tested in `test_uimodes`: each row once, the selected first, the rest top down), so the row ENC answers is on screen after the first pass, not up to ten (44eddda5).
- Point 8: JS8's list is staged as FT8's while keyed: new decodes and a knob move draw a row a pass (selected first), then the side column on the pass after (`Pmr171Js8Ui_Step`, called from `Pmr171UiModes_Poll`). In receive it draws at once as before. A forward declaration fixed panelsim's build (e815656e).
- Tests on 44eddda5: test_send_glue 72/0 failed, test_send_glue_rx 7/0, test_refuse_glue all passed, test_uimodes 533/0, test_uimodes_rxonly 533/0. Panelsim on e815656e: `panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from the doc, 130/130 scenes pass`.
- Merge line (carry-tx-e, 22 Dec 2026, batch terms, merge commits): base 3155ab50 (4fb2c159: Makefile `test:` line and `test_modeset_glue` rule kept from both, `int mk_set` added to the base's list; uikeys glue: the base's `band_modes` kept, this PR's untimed `band_to` stays `band_go`), then the approved heads of #169 d506f17f, #264 dbee61a9, #73 db85d7dc, #260 3e5d3c11, #214 6b2521f6 (Makefile `test:` line only). Then #25's carried head 9e094acd (49ef661a, Makefile: the STRG_T and RFG_T lines both kept), so #176 holds #25 and goes after it. On 49ef661a: test_uikeys, test_refuse_glue, test_oproto, test_streams_glue as below. No new refusal codes: the keyed refusals answer ERROR 7 (`OPE_BUSY`) on the link and a screen message on the radio. On b57fcfb3: test_uikeys 11161/0 failed, test_txrefuse ok, test_modeset_glue ok, test_oproto 0 failed, test_refuse_glue all passed.

Next: ran out of the call budget before these. (1) Both firmware targets through `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, not run. (2) The pull request description (point 8's second half): add the JS8 and band refusals and that lists and panels are not refused while keyed, with `gh pr edit 176 --body-file`, keeping the template's sections; not done. (3) If panelsim above is not all passing, that first.
