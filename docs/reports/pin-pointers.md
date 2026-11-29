# pin-pointers: the pin check follows pointers; expander 4 pins 2-3

Branch `pin-pointers` here and in the fork. Running record; Next at the end.

## Findings

- Why the check never reached `Pmr171Bk_Send`: not the pointer. pinmap decoded Thumb without the M-class mode, so `mrs r3, IPSR` (from `__get_IPSR()` in `Pmr171Bk_BusFree`, inlined) did not decode and the walk stopped there; the rest of the function, the PB13 store with it, was never seen. High (traced on the merge-base ELF).
- pinmap took a pointer in data or a literal pool as a function only when it started with a prologue (PUSH), so leaf functions reached only through a pointer were never walked: 149 named functions on the merge-base `fw-i40h7-pmr171.elf` (USB class callbacks, SAI and SPI DMA callbacks, among others). High.
- Direct IDR reads (`PORT->IDR & PIN`) were never recorded: the read rules (PD4 read only in the encoder, PH7/PH8 only in the bus hooks, nothing on the bus in the boot test) saw only `HAL_GPIO_ReadPin` calls. High.
- The TX switch exception is empty: `pmr171_full_pins.h` has no `PMR171_FULL_TX_` entry, so `RadioManagement_SwitchTxRx` drives no pin; its seen-rule applies once an entry exists.

## Done

- pinmap: M-class decoding; pointers to named functions walked with no prologue needed (raw images still need one); direct IDR reads recorded, the pin taken from the next UBFX, TST/AND or LSLS. Merge-base full ELF: 552 to 746 function starts walked (+194), 71357 to 85121 instructions; named functions never walked 208 to 8, none pointer-taken. Full check still passes there: no new finding.
- Pin check: each exception must be seen once (PB13 low in `Pmr171Bk_Send`; PD4 set up and read in the encoder; the SAI2 set-up; each of the 6 bus hooks), else it fails; one line per stray select-low site, naming its function.
- Negtest: `Pmr171NegTest_PtrLow`, a leaf PB13 low write reached only through a `const volatile` pointer; the build fails the negtest unless the check names it.

## Expander 4 step callers (stock image, `tools/stock-ana.sh` and a byte scan for BL/B to `0x0806bc70`)

- 5 direct call sites in 4 functions (`0x08046fd4` twice, `0x08056aec`, `0x08057b28`, and the wrapper `0x0806bed4`, whose one caller is `0x08046fd4`); no tail branch and no pointer to the step or its wrapper (xref: 0 code, 0 data). ana's 15 "callers" count two-entry functions twice and lists large regions holding none of these sites. High.
- Every site passes the same two values: the frequency from one global (`+4`) and a byte of one state struct (`+0x1f`). One site sets that byte from a wrap-around step (`0x0804e194`), one from a saved copy (`+0x51a`): a setting, not a key-down flag, so "the second argument is TX" from bk4819 is doubtful. Medium.
- Pins 2-3 and 9-12 follow the frequency range only; the second argument only picks pins 15, 7, 8 (bk4819 trace). No TX path found that moves 2-3 or 9-12 apart from the frequency. Medium: the PTT handler is not identified, and a TX on another frequency (split) would cross a range edge only if that global holds the TX frequency in transmit.
- Answer: per the coordinator's decision, pins 2-3 may be driven in receive from 60 MHz up. Not yet done (call budget).

## Checks (here `0077dae`, fork `e0409601`)

- `make -C firmware check test` exit 0; panelsim 5/5 scenes; `tools/pinmap/check.py` 84/85 (98.8 %), pass.
- `tools/build-uhsdr.sh`: bootloader 5, firmware 40; firmware-pmr171 37, layout, EEPROM and full pins ok, 39 pins (PG4 new: its IDR read in `Pmr171Bk_BusFree`), every exception seen; boot 4, pins ok, every exception seen; negtest 37, fails: 5 problems, 2 PA9/PG4, 1 PD4, 2 PB13 (the old one and `Pmr171NegTest_PtrLow`).
- Shown both ways: on the merge-base ELF the new seen-rule failed (encoder read, SdaRead bus hook) until IDR reads were recorded.

## Left

- `rfp_exp4`: pins 2-3 from 60 MHz up, the stock's mask per row, keyed by model; host tests at each range edge (12, 30, 60, 108, 240, 960 MHz).
- `docs/pin-map.md`, `docs/hardware-reference.md`: the caller facts above, and pinmap's IDR reads.
- Raw images (the stock) still need a prologue for a pointer target; IDR reads whose pin is not in the next 4 instructions are not recorded; pointers built with MOVW/MOVT are not followed.

Next: a job does `rfp_exp4` pins 2-3 and the two docs, from this branch.
