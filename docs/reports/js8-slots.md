# js8-slots (22 Dec 2026): JS8 decodes every slot; the PSK31 meter over the passband

Branch `decode-fix`, from 5aa0250e. Receive only; nothing installed, the radio not opened.

## JS8: every slot (1255deb8)
- Cause (decode-check-2): `begin_slot` dropped a slot that started while the last one was still READY; Normal's waterfall is READY 40 ms before the slot ends and the decode runs sliced past it, so every second slot was lost (20 of 40 on the air).
- Fix (`firmware/js8/js8_modem.c`): such a slot fills aside, its rows in a ring `pre` of period/12; when the decode ends they move to the waterfall and it fills on. A decode ending past period/12 leaves the first rows zero (at most period/60, no longer than the sub-mode's start delay, so before its frames start); past the late rule (period/10, as before and as FT8's FX_LATE_MS) the slot is dropped and counted in `dropped_slots`. A cut covers it as before.
- Brief and code: the brief said start late as FT8 does (rows before the start lost). The ring keeps those rows for 13.7 KB, so a decode up to period/12 late loses nothing; past it, the late start as the brief says.
- RAM (arena high water, the 256 KiB `pmr171_fx_arena`, before -> after): Normal 246 944 -> 260 632 B (1 512 B left), Fast 165 680 -> 174 904, Turbo 99 920 -> 105 848, Slow 245 448 -> 259 016 (3 128 left), Ultra 70 104 -> 74 032. Two whole waterfalls would need 170 544 B more in Normal: no room.
- Decode window: the next slot keeps everything if the decode ends within period/12 (Normal 1.2 s, Fast 0.8, Turbo 0.5, Slow 2.4) and is decoded until period/10 (1.5, 1.0, 0.6, 3.0 s). How long the decode takes on the radio: not known. The 22 Dec log has slot 1570's JS8_LIST 19.117 s after the run started (06:32:26Z, to the second), so 0.1 to 1.1 s after the slot ended, link delay included; one quiet slot, not a busy band.
- Each slot's decode ends inside the next slot or the slot is dropped, so it always ends before the slot after next starts filling.
- Test (`test_js8.c` test_back_to_back, also `test_js8 --b2b`): slots 10-13 back to back, 4 frames each at -10 dB, each decode run a set time into the next slot (period/20, period/11, period/8), Normal, Fast, Turbo and Slow. Each slot must decode what it decodes alone; past the late rule, slots 11 and 13 dropped and counted. Before the fix: 8 of 48 checks failed (decodes 4/0/4/0); after: 0.
- Finding (not this change): Slow decodes 3 or 2 of 4 frames at -10 dB in some slots, alone as well (2727 ms case: 4/4/3/2 alone and back to back). Not looked into.

## PSK31 meter (3545ec6e, 84781d4e)
- `ui_spectrum.c` used PSK_OFFSET +/- PSK_SNAP_RANGE (400-600 Hz) as the meter's window in PSK. Now the window comes from `meters_rx_window` (`firmware/meters/meters_rxwin.h`, no `<stdbool.h>`: the first build broke on the bool order, 84781d4e moved it out of meters.h): the filter passband in every mode, PSK as USB; SNAP of BPSK carriers keeps 400-600 Hz. PSK on LSB and both-sideband modes as before. No other mode used the SNAP window for the meter.
- Test: `test_meters` test_rx_window (USB, PSK, PSK on LSB, both sidebands). It could not fail before the fix: the helper is new, and ui_spectrum.c is built on the host only by panelsim.
- On flat noise a 2.7 kHz window reads about 22 dB above 200 Hz (19.8 log10 of the bin ratio); whether that is the whole of the 30-50 dB seen: not known until the pair is read.

## Tests on 3545ec6e
- test_js8: 583 checks, 0 failed (on 1255deb8; the meter commit does not touch it). test_meters: ok (0 failures).
- Firmware build: see Build.

## Build

## Radio steps (later, receive only, the fixed image)
1. Install this branch's firmware-pmr171 image (not done in this job).
2. JS8 Normal on 7.078 MHz USB, 10 minutes (`runs/decode` row js8-40m, 600 s): one JS8_LIST frame for every slot, 40 consecutive slot numbers, none missing.
3. 14.070 MHz: read the S-meter (dBm) in USB, then PSK31, same filter, within a minute; the two within a few dB on noise.

## Round 2: a slot with frames no longer drops the next one (93e05b2c)
- Seen (js8-slots-2, #302's image): JS8 Normal on 7.078 MHz for 600 s listed 36 of 39 slots; dropped 3. Each drop followed a slot whose list with frames came 0.83-1.00 s after the slot end, past the late rule's 1.5 s of audio (that cut-off sat between +0.78 and +0.83 by list time, so 0.9-1.1 s by list is about 1.6-1.8 s of audio).
- Where the time goes (`test_js8 --timing`, the radio's slicing: 4 search rows, 1 candidate, 8 LDPC passes a slice, one slice a main-loop pass): the slices follow the candidates, about 3.7 a candidate, and frames bring their neighbours. Normal before: noise 16 candidates, 72 slices; 1 frame 32, 124; 4 frames 60 (the cap), 221. The search is 8 of those slices. Host times swing 2-10x on the loaded machine, so slices are the measure; the radio's pass time and slice cycles were not read (`slice_max` has the same name in the FT8 glue).
- Fix (`firmware/js8/js8_modem.c`): (1) a candidate within a symbol (2 rows) and a tone (fos bins) of one already decoded is skipped (counted in `near_skipped`): 4 frames now take 100 slices in Normal (221 before), Fast 123 (221), Turbo 161 (233), Slow 112 (187); noise alone is unchanged. (2) Once the next slot's rows pass the ring (period/12: Normal 1.25 s, Fast 0.83, Turbo 0.5, Slow 2.5), the decode under way ends at its next slice with what it found, best first (`hurried_slots`), so the next slot is kept whole. A decode not yet begun is not cut. The late rule stays as the backstop for a stalled main loop. Still one slice a pass: no pass is longer, and none runs while TX is on or on its way (#238's stall guard is untouched).
- Why not the others: more search rows a slice (`JS8_ROWS`) saves at most 6 of 221 passes; a later limit (1.75 s) zeroes Normal's rows up to its nominal frame start and further in Fast (0.2 s start, 0.33 s zeroed), Turbo and Slow (their ring plus start delay is period/10 already), so frames sent early lose their first symbols.
- Test (`test_js8.c` test_slow_decode, `test_js8 --slow`): slots 10-13 with 4 frames at -10 dB, each decode sliced as on the radio at a fixed rate set so its whole decode would end 1.6, 1.7 and 1.8 s into the next slot (the same share of the period in Fast, Turbo, Slow). Each slot kept, as alone. On c9c4e604's engine: 7 of 36 checks failed (dropped 1-2); after: 0.
- Host on 93e05b2c: `test_js8` 619 checks, 0 failed (with `--slow`); the decode table (`--table`, 10 slots of 4 frames a cell) is the same cell for cell as before, false decodes 0.
- Arena high water (host, `--table`): Normal 260,640 B, Fast 174,912 B, Turbo 105,856 B, Slow 259,024 B (each +8 B, the two counters), of 262,144.
- Radio, receive only (22 Dec 2026 09:08-09:21 UTC; run folder `20261222T090802Z-js8slots3` under `swd/runs/decode`, local only): this branch's image (93e05b2c, firmware-pmr171 rc=0, errors 0) installed with flash exit 0, verify exit 0, magic ok, problems: none. JS8 Normal on 7.078 MHz USB for 600 s (rx-trial, errors none): 38 slots listed, 14 frames, 12 messages. Counters (`run.py symbol`, `struct js8_stats` at J + 368, the offset checked for the radio's ABI): at 300 s slots 21, decoded 18, late 1, dropped 0, hurried 0, near skipped 47; after the row slots 41, decoded 38, late 1, dropped 0, candidates 1,034, cut 0, hurried 3, near skipped 79, arena used 260,584 B. js8-slots-2 on #302's image: 36 of 39 listed, dropped 3. The 3 hurried decodes are where the drops were: those slots kept their best candidates and the next slot was kept. Which slot numbers had lists was not compared against the slot range in this run.
- End: sitting-22dec reinstalled, the same four checks good. Its start-up state was 7.078 MHz USB, so rigctl `F 7130000`, `M FM 0` (frequency and mode only); `f m` read 7130000 FM 9000: as found. The run script's own end step was skipped (its guard matched the waiting shell), so this was done by hand after it.

## Next
- Call budget reached with the firmware build still running: build-uhsdr.sh firmware-pmr171 on 84781d4e, setsid pid 2278461, log /tmp/claude-1000/-home-user-Work-pmr171-open-source/8d7d82b5-9f75-4cd0-9e47-6a4934651816/scratchpad/js8-slots/build2.log. The first build, on 3545ec6e, failed: ui_spectrum.c, conflicting types for UiSpectrum_InitCwSnapDisplay (stdbool.h through meters.h); 84781d4e is the fix.
- Next: read build2.log (rc and the app sizes line) into Build; if it failed, fix and build once more. The submodule files copied into this worktree (ft8_lib, js8call, monocypher, codec2, from the main checkout at the same commits) and firmware/build can go after.
