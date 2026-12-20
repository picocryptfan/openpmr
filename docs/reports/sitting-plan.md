# sitting-plan: one ordered list for the owner's radio sitting of 21 Dec 2026 (about 00:30 UTC)

Brief `sitting-plan-2`. Docs only: no build, radio or SWD. The 16 Dec list: this file at 714afcda. Sources: hf-tx-plan (#189, `origin/hf-tx-plan` 265bf991: B0-B11, stop rules), hf-rows-hz (#197, approved, 75c42f11: the runner, `--hz`), tune-power (#133, c6b2d957), meter-fit (#198, f55b9f0e), and `tools/swd/hfrows.py` and `txrows.py` on 75c42f11. Ham bands only. Every key-up needs the owner there and their OK; the coordinator keys alone only at step 1, after telling the owner. No dummy load: the owner's antenna, HF through the tuner.

## 1. The owner's questions, at the start (each changes rows; with no answer, the stricter choice holds)
- Does your meter hold peaks, or average them?
- 60 m and 30 m in CW only?
- Any clear in-band frequency after listening (`--hz`), or the runner's defaults?
- The 25 W peak stop read on your meter only?
- Under 7 % more watts on two steps ends a ladder as "top reached", not as a fault?
- One fixed rest to 45 °C PA at a band's start and after a PA stop?
- The peak you type for the 25 W rule: the highest the needle showed?
- The PA rise rule (twice the step before's rise): allow 1 °C?
- `--key-by owner` typed to clear a stop or correct a reading?
- Which meter curve: #198 (Aram's bench fit) or #107 (the 16 Dec fit)?
- FM rows 10 kHz inside the band edges and in the phone part of the band plan?
- Raise the low-supply refusal from 5.50 V?
Until the FM question is answered, FM rows run at the runner's default frequencies only (`hfrows.HZ`).

## 2. The image
One image, `sitting-21dec` (81b4d3d2: master + #133 + #198, pushed), built by the coordinator 20 Dec 14:19 UTC: build ok, text 1,074,231; test_meters, test_cat, test_txprotect, test_settings, test_fmapp, test_tuner, test_tune_glue, test_oproto pass; `pmr171_meter_curve_live` and `pmr171_txlast` in the image. `M=~/Work/pmr171-wt/sitting-21dec/build/uhsdr/fw-i40h7-pmr171.elf`. With the tuner off (its start state, `pmr171_tuner_glue.c:48`) every relay goes to bypass: on the first tick after start, when it is switched off and at every band change (`pmr171_tuner_glue.c:474-479`; Aram's review on #199, 20 Dec 15:00 UTC, agrees). So the HF rows run with the tuner off, through the owner's tuner, and the tuner rows switch it on. Aram reviewed and built 81b4d3d2: fine for the sitting; #133's merge of master kept every protection.
The runner: `~/Work/pmr171-wt/runner-21dec/tools/swd` (branch `runner-21dec`: #197's runner with #198's curve reading, and Aram's points 1-3 on #199).
Before installing: copy the OpenPMR settings and channels, sectors 10-13 (0x08140000, 0x80000 bytes), with a read-only openocd `dump_image`, twice, and compare (`save-store` reads only sector 14, the stock store; Aram, 20 Dec). Done 20 Dec 16:4x UTC, after the install (so it holds the image S state): `~/Work/pmr171-re/swd/store-20261220T160935Z/s10-13-a.bin`, both reads identical. An older image won't read this one's settings record (989 entries) and starts with every default. Install with `python3 run.py flash-boot-test "$M" --write` (never sectors 0, 14, 15 or the serial EEPROM). Check after the install, from `tools/swd`: `python3 run.py verify-protected --backup BACKUP` (sectors untouched), `python3 run.py diag "$M"` about 5 s after start (magic ok), then the B0 dry runs (section 3). Undo: install the previous image with `flash-boot-test` (sectors 1-9 only). Not `restore-store` or `restore-all`: they write the stock backup over sectors 10-13. The radio's own watts count only once the owner's meter confirms them (Aram, 20 Dec).

## 3. The coordinator's own checks before the sitting (image S; receive, then step 1 after telling the owner)
All from `~/Work/pmr171-wt/runner-21dec/tools/swd`; `M` the image's ELF, `ANT="owner's antenna via tuner"`.
1. `python3 run.py tx-row 1 "$M" --dry-run`: exit 0, every field found (pa_c, pa_ok, tick included; about 100 s).
2. `python3 run.py tx-row hf BAND cw "$M" --dry-run` for 160m, 80m, 40m, 20m, 17m, 15m, 12m, 60m, 30m, 10m, and `fm` for 160m-12m: exit 0 each; 60m and 30m FM refuse ("CW rows only"), 10m FM refuses before 10 m CW's step 1 (as on 12f4363d).
3. Per band at its test frequency, `python3 run.py diag "$M"`: band index (14.2 MHz: 3 or 5), TX filter and low-pass bits (exp 3, exp 7) recorded (#189 U11, U12).
4. `pmr171_txcal_check.hf_pf` and the step-1 factor: `python3 run.py symbol "$M" --sym pmr171_txcal_check` (reads from the struct's start, the default words; `--offset` and `--words` narrow it; hf_pf's offset not checked).
5. `python3 run.py tx-row 1 "$M" --antenna "$ANT"` (receive, no key-up): the trims import's result and settings 440-455.
6. 40 m step 1, coordinator alone (not run: on 20 Dec 16:36 UTC the runner refused before any key-up, "power step 25, the row needs step 1: set it first"; the image kept the saved step 25 and the runner sets no step, so the owner sets step 1 by hand at the start and this row opens the sitting): `python3 run.py tx-row hf 40m cw "$M" --key-by coordinator --owner-ok --antenna "$ANT"`, then `python3 run.py tx-row 2 "$M" --key-by coordinator --owner-ok --antenna "$ANT"` (FM, 7.165 MHz). Pass: one key-up recorded, no trip flag or stop line, PA read live and at 45 °C or less before, raw reflected unkeyed before and steady both in the record (U4), and the owner's meter at 1 W or less once read (`--owner-watts W --owner-swr S --volts-before V --volts-keyed V`; over 1 W stops the band).

## 4. Rows in order, with the owner (image S; commands from `~/Work/pmr171-wt/runner-21dec/tools/swd`)
After each key-up: the owner's readings on the same command with `--owner-watts W --owner-swr S --volts-before V --volts-keyed V` (HF rows) or `--owner-watts W --row-file FILE` (numbered rows). Owner-keyed rows: `--key-by owner --owner-watching`. The supply voltage goes with every row (Aram on #199): `--volts-before` and `--volts-keyed` on HF rows, `--note "supply V"` on numbered rows.
Stop rules on every HF row (`hfrows.py`, from #189 §3): any trip flag; the owner's meter at 21 W; a peak past 25 W; PA 60 °C or more, unknown, or a rise twice the step before's; SWR up 0.3 on step 1's or over 2.0 on the owner's meter; keyed volts under 9 V or 1 V under step 1's; under 7 % more watts on two steps in a row; any smell, sound or word from the owner. A stop ends the band in that mode for this image. A PA stop holds every band until the PA reads 45 °C or less.
Meter rows (40 m FM 7.165 MHz, they set the scale): `python3 run.py tx-row N "$M" --antenna "$ANT"` for N = 5, 6, 7 (steps 5, 10, 15), the owner keys and reads watts. Rows 8 and 9 (step 25, 23 W on 16 Dec's meter) pass the 21 W ladder stop: only on the owner's word. On image S no scale is saved (Aram on #199): rows 5-8 print the shown watts against the owner's meter at meter scale 100 %, the good result. Which curve: one outside reading at 10 W or more, next to the steady counts in the row file, settles it.
Before the HF rows: the tuner and Auto tune off on the radio (both are saved settings, so the tuner may start on; Aram, 20 Dec). HF ladders, #189's order, `python3 run.py tx-row hf BAND MODE "$M" --antenna "$ANT" [--hz N]`, one key-up per call, the runner choosing the step (Bn.1 step 1, Bn.3 gate, Bn.4 ladder):
1. B1 40 m: cw, then fm. Bn.1 by the coordinator (`--key-by coordinator --owner-ok`), the rest by the owner.
2. B2 20 m, B3 17 m, B4 12 m, B5 160 m, B6 80 m: the same; step 1 alone only on 160, 80, 20, 17 m (`COORD_ALONE`); 12 m with the owner watching. Before B3 and B6 the owner says how their meter shows a short peak.
3. B7 15 m, then B8 60 m and 30 m (cw only) once the antenna matches there; first gate step by `--gate-step N` (2-10).
4. B11 10 m last: cw first. 10 m FM skipped: on Aram's radio 10 m FM gave about 14.5 W at step 5 with the FM power loop at its lowest level, and steps 1 and 2 use that same level, so a step-1 FM key-up there may be about 14 W (Aram, 20 Dec, #199 and #15). Only on the owner's word, as a 15 W key-up after 10 m's SWR is known, never by the coordinator alone. Write the supply voltage with every row: at 14.8 V his radio reached 25 W on 12 m at step 25, so the 25 W limit can trip there.
Bn.2, the tune, is not in the runner: the owner tunes their tuner by hand at a 15 s carrier at the lowest step giving it 5 W (160 m 8, 80 m 9, 40 m 15, 20 m 14, 17 m 13; elsewhere not known), not on 10 m FM.
CW rows (B9, 40 m 7.030 MHz, the owner keys): `python3 run.py tx-row N "$M" --antenna "$ANT"` for N = 11 (step 5), 12-15 (step 25: CW gave 10 W on 16 Dec), 16 (TUNE at step 25), 17 (USB at step 25: its watts are not known; stop at 21 W).
Tuner rows (image S, the tuner switched on, the owner watching):
1. Relays, receive only: power on and listen for the start-up clicks; `python3 run.py diag "$M"` before and after. No `run.py tuner-relays` row exists on any branch read, so evidence is the diag and the owner's ears.
2. Tunes on 40, 20, 17, 160, 80 m at the band's test frequency: the owner holds TUNE; the screen should say "Tuning at tune step: TUNE stops". Readings: the owner's watts during and SWR after, the end reason shown, `diag` after. Any trip ends the band.
3. One tune on 15 m (no table step): expect a Bypassed reason, no carrier above step 1.
Protection trips (image S, 40 m, the owner keys; the tuner switched off again first, as a tune turns it on):
1. SWR trip: `python3 run.py tx-row 19 "$M" --antenna "MISMATCH"` on the mismatch the owner chooses, at step 14 (the lowest 40 m step at 0.25 W in the stock's watts, `swr_time_fwd_mw` 250): under that the trip counts nothing, and the row says so.
2. Watt limit: `python3 run.py tx-row 10 "$M" --step N --antenna "$ANT"`, setting 673 at 10 W (672 is gone with watt-protect); N a step the 40 m ladder measured at 12-18 W, named by the owner; the row refuses above step 22 (the 21 W stop).
3. TX timer: `python3 run.py tx-row 18 "$M" --antenna "$ANT"` (40 s, step 1, PTT held; the timer's range is 40-60 s).
4. PA temperature: "PA temp limit" (store 878, range 40-70) set to 40 °C; 5 s CW key-ups at the highest step B1 passed under 21 W, `diag` after each, until it unkeys and latches; key-up refused until 34 °C (the limit less 6). No runner row: owed. Set back to 70 after. Start warm or skip it (Aram: 25 to 28 °C in one 29 s key-up at 18.6 W).

## 5. Skipped, and why
- A combined image: the conflicts above are not mechanical. Steps 16 Dec put at or over 21 W (80 m from 18, 40 and 20 m from 23, 17 m from 21), and real watts past 21 W until the PA parts are known (U13).
- Refusals without RF: need `protect-forced` (not merged). The stock rows (tx-row 20, 21): not in this sitting.
- FM on 60 m and 30 m (CW only), and FM off the default frequencies until the owner answers.

## Job record
- Merge check: `git merge-tree` and a trial merge on 07363b85, aborted; nothing built, no tests run (no code changed).
