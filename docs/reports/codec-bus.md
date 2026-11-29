# codec-bus report

Job: `docs/briefs/codec-bus.md`, 29 Nov 2026. Branch `codec-bus` in both repositories. Running record.

## Commits

- Here: `f59fb33` firmware/codec and its tests; `1d769ee` hardware-reference line; `3b76d45` softi2c out of line, then `9058655` back as it was (net: softi2c unchanged); `b7d7e2e` the callback renamed `wm8731_bus_write`.
- Fork: `c64b3125` glue, codec.c, codec.h, ui_menu.c, Makefile; `d5b64220` the rename.
- Why the rename: the first build failed the EEPROM check ("refusal not in the image: softi2c_write"). The linker stored `softi2c_write` as the tail of `wm8731_softi2c_write` in the string table, so the check's whole-name search missed it. I first guessed an LTO split and made softi2c out of line; that did not fix it and is reverted.

## Item 1: `firmware/codec` (done)

- `wm8731.[ch]`: a write is byte 1 = reg << 1 | value bit 8, byte 2 = value bits 0-7, to 7-bit 0x1A only. Registers 0-9 and 15; a value over 9 bits or any other register is refused before the bus. Shadow: the acknowledged value, the datasheet's reset values after an acknowledged reset, nothing known before one (the MCU can restart with the codec powered). A missing ACK is counted (`nacks`) and makes the register unknown (a reset's NACK: all ten); a held bus is counted (`busy`) and changes nothing.
- `codec_bus.[ch]`: `i2c_hold` watches the bus hooks: held from the first line we pull low (START, data, a recovery clock) until a STOP (SDA rising with SCL high). Every softi2c user goes through the hooks, so none claims the bus. `wm8731_softi2c_write`: refuses any address but 0x1A, claims the bus with interrupts off (BUSY when held), BUSY too when SDA reads low (a stuck part: the foreground's recovery, not ours), then `softi2c_write`, so softi2c's EEPROM rule covers every codec write. No retry.
- Tests (`make -C firmware test`, `test_codec`): seven encodings; 0x200 and 0xFFFF refused; registers 10-14 and 16-255 refused with no bus call; every register x value 0-0x3FF: 11 x 512 calls, all to 0x1A; the shadow after UHSDR's start-up sequence, after BUSY, after a NACK and a NACKed reset. On a wire model decoded from the hooks: START 0x34 0x0D 0x62 STOP for (6, 0x162); a missing part gives one NACK, a STOP, no retry; 0x54 and 0x1B refused with no hook call; held at every clock of an EEPROM write-then-read and an expander write, free after. An interrupt's codec write at each of 399 points of an EEPROM read: BUSY with no hook call while held, sent whole as its own frame only before the START or after the STOP; the foreground's bytes unchanged. A stuck bus (SDA low 4 clocks): no interrupt write while the wire is busy.
- Mutations (run once, not committed, on the file before the SDA-low check): claim removed: 776 failures; SCL low not marking held: 22 (3 at the base). Clearing on any SDA-high with SCL high (no edge): only the stuck case fails; on an idle wire it is equivalent.

## Item 2: the fork's write path and bus sharing (done, `c64b3125`)

- `Codec_WriteRegister` (PMR171_BOARD) calls `Pmr171Codec_Write`: `wm8731_write` on `pmr171_codec`, whose callback sends through the glue's one static softi2c handle. The SCL and SDA hooks report to `pmr171_i2c_hold`, so expander, Si5351, EEPROM and codec transactions all count. `Codec_ReadyForIrqCall` returns `Pmr171Codec_BusFree()`. The claim runs with PRIMASK set, so a higher-priority interrupt can't take the bus between the check and the START.
- A missing ACK: counted in `pmr171_codec.nacks`, no retry. A NACKed reset makes `Codec_Reset` fail, so `ts.codec_present` is false: the start-up line "Audiocodec WM8731 NOT detected!" and System info "Audio Codec Presence" (now "Yes/N/A n NAK").
- Gap, for the review: a codec write UHSDR makes from an interrupt without `Codec_ReadyForIrqCall` (`Codec_RestartI2S`) is refused (BUSY) while the bus is held: dropped, never mid-transaction.

## Item 3: start-up (done)

`Codec_Reset` runs UHSDR's `Codec_ResetCodec` with `IQ_WORD_SIZE` (32-bit, `USE_32_IQ_BITS`): reset; line in L and R 0x01F; path 0x012 (DAC on, line in, mic muted); digital path 0 (DAC unmuted, no de-emphasis); power 0x062 (mic, oscillator, clock out off); interface 0x00E (I2S, 32-bit, slave, LRP 0, BCLK not inverted); sampling 0x000 (normal, 256 fs, 48 kHz from 12.288 MHz); active 1. Then the speaker muted and line out set by mode. Against audio-sai's SAI2 table (MCU master, I2S, FS low for the left slot, one bit early, 32-bit data and slots, 64 fs bit clock, data out on the falling edge): no mismatch. `ts.samp_rate` is likely 48000 (`IQ_SAMPLE_RATE`; its assignment not read). IQ line-in gain: UHSDR's own `Codec_IQInGainAdj` from the RF codec gain (radio_management), unchanged.

## Item 4: volume and mute (done)

`Codec_VolumeSpkr` and `Codec_VolumeLineOut` take UHSDR's mcHF branch under PMR171_BOARD: register 2 (left, the speaker) min(v x 5, 80) + 0x2F with zero cross; register 3 (right, the handset) `lineout_gain` + 0x2F, 0 in TX by UHSDR's rule (mute-line-out flag, or frequency translate and not CW). `CODEC_SPEAKER_MAX_VOLUME` is 16 as on the mcHF; above 16 the codec stays at 16 and no sample gain is added (UHSDR's soft gain above 16 stays mcHF-only). DAC mute: UHSDR's `Codec_MuteDAC` (register 5), unchanged. `AudioPA_Volume` is left out of the PMR-171 build (no caller). Expander 0 bit 3 stays undriven: its meaning is a guess.

## Item 5: `docs/hardware-reference.md` (done, `1d769ee`)

## Checks (here `b7d7e2e`, fork `d5b64220`)

- `firmware-pmr171`: rc 0, 37 warnings (37 at the base, no new); layout, EEPROM (refusal in place, import read path 27 functions), pins (42, allow-list) and saicheck (15/15) pass. negtest: pin check fails as it should, 5 problems. boot: rc 0, 4. `both`: 5 and 38.
- `tools/pinmap/check.py`: 84/85, pass; IDR 4/4, pass. `make -C firmware check test`: every suite passes, codec included. hamlib: 33/33 (7 answers differ from the radio, as the target reports). pytest: 18 passed. panelsim: 5/5.

## What a device run would confirm

1. The codec ACKs at 0x1A: `pmr171_codec.nacks` 0 and `known` 0x3FF after start-up (SWD read).
2. The spectrum shows signals (the IQ path through the line in).
3. Audio from the speaker and the handset; volume steps 0-16 on register 2; line out muted in TX.
4. The serial EEPROM's bytes unchanged, read before and after.

## Next

The coordinator: the Opus xhigh review of the bus sharing (fork first), then the merge.
