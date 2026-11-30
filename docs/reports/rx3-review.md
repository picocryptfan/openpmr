# rx3-review: is the rx-screen image safe to flash for the second run

Brief `docs/briefs/rx3-review.md`. Read only: fork `bfad48b8` against `5580785f`, main `4b9349d`, ELF `build/flash/rx-bfad48b8.elf` (`nm`, `objdump`). No builds, no device calls. Fork lines are at `bfad48b8`.

## 1. Power-off: yes, it matches the stock where it matters; no harm or hang found
- ELF `Board_Powerdown` (`0x080344ac`): exp 0 mask 0x08 to 0, then exp 2 mask 0x60 to 0x20 (`put` at `0x080344bc`, `0x080344ca`), `cpsid i`, SysTick off, `HAL_RCC_DeInit`, NVIC cleared, then BSRR resets of PB9, PD2 and PC13 last (`0x0803450a`-`0x08034512`), then `nop; b`, no WFI, no reset. Source `uhsdr_board.c:385-419`, `pmr171_expander_glue.c:215-219`.
- Against the stock (`power-trace.md` §1): same pins, levels and end; exp 2 before PC13, PC13 last. Ours makes the two expander writes before interrupts off and the RCC reset (the stock after): safer for the DWT-timed bus, and a hang later can't hold off the exp 2 step.
- Harm: no. Bits 5, 6 are outside exp 2's TX-side mask 0x001E (`firmware/expander/expander.c:15`, guard `:84`), exp 0 bit 3 outside exp 0's (0). The mask leaves exp 2's other bits at their shadow. The only line driven high is exp 2 bit 5, the stock's own off level.
- Hang before PC13: no. The bus has no clock-stretch wait (`pmr171_expander_glue.c:115`, NULL), each half-bit wait is capped at 4 n passes (`:99-112`), a not-started expander returns at once (`expander.c:73-74`). `HAL_RCC_DeInit` with the tick stopped returns on this unit: the last run's backlight went dark at the hold, and that write comes after it (`rx-power-run.md` step 8).
- Next power-on: start-up writes exp 2 0x2040 (bit 6 high, bit 5 low, `expander.c:15`) and PC13 high first in `main`, the stock's on levels; the cut leaves the stock's off levels.
- Note: the radio stayed on through MCU resets and a halted core (`rx2-review.md` §2), when PC13 is released but the expanders keep their outputs: that fits exp 2 as the hold (inference, medium). If exp 2 failed its start-up the step does nothing (EXP_NOT_STARTED) and the rail stays on as last time; diag word 8 shows it.
- Note (plan): if the cut works, steps 9-10 need a cold start of our image, not seen so far (`rx-power-run` began from a running stock). Ours sets exp 2 bit 6 only at `Pmr171Expander_Init` (`uhsdr_board.c:277`), later than the stock; if the rail drops when Power is let go, hold Power through the restore.

## 2. Diag words: no timing, race or bounds problem; the decoder is right
- Timing: one volatile increment per byte beside a HAL transfer call per byte (`ui_lcd_hy28.c:867-878`), one per command (`:962`, `:2349`); the SPI register sequence is unchanged and the error branch runs only on a failed transfer. SPI DMA is off on H7 (`:28-31`), so pixels go through the counted path.
- Races: the panel words are written only by the display code in the main loop, each its own aligned word; the audio interrupt writes word 2 only. Worst case a miscount, never a fault.
- Bounds: every write names a field; ELF `pmr171_diag` `0x2400219c` size 0x38 (14 words) = `DIAG_WORDS` 14 (`tools/swd/run.py:591`); the row refuses a smaller symbol (`:615`).
- Decoder (`run.py:671-686`): words 8-13 in struct order; each shift and mask matches the packing (`pmr171_expander_glue.c:208-210`, `ui_lcd_hy28.c:2371-2373`; SPI123SEL bits 14:12 `>> 4` lands on 10:8).

## 3. The next run: yes for the four causes named
- Expander not started: word 8 failed bit 0 set or started bit 0 clear; word 9 writes `3 3 3`.
- Reset writes dropped: started bit 0 set, writes 1 (bus error); stalls above 0 point at the DWT wait.
- No panel commands: writes `0 0 0`, done, exp 0 bit 5 high; commands stuck near the start-up count, bytes still between the two reads.
- SPI2 failing: failures above 0 with status 3 (timeout) or 1 and the error code; word 13 gives prescaler, mode, master and kernel clock to check.
- Left open: all clean, commands and bytes rising, still black: the D/C line or the stock's four untraced calls (`power-trace.md` §2); this diag can't split those.
- Note (docs): `display`'s 0x7789 is a constant (`ui_lcd_hy28.c:2368-2374` returns it after the init), not a reply from the panel, so `rx-power-run.md` A's "the panel answers its ID read" is not shown.

## 4. Still receive-only and safe: yes
- KISS is linked (`pmr171_kiss_tnc`, `kiss_port_take`), but under `PMR171_RX_ONLY` `Pmr171Aprs_SendKiss` is a stub returning `OPE_TX_REFUSED` (`pmr171_aprs_glue.c:72`, `:387`); the ELF has no `hdlc_tx_build`, `*_TxAudio`, `Ft8_Send` or `HAL_DAC_*`.
- Flash: the base `0x52002000` is loaded by the same nine functions as in `rx2-review`; no `HAL_FLASHEx_Erase`, no option bytes. EEPROM: no new writer (the one EEPROM-write symbol is UHSDR's FT-817 CAT, outside this diff).
- Pins: the diff sets up no GPIO; new register touches are reads of SPI2 CFG1/CFG2 and RCC D2CCIP1R, and RMVF (`pmr171_power_glue.c:16`, `rx2-review`'s fix-before-release, done). The build's pin and flash-guard checks at `bfad48b8` were not seen by this review.

## 5. Audio: the bit is safe; the sample gain can wrap
- Exp 0 bit 3: not TX-side, set from the main loop (`ui_driver.c:3125-3126`), the level the stock holds in use (`audio-ear.md` §1, `power-trace.md` §2).
- Registers: speaker capped at 0x7F (+6 dB, `spkvol.c` `reg_for`), handset -10 dB at the top; the handset channel gets no sample gain (`audio_driver.c:2940`).
- Fix before release: the speaker's sample gain is above 1 from step 23 (1.67 at the default 24, 6.65 at 30), and the float reaches the sample by a plain cast (`audio_driver.c:2939`) with no saturation: past full scale it wraps rather than clips (guess for this core, not disassembled). The ceiling is still full scale at +6 dB, the stock's SVOL 30 ceiling, so no overdrive past the stock, but harsh on strong signals. Saturate before the cast.

## 6. Runner: yes. `landed` (`run.py:1969-1981`) takes the size or the size rounded up to 32 only; a missing line fails.
Verdict: safe to flash as built, nothing blocks; the plan should allow for a cold start in steps 9-10.
