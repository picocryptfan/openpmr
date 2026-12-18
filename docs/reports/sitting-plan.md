# sitting-plan: one ordered list for the owner's next radio sitting (16 Dec 2026)
Brief `sitting-plan`. Read only; no build, radio or SWD. Sources: tx-plan §2 (rows 1-21), tuner-plan §2 (rows 1-8, on `origin/tuner-plan`), power-watts §5, stable-plan §2 Testing, STATUS Waiting on me, `docs/device-runs.md`, and the radio parts of PR reports #25, #26, #27, #30, #34-#38, #41, #48, #50, #53, #61, #64, #66-#74 on their branches. Not read for it: pa-safety §3, PR #67/#69/#73's case lists beyond what is quoted.
## Rules on every key-up row
Each key-up needs the owner there and their OK. The coordinator may key at the lowest power only after telling the owner. No dummy load: their antenna, HF through the ATU. Ham bands only; nothing is tested outside them. 40 m, 7.165 MHz FM, 3 s unless the row says otherwise. Lowest step first within an image. After each key-up `run.py diag`, its output saved per row.
## Runner
- Master has `tools/swd/run.py diag`, `tuner-relays` (only with #26) and the read rows in `docs/device-runs.md`. `run.py tx-row N ELF --antenna TEXT` (one call per tx-plan row 1-19, refuses 20-21, never writes) is in #34, with #70's fixes: not on master. Then `--owner-watts W --row-file FILE` adds the owner's meter. Before an image: `run.py tx-row 1 ELF --dry-run` (about 2 min). Rows above step 1 refuse until a step-1 key-up on the same antenna and band read SWR at most 2.0 (#70). Time per row: not known unless given.
- Row 2-4 are the SWR check for all later rows, so they come before row 5 even though STATUS lists the meter rows first.
## Image A: what is on the radio now (the tx-meter image; its ELF: not known)
Whether the watt-limit and CW-pitch settings that rows 10 and 14-15 need are in it: not known; a row that isn't says so and moves to image C.
A1 tx-plan 1, no key-up: SWD read of `pmr171_eepromcal_result` and ids 440-455 (trims imported or x1). `tx-row 1`.
A2 tx-plan 2, step 1: keyed read at 1000 kHz (`run.py --swd-khz 1000`) with the link's `sub[]` and the CDC send state. Owner keys when told.
A3 tx-plan 3, step 1, USB by CAT: one keyed read (tuner latch timing, PTT source bits).
A4 tx-plan 4, step 1, CW by the mic: one keyed read.
A5 tx-plan 18, step 1, PTT held: TX timer at 40 s unkeys and doesn't key again. Row hold 44 s.
A6 tx-plan 5, step 5: exp 2 reads 0x1848 after the unkey; 60 s of waterfall with no dots; the owner's watts and `peak forward`.
A7 tx-plan 11, CW 7.030 MHz, straight key down, step 5, exp 0 bit 3 as the stock leaves it.
A8 tx-plan 6, step 10: the owner's watts and `peak forward`. A9 tx-plan 7, step 15: the same.
A10 tx-plan 8, step 25: the same. Then no key-up: if the four ratios (rows 5-8) agree within 10 %, set Power meter scale to their mean x 100, to the nearest 10. Not before `meter-users` (#30) decides which readers take it: the FM loop from 28 MHz must not (tx-plan §3 A).
A11 tx-plan 9, step 25 again: ours within 10 % of the owner's meter.
A12 tx-plan 10, watt limit on, HF 10 W, step 25: it unkeys and `diag` shows the watt limit acted. Needs A10's scale saved first. Step 25 FM on 80, 60, 40 and 17 m (22-27 W) trips at the 21 W default once the meter reads real watts (STATUS).
A13 tx-plan 12, CW step 25: watts; a second receiver notes where the carrier lands (7.030 MHz or two pitches away).
A14 tx-plan 13, CW step 25, exp 0 bit 3 cleared: how to clear it without SWD writes waits on `cw-drive-2` (tx-plan §3 C). State: not known.
A15 tx-plan 14, CW step 25, pitch 400 Hz. A16 tx-plan 15, pitch 1500 Hz.
A17 tx-plan 16, TUNE at step 25 (CW's generator): watts against A13.
A18 tx-plan 17, USB by the mic, step 25, a whistle, the owner's meter.
A19 tx-plan 19, SWR trip on a known mismatch: only if the owner allows it, and how to make one without a dummy load is their call. Optional: CAT 0x0C power off (STATUS item 6).
A20 The step sitting and supply calibration (power-watts §5 job 6, pa-safety §3 A), one runner call per band: needed before C7. State: not known; its rows are not read here.
## Image B: the tuner relay test image (#26, `firmware-pmr171-tunerrelays`; refuses every key-up)
Install `build/uhsdr/fw-i40h7-pmr171-tunerrelays.bin` after A (stock backup's `restore-all --write` undoes it). Receive only; listen for clicks. Tuner-plan row 2.
B1 Power on: about 0.4 s of clicks after the start-up's own (20 relays); `run.py tuner-relays ELF --label start`.
B2 Short TUNE (tuner on): clicks only if the band has a stored match; `--label on`.
B3 Short TUNE again (off): clicks from all 20 relays; `--label off`.
B4 Long TUNE, band with no stored match: "Tune held off: relays untested", no carrier; `--label off`.
Stop at once on a tune that starts, any key-up, a click that doesn't stop, or `tuner-relays` exit 3 with a coil held.
## Image C: master plus the merged TX PRs
Merge first (STATUS order): #64 flash-room-3 (blocks the TX merges), #48, #36, #30, #50, #53, #38, #34, #61, #66 (holds #53 and #50), #67, #71, #70. Whether it is one build: not known.
Receive only first:
C1 #64: walk the screens, the settings app and CAT once; note slower drawing.
C2 #53: link: Power table band 3, point 1, Point step 10, Point watts 123 reads "12.3 W"; power cycle, same; band 12 refuses a set.
C3 #72 part 3, rows 1-5: RTTY label RT-U and decode, LSB pick keeps the Mode row; PSK31 on 14.070; CW-U near 7.030; NavTex 518 kHz; leave RTTY and return.
C4 sideband-free rows 1-2: FT8 14.074 USB, pick LSB, tune 14.077 same text; back to USB.
C5 STATUS receive rows owed, state not known (which image holds each): bandpath-fix rows 1-4, CW row, review rows 6-7; ft8-text; ft2-radio (decode time over 20 cycles); mode-row-push (two links); screen-diffs; vhf-ui (FM on 2 m and 70 cm, the 1 Hz digit); merge 32's step, BW, PA panel, AF, notices; dimming.
Key-ups, lowest power first (each with the owner's OK):
C6 #48 pa-temp-limit: set the limit under the PA's reading; key-up refused with HIGH_TEMP (no TX happens, the owner is there as for any key-up); then a key-up the owner allows.
C7 #36 fm-10m row 1, 29.600 MHz FM, step 1, PTT 2 s: the owner's watts and `diag`'s peak forward.
C8 #66 row 2, no key-up: type the 40 m slot's points from A20 (Power table band/point, Point step, Point watts).
C9 #66 row 3, 40 m FM, Power in watts 5 W: pass 4.5-5.5 W. C10 row 4: 10 W (pass 9-11) and 20 W (pass 18-22).
C11 #61 row 10 (= tx-plan 10 on the new Watt protection): 10 W, step 25: unkeys within 25 results with the message.
C12 #66 row 5: 20 W FM on each band with a table, within 10 %; a band whose top is under 20 W gives its top; on 80 m the cap holds. C13 row 6: a band with no table, 20 W set gives the step's power.
C14 #50 cap-80m rows 2-5: 80 m TUNE or LSB tone from a low step to 25 (stop above 20 W); FM step 25 (about 14 W); CW step 25 (about 12 W); 40 m step 25 as before.
C15 link-keyed (#25) = tx-plan 2 again: read `sub[]` and CDC pointers keyed. #71: the supply line in `run.py diag` after any C key-up.
No row in #67 or #74's report names a key-up of its own beyond these (#67: not measured on a radio).
## Image D: test.11 (the public release): one row
D1 fm-10m row 2: 29.600 MHz FM, step 1, same readings as C7. Settles whether test.11 climbed.
## Image E: protect-forced (#73, test-only, can't key)
E1 The press that forces PA 71 C, supply 5.50 V and 18.01 V and an unset model: each refusal shows on a press that never switches to TX. Cases and count: not known here. The owner says whether they need to be there.
## Image F: the tuner enabled (not built: needs `TUN_RELAYS_ON` on after B passes; may be one image with C: not known)
Needs #26, #27, #38, #35, #41, #74, #68, #69, #25 merged. Receive first, then key-ups at the lowest step.
F1 #35 rows 1-2: web app, take control, Antenna tuner shows the T and "Tuner on"; switch on and off from the app, the radio follows. F2 #35 row 3: one tune started with TUNE held; app shows Tuning then the end.
F3 tuner-plan 6 (no carrier): band change away and back, short TUNE off and on: the match returns with no carrier.
F4 tuner-plan 5, 40 m long TUNE at the lowest step: our SWR, the owner's meter, clicks, time, the T, the end text. F5 #27: one tune from each of USB, LSB, CW, FM, AM, DIGI: carrier is CW, mode, side, filter, dial come back; power off mid-tune.
F6 tuner-plan 6 key-up: 3 s at the lowest step shows about the stored SWR. F7 tuner-plan 7: power off and on, then F6's key-up again. F8 tuner-plan 8: F4-F6 on 20 m, then 80 m.
F9 #38 row 2: both searches (stock, long) on a few bands, readings compared. F10 #74: an SWR sweep from USB, then LSB; mode, side, filter, dial come back; PTT during and after keys nothing. #68: the meter's real result rate and readings per step, read during F4.
## Image G: the stock backup (last: our protections are off)
Stock key-ups run at the band's full drive, so each needs the owner's own OK.
G1 tuner-plan 1, no key-up: SWD reads of the exp 5 and 6 caches and `ts+0x143` after start-up and after short TUNE on and off.
G2 tx-plan 21: 2 m FM, V/UHF antenna, its settings 1 and 2, DAC1 and drive values read keyed, a 0.3 W stop (drive-gate.md §4).
G3 tx-plan 20: FM and CW at full power, 3 s each, the owner's meter; one key-up on 20 m with the band index read (tx-cal-3).
G4 tuner-plan 4: one long TUNE on 40 m with SWD reads of exp 5/6 and `ts+0x143` during and after; watts, length, clicks, the T. Its own OK.
G5 #41/#74: a photo of the stock's screen during a tune settles the T's keyed colour (the owner's call).
Then `restore-all --write` to put ours back, and `verify-protected`.
## Needs equipment we don't have: requests to the co-maintainer (SimpleX group)
1. Whether the co-maintainer has a meter or supply that shows current above 5 A: one reading at step 25 on 80 m and 40 m lifts the 20 W hold (power-watts §4). Their 3 A supply can't key the radio; whether they have another: not known.
2. A known mismatch or dummy load for tx-plan 19 (SWR trip), and a repeat of their stock RAM forward/SWR reading (0.01/1.0 keyed, STATUS) with it: whether they have them for that: not known. We have no dummy load and never will.
## Not in this sitting
Heat run (pa-safety §3 B, after #71), V/UHF TX in 1.0, the candidate's must-pass set (test-record Groups A-C), PA photos (the owner, STATUS rows 49 and 52).
## Counts
Rows: A 20, B 4, C 15, D 1, E 1, F 10, G 5 = 56 lettered rows; 7 images (A on the radio now, so 6 installs, plus the restore after G). Installs saved if F is one build with C: 1.
