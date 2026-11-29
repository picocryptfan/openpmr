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

## Next

Item 2: trace the 14 callers of the expander 4 step `0x0806bc70` with `tools/stock-ana.sh`.
