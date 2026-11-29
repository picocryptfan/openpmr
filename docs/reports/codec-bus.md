# codec-bus report

Job: `docs/briefs/codec-bus.md`, 29 Nov 2026. Branch `codec-bus` in both repositories. Running record.

## Commits

- Here: `firmware/codec` and `test/test_codec.c` (item 1): hash in the next commit's line below.

## Item 1: `firmware/codec` (done)

- `wm8731.[ch]`: a write is byte 1 = reg << 1 | value bit 8, byte 2 = value bits 0-7, to 7-bit 0x1A only. Registers 0-9 and 15; a value over 9 bits or any other register is refused before the bus. Shadow: the acknowledged value, the datasheet's reset values after an acknowledged reset, nothing known before one (the MCU can restart with the codec powered). A missing ACK is counted (`nacks`) and makes the register unknown (a reset's NACK: all ten); a held bus is counted (`busy`) and changes nothing.
- `codec_bus.[ch]`: `i2c_hold` watches the bus hooks: held from the first line we pull low (START, data, a recovery clock) until a STOP (SDA rising with SCL high). Every softi2c user goes through the hooks, so none claims the bus. `wm8731_softi2c_write`: refuses any address but 0x1A, claims the bus with interrupts off (BUSY when held), BUSY too when SDA reads low (a stuck part: the foreground's recovery, not ours), then `softi2c_write`, so softi2c's EEPROM rule covers every codec write. No retry.
- Tests (`make -C firmware test`, `test_codec`): seven encodings; 0x200 and 0xFFFF refused; registers 10-14 and 16-255 refused with no bus call; every register x value 0-0x3FF: 11 x 512 calls, all to 0x1A; the shadow after UHSDR's start-up sequence, after BUSY, after a NACK and a NACKed reset. On a wire model decoded from the hooks: START 0x34 0x0D 0x62 STOP for (6, 0x162); a missing part gives one NACK, a STOP, no retry; 0x54 and 0x1B refused with no hook call; held at every clock of an EEPROM write-then-read and an expander write, free after. An interrupt's codec write at each of 399 points of an EEPROM read: BUSY with no hook call while held, sent whole as its own frame only before the START or after the STOP; the foreground's bytes unchanged. A stuck bus (SDA low 4 clocks): no interrupt write while the wire is busy.
- Mutations (run once, not committed, on the file before the SDA-low check): claim removed: 776 failures; SCL low not marking held: 22 (3 at the base). Clearing on any SDA-high with SCL high (no edge): only the stuck case fails; on an idle wire it is equivalent.

## Next

Item 2: the fork glue (`pmr171_expander_glue.c` hooks call `i2c_hold`, `Pmr171Codec_*`), `codec.c` under `PMR171_BOARD`.
