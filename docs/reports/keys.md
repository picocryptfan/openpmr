# keys: report

Second job (the first stopped at its call 13 by the owner's pause). Stock image traced:
the SWD dump from `0x20000`, linked at `0x08020000`, with `ana.py` through a wrapper.

## Commits

- `pmr171-open-source` `keys`: `66aff20` firmware/keys and its tests; `cbe8766` docs
  (hardware-reference, pin-map); reports `c97550e` and the last one on the branch.
- `pmr171-uhsdr` `keys`: `9136a8b1` keys glue, pins, keypad hooks; `7749993b` BSRRH fix.

## Stock facts (from the image; no device read)

- Matrix (sure): six lines PD13, PH6, PB4, PB3, PE5, PE4 (table `0x080eb1cc`, not six
  direct keys). Scan `0x0806dcfc`: each line in turn set to output and driven low (MODER
  write, BSRR reset), the other five read as inputs with pull-ups; low = pressed. Each
  ordered pair is its own key (key table `0x080eb220`, 6x6, 3 bytes: drive, sense, code),
  so the keys have diodes. 28 keys: PE5 and PE4 to PD13 have none. Lines start as
  outputs with pull-ups (`0x0806daf0`).
- Direct keys (sure): PC8 code 16, PB2 code 3 (input, pull-up), PG9 code 10, low =
  pressed, read in the same scan. PG9's release also toggles a flag (purpose unknown).
  Codes are bits of a 32-bit map; PG9 and PE4-PB4 share code 10.
- Mic keys (likely): ADC channels 7 and 10 read with thresholds (`0x0806db50`) add codes
  through a small table; not wired here.
- Press handling (sure for the counts; the tick unit is a guess, 1 ms): key task
  `0x08051ba4` follows one key (the lowest code). Still down at 200 ticks counts as a
  press; release before 1500 = short; 1500 = long, fired while held. The tick counter is
  bumped in `0x0805a294`, capped at 49999. Manual: short about 0.5 s, long about 2 s.
- Names (likely, from the USB keyboard handler `0x0805974e`, which injects the same
  codes): F1 PA 1, F2 BAND 3, F3 BW 4, F4 RF 0, F6 MODE 15, F8 AF 8, F9/ENTER MENU 10
  short, F10 MENU long, F7 = BW long, right 6, left 7, down 18, up 17. Digits (guess):
  codes 19-28 = 0-9 (the stock subtracts 19; ALT+F1-F4 send long 20-23, the manual's
  auto-call 1-4). Unknown: codes 2, 5, 9, 11, 12, 14, 16, 29, 30 for SPLIT, R/X, TUNE,
  A/B, NR, DSP, `.`, the encoder push and Power.
- Encoder (likely): A = PD4 (EXTI 4, both edges), B = PD5. At each A edge the handler
  (`0x0805ea84`) compares PD4 with PD5: equal +1, differ -1, into a 16-bit count. Which
  way is clockwise and counts per detent: unknown. Not PB5: EXTI 5's branch resets a
  timer counter and sends a command (`0x0803aff8`, `0x0803b488`): a GPS pulse is a guess.
- Power button: not settled (PC8 code 16 is the candidate; PG9's toggle is another).

## Done

- Item 1: the facts above. Item 2: `firmware/keys/` (keys.c, keys_map.c, keys.h),
  `test/test_keys.c` (map, scan of all 28 keys, no-key pair, ghost drop, direct keys,
  chatter, short, bounce while held, long once, lowest code; encoder slow with bounce,
  fast 2000 detents, missed edge, both ways). First failing run: the encoder tests
  failed 7 checks on a wrong test model of the encoder; the model was rewritten.
- Item 3 (fork, `PMR171_BOARD`): `Keypad_KeypadInit` and `Keypad_Scan` go through
  `drivers/pmr171/pmr171_keys_glue.c`: the six lines idle as inputs with pull-ups and are
  driven low only in the scan hooks (constant ports and pins); PB2 and PG9 inputs.
  Debounced codes map to UHSDR buttons: MENU F1, BAND BNDP, MODE G1, BW G4, left STEPM,
  right STEPP; the rest unmapped. Allow-list gains PD13, PH6, PB4, PB3, PE5, PE4, PB2, PG9.
  First failing build: `BSRR` does not exist in this CMSIS (`BSRRH`), fixed in `7749993b`.
- Not wired: the encoder (PD4 is on `TX_SIDE` in `tools/check-pmr171-pins.py`, and the
  brief bars TX-side pins), PC8 / the power button (not settled), the mic keys.
- Item 4: `docs/hardware-reference.md` (Keys, Interrupt inputs, Encoder, the SWD list)
  and `docs/pin-map.md` (rows PD13 PH6 PB4 PB3 PE5 PE4 PB2 PG9 PC8 PD4 PD5 PB5).

## Defaults chosen

Debounce 20 ms; long 1500 ms (the stock's count, tick taken as 1 ms); the stock's 200-tick
minimum press is replaced by the debounce; idle lines are inputs (the stock idles them as
outputs); one key followed at a time, the lowest code, as the stock; the decoder counts
each A edge (2 per detent, sign +1 until a device read says otherwise).

## Checks (fork `7749993b`, main `cbe8766`)

`make -C firmware check test`: all suites pass, keys 0 failures. `both`: bootloader 5,
firmware 40 warnings (run on fork `9136a8b1`; `7749993b` touches only a `PMR171_BOARD`
file). `firmware-pmr171`: 37 warnings, layout, EEPROM and pins ok (33 pins).
`firmware-pmr171-negtest`: 37, fails its pin check as it should (PA9/PG4). Boot: 4.
panelsim 5/5 scenes; pinmap 84/85 (98.8%) pass. No dependencies, no permission changes.

## For the coordinator

- PD4 (encoder A) and PB5 (not a paddle by this trace) are on the TX-side list. Taking
  PD4 off it lets a short job wire `keys_quad` on EXTI 4 (both edges) reading PD5.
- Docs now out of date: pin-map's full-image count says 26 pins; the check counts 33
  (the SAI and expander bus pins were never added there). board-io's key rows are
  superseded by this report.
- Device steps: none run. The SWD list is in hardware-reference ("To read by SWD").

## Next

Coordinator: decide PD4's TX-side entry; then an SWD read with keys held (owner's OK and
device hours first) to name codes 2, 5, 9, 11, 12, 14, 16, 29, 30 and the encoder's sign.
