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

- Here `aeb1f04` `firmware/spipll/`: the six words for a tune frequency from the PMR-171 plan (our table, our integer arithmetic: exact where the stock uses float32), refused at 2400 MHz and above with nothing to send. `test_spipll` (new, so it fails without the module) decodes each word set back to the LO: every range edge and the hertz below it, ten inside, three refusals, the gain word's three bands.
- Fork `88de17cf`, `66769036`, `9e3bb4d8` (`pmr171_pll_glue.c/.h`): SPI4 as the stock (master, one line, 8-bit, mode 0, MSB first, soft select, prescaler picked so SCK <= 3 MHz from APB2, which feeds SPI4 here), PB10 high then output, PE2/PE6 AF5 pull-down; start-up R1 0x014001 x14 at 10 ms. Hook `pmr171_pll_tune` (radio_management.c, beside the filter switch) tunes on each receive frequency change with UHSDR's tune frequency (dial + IQ offset + CW offset + RIT, as the stock adds them), never when `txrx_mode` is TX. Allow-list gains exactly PE2, PE6, PB10 (`PMR171_FULL_PLL_*`; PB10 not a `*_SEL` entry, since it goes low per word).
- Docs `a8d2f1b`: `docs/hardware-reference.md` new section "SPI4 PLL: the receive LO", chip row, SPI4 row, expander 4 row; `docs/pin-map.md` rows 40, 49 (the panel-on-SPI4 guess dropped: SPI4's handle has one user), PB10.

## The LO plan and what the fork tunes

- LO = tune frequency, + 132 MHz below 64 MHz (so HF goes to a 132 MHz IF; 132 = 6 x 22 MHz, CLK1). VCO = LO x ratio. Whether the chip's output really is VCO / ratio at the mixer is inferred from the arithmetic (10 kHz LO steps come out exact only that way): medium.
- UHSDR's tuning limits are unchanged (the Si5351 driver still sets them and is still UHSDR's `osc`); the PLL is tuned beside it, so the Si5351 and its receive state are untouched.
- Left as stock defaults or chosen: gain setting 102 (R1 = 0x014001; the stock's default for settings `+0x1d` is not traced); R0 bit 14 = 0 (the stock's start-up value of obj `+0x23`; its other writers not traced). Range picked on the tune frequency, not the dial (the stock picks on the dial and adds the IQ offset after: differs only within 12 kHz of a range edge). Start-up: our first tune comes with UHSDR's first frequency change, not between the R1 words and the two R1/R6 pairs as the stock does.

## Left out

- Expander 4 (`0x0806bc70`): pins 15 and 8 go high in TX, so the whole step is left out (brief). Pins 9-12 (band code) and 7 (receive high) would be safe alone; a later job can drive those through `expander_set` once the coordinator agrees to split it.
- The flags' sources (`0x2400dd04` bytes, the UI path that sets `0x2405e1ec[1]`) and the second tune call `0x08047080` (taken when `0x2405e1ec[1]` is set): not driven; our hook tunes on every receive change.
- The BK4819 and transmit: untouched.

## What an SWD read or photo would settle

1. Photo: the SPI4 chip's marking (beside PB10, a VCO or a wideband receiver part), and where its output goes (a mixer or a quadrature divider).
2. SWD in receive at 7.1, 145 and 435 MHz: obj `0x2405d208` (bytes `+0x20`, `+0x23`, words `+0x04`-`+0x1c`), settings `+0x1d` (gain), `0x24016f8c`, `0x2405e1ec[1]`, `0x2400dd04` bytes 0, 8, `0x14`; compare the six words with ours.

## Checks (fork `9e3bb4d8`, here `aeb1f04` for the modules)

- `make -C firmware check test`: exit 0, 9 suites pass, `spipll: ok (0 failures)`. `both`: bootloader rc 0, 5 warnings; firmware rc 0, 40 warnings. panelsim 5/5 scenes, 0 new warnings; `tools/pinmap/check.py` 84/85 (pass).
- `firmware-pmr171` rc 0, 37 warnings, layout, EEPROM, full pins (38 pins, PB10 PE2 PE6 among them), saicheck pass; negtest rc 0 and its pin check fails as it should (3 problems, PA9/PG4, PD4); boot rc 0, 4 warnings, 11 pins.

## Next

Coordinator: merge `spi4-pll` here (`master`) and in the fork (`pmr171`). Then, with the owner's OK and device hours, the SWD read above; a later job may drive expander 4 pins 7 and 9-12.
