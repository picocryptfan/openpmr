# keys: report

Second job (the first stopped at its call 13 by the owner's pause). Stock image traced:
the SWD dump from `0x20000`, linked at `0x08020000`, with `ana.py` through a wrapper.

## Commits

- `pmr171-open-source` `keys`: see the Done list below.
- `pmr171-uhsdr` `keys`: see the Done list below.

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

- `firmware/keys/` (keys.c, keys_map.c, keys.h) and `test/test_keys.c`: matrix scan over
  pin hooks with the ghost rule, debounce, short and long press, A-edge quadrature
  decoder. Commit: (below).

## Next

Fork wiring under `PMR171_BOARD` (keys glue, `pmr171_full_pins.h` gains PD13, PH6, PB4,
PB3, PE5, PE4, PB2, PG9), then docs, then the checks.
