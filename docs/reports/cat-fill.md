# cat-fill: the CAT replies and controls that were empty or did nothing

Brief `docs/briefs/cat-fill.md`, 10 Dec 2026 UTC. Stock: V3.7.6 from the SWD backup (`tools/stock-ana.sh`). Main `c8744189`, `c14092a9`; fork `b66b9f02`, `6bbcc6a7`, `81a889eb`.

## Done
- **0x0B, 0x2D** (main `c8744189`, `c14092a9`; fork `b66b9f02`, `6bbcc6a7`, `81a889eb`): `cat_status_live` fills what the stock's builder `0x08052fb8` reads: d12 1 NR / 2 NB / 0 (`0x0805308a`), d14 XIT steps + 60 (ts+6), d15 the filter path's low byte (ts+0x10e), d16 5 - the 0x22 code (the stock's 0x22 stores 5 - d0 at +0xbfd, the builder sends +0xbfd), d17 `pwmt.voltage` / 10 (UHSDR's PowerMeter at the same offset, 0.1 V), d18-20 the RTC (HAL_RTC_GetTime, binary), d22 the upper meter's value (RX the S-meter count before drawing, `0x0804c27e`; TX the power bar, `0x0804f1ba`) with bit 7 in TX, d23 the lower meter's last TX value (`0x0804f226`, written in TX only, so it stays in RX) with `tx_meter_mode` in bits 6-7. 0x2D replies d22, d23 as before. TX power bar: ours sends UHSDR's `fwd_pwr x 3` (cap 127); the stock's own TX formula (`0x0804f1a8`) is not compared. 0x2E now also carries CMP (level + 1), spectrum speed (31 - speed) and the TX, RX tones (bytes 17, 18).
- **Controls** (`cat_ctl_map` + glue `glue_ctl`): 0x10 compression (wire - 1, quick menu's COMP), 0x19 NR and 0x1A NB (the keys' `Pmr171Menu_ModeSet`), 0x26 d0 TX tone, d1 RX tone (menu rows; d2, stock +0x230, not known: ignored), 0x24 spectrum speed (31 - d0, Settings row), 0x2A XIT (new `Pmr171UiKeys_SetXit`, as R/X: read at the next key-up, where every TX check sees it), 0x18 the stock's direct set (from path d0 - 1 up to the next one the mode has, clamp now 1-87, applied as the link's filter set), 0x1B d0 2 A=B (`UiAction_CopyVfoAB`, never in TX; stock `0x08057ff0` calls `0x080512d4`), 0x52 clock (the stock's clamps from `0x08058880`: year 0-99, month 1-12, day 1-31, h 0-23, m, s 0-59; the RTC set as the GPS sets it, then the time base).
- **0x23 REF** (fork): the spectrum/waterfall reference level (1-20) moves the scope AGC floor (`scope_set_floor`); the 0x2E byte 15 reports the level as set (1-20; changed in #254, see `rx-fixes.md`), and the default 5 keeps the picture until REF is set. The on-device scale and direction aren't checked yet.
- **Tuner 0x21**: d0 0-1 the TUNE key's short routine, 2 the long one (a tune that keys TX), as the stock's `0x0805d29c` / `0x08057618` split; both go through `Pmr171Tuner_Key`, the key's own path, so its key-up meets every TX rule the key's does (its tests are the tuner's own; no new TX path). Not keyed on the radio.
- Not done: **0x0C** power off (the stock's `0x0806d374` is not traced, and UHSDR's power-down is static to `ui_driver.c`); 0x0B d21 bits (no change).
- Unknown, left as they are: 0x25, 0x42, 0x43, 0x45, 0x49, 0x50, 0x51, 0x65.

## Tests
- `test_cat` on main `c14092a9`: all pass. `t_cat_fill` checks the frame bytes for known values, the map, A=B (and never in TX) and 0x52's clamps; a mutation run took out each map line, the A=B call, the clock call and the clamp: each failed the suite.
- Builds on fork `81a889eb`: `firmware-pmr171` rc 0, 36 warnings (37 in earlier reports), guards ok, bank 1 74400 B free; `firmware-pmr171-rx` rc 0, 36 warnings, bank 1 148196 B free; `both`: bootloader rc 0 (5), firmware rc 0 (38; upstream baseline not checked, the change is PMR171_BOARD only). `firmware hamlib` not run: the replies it reads keep their layout (only values filled).

## On the radio (receive only; no 0x00, 0x07, 0x21)
1. `flash-boot-test` of the radio ELF, 08:38 UTC: written, verified, running.
2. 0x0B on 3.503 MHz USB: S count 7-8, 13.1-13.2 V (0 in the first second after boot), UTC matching `date -u`, filter 12, span 5; 0x2D [8, 0].
3. Set and read back: 0x10, 0x24, 0x26 (both tones), 0x2A, 0x19 on/off (d12 1/0), 0x1A on/off (d12 2/0), 0x18 14 then 12, 0x52 (hour read back): all as sent.
4. **Finding**: 0x1B d0 2 (A=B, A and B already equal) sent no echo within 1 s and the next 0x0B poll got no reply; the one after did. Radio kept running. Cause not known (UHSDR's `UiAction_CopyVfoAB` may block); next: time it over SWD.
5. Left: compression and tones back to their first values; the spectrum speed is 10 (wire 21), was 0 ("off" in Settings), which CAT's 1-30 can't set back. "USB control" and the store untouched. Nothing set that rings.

## Next
The A=B stall (row 4); 0x0C after a trace of `0x0806d374`; the stock's TX power-bar formula.

## cat-fill-2

Brief `docs/briefs/cat-fill-2.md`, 10 Dec 2026 UTC. Main `2d975870`, fork `2d73dcee`.
- **A=B stall**, cause by code: `UiAction_CopyVfoAB` ends in a "VFO A -> VFO B" note with `HAL_Delay(3000)`, holding the main loop (and CAT) 3 s. The stock's A=B (`0x080512d4`, from 0x1B's case `0x08057ff0`) copies, updates the frequency (`0x0805122c(1)`) and has no wait in its body; its calls at `0x08051328`-`34` (when `ts+0x58` is set) not read. Fix: CAT calls the new `UiAction_CopyVfoABQuiet` (the copy, no note; the key keeps the note), and 0x1B echoes before it acts. The stock's reply time is not known (no figure found); measured below. Test: `t_cat_fill` checks the echo is out before the copy.
- **0x0C off**: d0 0, after the echo, sets a request the main loop takes where the power key's 3 s hold is taken: `UiDriver_PowerDownCleanup(true)` (store and EEPROM values saved first), then `Board_HandlePowerDown`; RX only, as the key. The stock's `0x0806d374` read only in part (a loop on `+0x5d7` that may call `0x0804ffd8`, `0x0806ccf8`, `0x0806d21c(2)`): not matched to it. Not run on the radio (it can't be switched back on without the key).
- **0x0B d22 in TX**: the stock's bar (`0x0804f1a4`-`ba`) is forward W (`swrm+8`) x 16 in power range 0, x 70 in range 1 (the literal at `0x0804f378`, 70.0), truncated; `cat_po_bar` uses `pmr171_pwr_range`. The stock keeps the low byte (wraps, and meets d22's TX bit past 127); ours stops at 127, so range 0 reads up to 7.9 W. Host test on known values. TX not keyed.
- **0x24 off**: the stock's case (`0x0805829c`) calls `0x0804d6d2(d0, 1, 30)` and stores 31 - result: no off by its CAT. Ours now takes d0 31 as off (speed 0); any other d0 is clamped to 1-30 as the stock does, and 0x2E byte 16 reports 31 - speed: 31 for speed off, 30 for a set of 32, 1 for a set of 0 (changed in #254, see `rx-fixes.md`).
- Tests: `test_cat` all pass, `test_catmode` 1680 pairs, 0 failed, on main `2d975870`. Builds on fork `2d73dcee`: `firmware-pmr171` rc 0, 36 warnings, guards ok, 74360 B free; `-rx` rc 0, 36 warnings, 148180 B free; `both` bootloader rc 0 (5), firmware rc 0 (38). Panelsim: the glue is not in it, no stub added.
- Radio, receive only, no 0x00, 0x07, 0x21, 0x0C: (1) `flash-boot-test` 08:59 UTC, written, verified, running. (2) 0x1B d0 2 then 0x0B, ten times: echo 0.5-2.7 ms, 0x0B reply 0.6-3.2 ms, 10/10 (S count 7-8). (3) 0x24 d0 31: 0x2E byte 16 21 -> 0; speed now off, as before cat-fill. "USB control" and the store untouched; nothing set that rings.
- Next: trace the rest of `0x0806d374` and the A=B calls at `0x08051328`; a 0x0C row with the owner there to switch it back on.
