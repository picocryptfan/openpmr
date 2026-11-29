# spi4-pll: the receive LO on SPI4

Job `spi4-pll`, brief `docs/briefs/spi4-pll.md`. Image traced: the SWD backup's app (offset `0x20000`, linked `0x08020000`), with `ana.py` run from a job folder whose `vendor/PMR-171/FW-NEW.bin` is that app (keys.md § Next has no instructions for this; done this way instead).

## Findings (stock image)

- Table `0x24000ca4`: initialised data. The reset handler copies `0x24000000`-`0x24001e48` from flash `0x08131638`; the only code that reads the table is `0x0806b7f8`, and nothing writes to it by address. High.
  Each entry has six 32-bit words: lower bound in MHz, path code, HF offset flag, HF flag, ratio M, and one word the tune routine never reads (unknown). Search: the last entry whose bound <= f; a path code < 0 ends the table (bound 2400 MHz).
  Ranges (MHz, path, M): 0-12, 12-30, 30-64 (1, 16, HF offset on); 64-108 (2, 32); 108-250 and 250-330 (4, 16); 330-960 (8, 4); 960-2400 (16, 2). High.
- Tune `0x0806bed4` -> `0x0806b7f8` then `0x0806bb44`. f_lo = f + 132 MHz (path 1 with the offset flag set, so 0-64 MHz) + the IQ conversion offset (`0x08032fd4`: UHSDR iq mode 1..4 -> +6, -6, +12, -12 kHz). VCO = f_lo x M. N = VCO / 88 MHz; DEN = 88 MHz / (10 kHz x M); NUM = (VCO mod 88 MHz) / (10 kHz x M); FRAC2 = 4096 x the rest (float32 in the stock); DEN and NUM divided by ceil(DEN/4095), rounded (only M = 2). High for the arithmetic; the chip's meaning of each field is inferred. 
  Words (register in bits 0-3): R0 = path one-hot (path << 4) | HF bits (flag << 9, flag << 11) | 0x3400 | obj[0x23] << 14 | 0x20000; R5 = 0x280005 | DEN << 4; R2 = 2 | NUM << 4 | (N & 63) << 16; R3 = 3 | FRAC2 << 4. Order R0, R5, R2, R3, then R1 (gain word, below) and the fixed 0x2001f6. 10 us between words. No read-back, no lock-detect (SPI4 is transmit-only). High.
- Word writer `0x0806b7ac`: PB10 low, 1 us, 3 bytes (HAL transmit, MSB first), 1 us, PB10 high, 10 us. Delay `0x08093c88` is a SysTick microsecond wait. High.
- R1 (`0x0806bb44`, set by `0x0806bba4` from settings byte `+0x1d`, clipped to 102): 0x14001 | g << 4 with g = 102 - v (v > 42), 78 - v plus bits 10-11 and 13 (18 < v <= 42), 59 - v plus bits 10-13 (v <= 18). Looks like a gain control. Medium.
- Start-up `0x0806bc00`: obj `0x2405d208` filled (frequency from `0x24016f94`, byte `+0x23` = 0), R1 base 0x014001 sent 14 times 10 ms apart, one tune, then R1 + 0x2001f6 twice. High.
- SPI4 (`0x080301a0`): master, one line (half duplex, transmit), 8-bit, mode 0, software select, prescaler 16, MSB first, no CRC. Users of the handle: its init, its IRQ handler and the word writer only: nothing else shares SPI4. High. So pin-map's guess of a panel on SPI4 does not hold.
- Expander 4 `0x0806bc70` (handle `0x24000b30`): no delays in it. Pins 9-12 from a second table `0x24000d7c` (bounds 12, 30, 60, 108, 240, 960, 1675 MHz, case 0-6, coded through the model setting `+0x5cf`); then pins 15, 7, 8 = 0, 1, 0 in receive and 1, 0, 1 in transmit. Pins 15 and 8 are TX-side, so the sequence is left out. High.
- Flags: `0x24016f8c` = 1 when bytes 0, 8 and `0x14` of `0x2400dd04` are all nonzero, cleared on each TX state change (`0x08047040`-`0x0804705e`); what sets those bytes is not traced. `0x2405e1ec[1]` = 1 in `0x08072aec` (after path switches `0x0806d418(0, 0)` and `(4, 1)`), 0 in `0x080462cc` (the reverse); both reached from `0x080462a0`, under the UI routine `0x0803a790`. Medium.
- Part: unknown. Fractional-N, 88 MHz comparison, 12-bit modulus plus a 12-bit second fraction, VCO about 1.3-5.3 GHz, a one-hot output path field, a gain register. Not Si4112/Si4133 (integer-N, no fraction registers), not ADF41xx (2-3 control bits), not LMX257x/LMX259x (address in the top byte), not ADF435x/MAX287x (32-bit words). Low.

## Done

- `aeb1f04` `firmware/spipll/`: words for a tune frequency from the PMR-171 plan (our table), refused at 2400 MHz and above; `test_spipll` decodes each word set back to the LO (range edges, one inside each range, 3 refusals, gain word). New test, so it fails without the module.

## Next

Fork driver: SPI4 and PB10 set-up, start-up words, receive tune hook.
