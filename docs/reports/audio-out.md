# audio-out report

Job: `docs/briefs/audio-out.md`, 29 Nov 2026. Branch `audio-out` in both repositories.

## Result

The brief's premise does not hold: the stock does have codec control. It runs UHSDR's mcHF WM8731 driver over the soft I2C bus (PH7/PH8) at write address 0x34. SVOL and HVOL are the codec's own headphone volume registers, not sample scaling. Items 2 and 3 as written (a sample-gain table in the SAI output) would build the wrong thing, so I stopped them for the coordinator (below). Item 1, item 4 and the adc.c warning fix are done.

## Commits

- Fork `2bf0506a`: `adc.c` `GPIO_InitStruct = {0}` where it is declared (the two `-Wmaybe-uninitialized` warnings).
- Here: docs commit (hardware-reference, pin-map) and this report; hashes in the hand-back.

## Findings (item 1)

Anchors are counted as in `docs/hardware-reference.md` (one, two).

- Codec bus (two anchors). `0x08035e68(h, reg, val)` builds byte 1 = reg << 1 | bit 8 of val, byte 2 = val & 0xFF, and calls `0x0806d974(h, 0x34, byte1, 1, &byte2)`. That is UHSDR's `Codec_WriteRegister` and `UhsdrHw_I2C_WriteRegister` with `CODEC_ADDRESS` 0x34. `0x0806d974` calls the HAL only when the handle's instance is I2C3 (`0x40005c00`). Otherwise it calls the soft writer `0x0805dd9c` (PH7/PH8). The handle `0x240020a4` is set by no I2C start-up we know of (board-chips: no hardware I2C). board-chips and audio-sai missed this path ("no codec writes").
- The register map matches UHSDR mcHF `codec.c` function for function (two anchors: the constants and the call shapes):
  - `0x08035e98` is the reset (register 15) and is called at start-up from `0x0803610c`.
  - `0x08035f58` is active (register 9, 0 then 1).
  - `0x08035f88` is the mic boost (register 4 = 0x15 when the mic gain `ts+0x138` > 50).
  - `0x08036144` is the DAC mute (register 5 = 8 to mute, 0 to unmute).
  - `0x080361d4` is the TX/RX switch (speaker to 0 and line out first; in RX register 4 = 0x12, register 6 = 0x62).
- SVOL (high). `0x08035fe8(v)`: register 2 (left headphone out) = min(v * 5, 80) + 0x2F, with the zero-cross bit. That is 5 dB per step: 0 is mute (0x2F), 16 is 0x7F (+6 dB). Above 16 it stays at 0x7F, so the SVOL limit of 8-30 adds nothing past 16. This is UHSDR's mcHF `Codec_VolumeSpkr` unchanged.
- HVOL (high). `0x080360c4(mode)`: register 3 (right headphone out) = HVOL + 0x2F, with no zero-cross and no both-channels bit. HVOL 50-80 gives 0x61-0x7F, -24 dB to +6 dB in 1 dB steps; the default 73 is -1 dB. In TX it writes 0 (mute) when `ts+0x1e2` bit 2 is set, or the frequency translate is on and the mode is not CW. This is UHSDR mcHF's `Codec_VolumeLineOut` with `lineout_gain` as HVOL.
- Slots (one anchor, from the register roles; the stock's sample writer is not traced). The left slot is the speaker (register 2) and the right slot is the handset (register 3). Both carry the same audio at two volumes, as on the mcHF.
- Sidetone and key beep: UHSDR's path. Both are mixed into the samples, and the sidetone level reaches register 2 through `Codec_VolumeSpkr` (UHSDR `codec.c` line 496). Not traced separately in the stock.
- Mute: the DAC mute (register 5) is cleared once at start-up (`0x08051b8c`, argument 0). It is also called from `0x08056270` (in `0x0805624c`, which also clears exp 0 bit 3; likely power-off, argument not read). In TX the stock does not mute the DAC: it zeroes register 2 and, by the rule above, register 3.
- Expander 0 bit 3 (facts high, meaning low). `0x0806d21c(mode)`: mode 1 sets the bit, mode 2 clears it, mode 0 writes exp 0's high byte through `0x0805ec58`.
  - It is cleared at start-up (`0x0802fd6c`, right after the expander start-up; `0x0806d280`) and at power-off (`0x0806d332`, before the halt loop).
  - It is set when SVOL is 4 or less or HVOL is 65 or less (rx-panels), and by the loop `0x0806d374` while `ts+0x5d7` is set.
  - It is not in the codec's TX/RX switch; other TX callers were not checked.
  - Guess: a speaker amplifier gain or shutdown pin. It is never set at start-up, so I would not drive it there; it joins no list.
- Headphone or handset detect input: unknown (not traced).
- Pins: no new MCU pin. The codec is a third device on PH7/PH8 (pin map updated). Exp 0 bit 3 is described in hardware-reference (expander table).

## What this means for our firmware (guess, from the part's documented reset state)

If a WM8731-class chip answers at 0x34, our image never writes it. It then stays inactive, with its outputs powered down and its DAC muted: no audio out, and maybe no ADC data in (the IQ input). Volume and mute would then work with no sample gain at all, by sending UHSDR's own register writes to the soft bus.

## Stopped: items 2 and 3, for the coordinator

The right change is: under `PMR171_BOARD`, `Codec_WriteRegister` sends to write address 0x34 through the existing expander bus glue (the bus also carries the calibration EEPROM at 0xA8, so it should be done as a reviewed job). `Codec_VolumeSpkr` then takes UHSDR's mcHF branch, as the stock does. No sample gain and no volume table are needed. `Codec_ReadyForIrqCall` must then check the soft bus is free. I did not make this change: it replaces the job the brief describes.

## Checks

All the checks below ran on fork `2bf0506a` and on this branch at `664319d`; `firmware/` is unchanged.

- `firmware-pmr171`: rc 0, 37 warnings (39 at the base: the two adc.c warnings are gone, no new ones). The layout and EEPROM checks pass. The pin check passes (42 pins, all on the allow-list). saicheck passes, 15 of 15 fields.
- `firmware-pmr171-negtest`: its pin check fails as it should, with 5 pin problems. `firmware-pmr171-boot`: rc 0, 4 warnings.
- `both`: bootloader 5 warnings; firmware 38, not the brief's 40. The struct is shared, so the upstream build loses the same two warnings. That is an inference: no adc.c warning is left in either log, and the base was not rebuilt to compare.
- `tools/pinmap/check.py`: 84/85 matched, pass; IDR reads 4/4, pass. `make -C firmware check test`: all suites pass. `make -C firmware hamlib`: 33 of 33 pass. panelsim: 5/5 scenes pass.

## SWD read list (a device run would confirm)

1. In RX, a read-only probe of 0x34 on PH7/PH8 is not possible over SWD alone. Instead: break at `0x08035e68` during start-up and log (reg, val) per call, plus the soft writer's ACK result (`0x0805dd9c` return).
2. The handle word `0x240020a4` (its instance) in RX.
3. Expander cache `0x24000b20` bit 3 at SVOL 2 and SVOL 16, and in TX.
4. Board photo: the codec's marking near the ADDAC label, and the speaker amplifier chip and its pins.

## Next

The coordinator decides the codec-bus job (above), then merges `audio-out`.
