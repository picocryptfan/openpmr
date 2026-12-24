# hold-trace: what the stock did when keys were held on 30 Nov 2026

Job of 30 Nov 2026 (brief `docs/briefs/hold-trace.md`), branch `hold-trace`. Static reading of the V3.7.2 image (`~/Work/pmr171-ana-save-trigger`) and the three key records; no device, no code changes, no stored values (corrected 23 Dec 2026: the backup is V3.7.2). Confidence: high, medium, guess.

## 1. The holds, in order
- Holds were longer than asked: 3.8 to 4.5 s each (record 035626Z), so every one passed the stock's long-press mark (1500 ticks, `docs/reports/keys.md`) with time to spare.
- Record 035626Z, 03:56:39-03:58:17: BAND, MENU, MODE, BW, AF, RF, PA, up, down, left, right (key codes 3, 10, 15, 4, 8, 0, 1, 17, 18, 7, 6). Short blips between them are matrix lines, not keys (high).
- Record 035837Z, 03:58:46-04:00:37: no clean events. With nothing held, digit 2's bit and lines PB3, PB5, PD13, PH0, PI4-PI7 already changed in the baseline; then digits 3-9 and most matrix lines stayed changed for 111 s. The owner held the digits here, but their order can't be read from the record (high that the record is unusable for order; guess that the digits 1-9 were held in turn).
- Record 040139Z, 3.7 s: code 16 changing in the baseline: the power key held to switch off (medium).
- The screen each hold landed on: BAND long opens CW settings (owner's word, and the table); after that, which dialog had focus for each later hold is not traced. The main screen's key table (`0x080e8968`, 12-byte entries: code, short handler, long handler) was read in full.

## 2. Long-press handlers (main screen table)
- BAND (3, also code 13) `0x0804c5c4`, MENU `0x08059554` (menu/back, saves), MODE `0x080560d0`, BW `0x0804c4ec`, AF `0x08055c68`, RF `0x0805232c`, PA `0x08056c54`, left `0x0804e1d4`, right `0x0804e220`, Power `0x08056348`. Up and down have no handler in this table (high for the table). None of these was traced into a TX call; by the manual they open settings screens or flip a flag (medium that none keys TX).
- Digit long presses (codes 20-29, digit = code - 19, medium): 1 `0x080540a8`, 2 `0x0805408c` (both also short handlers in the table at `0x080e8908`); 3 `0x0803b4e8` and 5 `0x0803b160`: two sequence toggles; 4 `0x0803b4d0` and 6 `0x0803b134`: the matching "next / stop" for 3 and 5; 7 `0x0804aba4`, 8 `0x0804ac6c`, 9 `0x08047fe4`; code 29 `0x080575d0`, likely `.` (guess).
- The two toggles (high for the code): when idle, each sets its run flag (`0x2400dce4` and `0x2400dcf4`), clears the other's, saves the mode byte (store `0x2405d3a0+0xb3`) and bit 7 of `+0x214`, clears that bit (`0x08051350`), calls `0x080550bc` with 6 (a mode or screen change, guess), and seeds a timer from the byte at block 0x1C660 times 10. Pressed again, they stop and restore. A step routine (`0x0803b268` onwards, calling `0x08094308` and `0x0803b020`) runs the sequence from a timer, not from the screen, so it keeps going on every screen until the same long press stops it (medium). That these are the manual's auto-call sends (digits 1-4) fits digits 3 and 4 (medium); digit 5 and 6 have no manual entry (guess: the RTTY fifth call and its stop).
- Whether the step keys TX or only the T/R relay, and on which frequency and mode: not traced (budget). It keeps the current frequency (no frequency write seen in the toggles, medium).

## 3. Block offset 0x1C660 and the bytes past 0x1C690
- Writers (high, the only two found): `0x0803b1ba` in the digit 5 toggle and `0x0803b53e` in the digit 3 toggle. Each clamps the byte to 1-10 and writes it back, so it changes only if it held a value outside 1-10; the next save (MENU long, power off) put it in flash. Most likely changed by the long digit 3 or digit 5 hold in record 035837Z (medium); which of the two: not settled.
- Reader on screen: a dialog set-up at `0x080920c0`, just before the A-CALL dialog code (`0x08092154`), clamps it to 1-10 and puts it in a spinbox (high for the clamp and the spinbox call, guess that it's an A-CALL field). So calib-format's "FHSS settings" label for 0x1C660 is doubtful: the hop step uses its own state block `0x2400DD04` (dmr-trace). On-screen name: not traced. Setting it back: open that dialog (A-CALL, guess) and set the 1-10 field; the old value was out of range, so the stock would clamp it again on the next long press anyway.
- 0x1C692-0x1C69D: RAM `0x24033dce`-`0x24033dd9`, live variables just past the block (code at `0x0804e314`-`0x0804e8e2` uses `0x24033dd0` and `0x24033dd3`). The save writes them only because its last 32-byte flash word runs 16 bytes past the block; boot reads back 0x1C690 bytes, so they are never loaded (high). Nothing to set back.

## 4. Clicking with no power out (guess)
A started sequence (digit 3 or 5 long) running on its timer and switching the T/R path per step, with no drive: TX-EN off ("NO TX") or the saved mode bit cleared. It would run on every screen until stopped or power-off, which fits. But the owner heard it from the BAND hold on, before the digits: that part is unexplained. Record 035837Z's baseline (digit 2's bit and the PB5 hop/pulse line changing with nothing held) says something was already running by 03:58:37.

## 5. Single-key actions that transmit or may (for the key test rules)
Added to `docs/stock-firmware.md` § 1. Known: `.` long (5 W carrier, manual), digits 1-4 long (auto-call, manual), TUNE long (tune, keys a carrier, medium), USB keyboard TAB (PTT in RTTY) and ALT+F1-F5. Suspect: digits 3 and 5 long (the toggles above), digits 1, 2, 7-9 and code 29 long (not traced). Rule: key tests tap only, never hold a digit, `.` or TUNE.

## Commits
- Report: this file, its own docs commit. The list: `docs/stock-firmware.md`, its own commit.

## Next
Trace the step `0x0803b268` into `0x08094308` and `0x0803b020` for the PTT and relay calls; name `0x080550bc`'s argument 6; read the dialog at `0x080920c0` for the field's label; trace the BAND long handler `0x0804c5c4` and the CW dialog's keys for anything that keys the T/R relay.
