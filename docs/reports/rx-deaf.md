# rx-deaf: the radio hears no stations on HF (3 Dec 2026)
Static reading only: our code at main f65c0bc9 / fork 4f130707, image AA's diag at 14.132 MHz (`20261203T161036Z-diag-settings-freeze`), the stock's tune records (`20261130T03*-tune-*`), `tools/stock-ana.sh callers`. No device, no code change.

## Stages at 14.074 MHz USB, ours beside the stock's
| stage | ours (image AA) | stock | how known |
|---|---|---|---|
| T/R and TX keys | exp 1 0x408e, PB1/PA9 not driven | exp 1 0x408e | AA diag; stock record 7.1 |
| **band select, exp 2 bits 3-4** | **0x1840: both low on every band; nothing writes them in receive** | **0x1848: bit 3 high at 7.1, 70, 145 MHz; bit 4 (0x1850) at 435, 1296** | records; the stock's frequency-set routine `0x08046fd4` calls the select routine `0x0806cfc4` (stock-ana callers); our `expander_rx_band` allows the move, no caller makes it |
| attenuator, preamp (exp 0 bits 8-15, exp 2 bits 11-13) | 0x4028, 0x18xx | 0x4028, 0x18xx | records equal; what each bit does is a guess |
| low-pass (exp 3) | 0x1c00, setting for 8-15 MHz | 0x1c03 at 7.1 | records; bits 0-1 are inputs (board-io), so the cache difference drives nothing |
| band-pass (exp 7 bits 0-9) | 0x0941 at 14.132 | not recorded at 14 MHz (0x08d0 at 7.1) | table from the stock's listing, `test_rfpath` |
| exp 4 band codes | 0x0680 (12-30 MHz row: 9-10 = 1 1, 11-12 = 0 0) | 0x1280 at 7.1 = our under-12 MHz row | `rfp_exp4.c` rows for A 2; record |
| LO words (SPI4) | 14.132 + 132 MHz, ratio 16, path 1, HF bits 9 and 11 | same rule (spi4-pll) | code, `test_spipll`; the stock record holds the object, not the words: no word compare |
| R1 gain | RFG 40 (default, store empty) | gain byte 0x1c (28) | AA diag "every setting at its default"; stock record; what R1 does is a guess |
| I/Q and translate | LO = dial - 12 kHz (last_hz 14,132,000 at dial 14.144) | mode offset 4 = -12 kHz | AA diag; stock record. Whether the 132 MHz IF inverts HF is not traced (it would mirror stations, not remove them) |
| codec | line in, +12 dB (0x1F), mic muted, 48 kHz | UHSDR's same driver | `codec.c:182-197`; audio-out |
| RF gain, AGC at start | RFG 40, AGC slow | RFG 28 on this unit | AA diag; stock record |
| S-meter | UHSDR's mcHF calibration, never set for this board | - | code: S5-S7 on bare noise only says noise reaches the codec |
| clocks | Si5351 CLK0 26, CLK1 22 MHz held from start-up (synth-match) | same | code. A wrong MCU clock would shift or garble signals, not remove them all |

## Causes, ranked
1. **Exp 2 bit 3 low in receive** (medium-high as a difference, medium as the cause). The only receive-time output that differs from the stock on the records. Named "VHF/UHF TX-side select" but held high by the stock in receive on every band up to 145 MHz, HF included: it reads as a path select (T/R route, antenna port or front-end supply) for everything up to 174 MHz. Both low may leave the receiver off the antenna on every band.
2. No antenna, or a cut antenna path outside the firmware (owner).
3. The 132 MHz IF stage: its own LO or switch, set by nothing traced (low).
4. R1 gain: ours 40, the stock's unit 28; its effect not known (low).

## SWD rows (read-only, no halt), then a quick test by the owner for each
1. `diag --label rx-14m074` on AA at 14.074 USB: exp 2 0x1840 confirms cause 1 is live; band path last apply 0 at 14,062,000.
2. With the stock on the radio next: `tune --label 14-074`, `tune --label 3-5`, `tune --label 28-5`: exp 2 bit 3 and exp 7 on HF, against our 0x1840 and 0x0941.
3. Ours: `pmr171_rfg` and the PLL glue's `last_hz` by ELF symbol (RFG and LO).
- Cause 1 and 2: antenna off, then on, at 14.074: the noise floor rises with it = the antenna reaches the receiver (then cause 1 is ruled out); no change = path cut. Also VHF: 162.400-162.550 MHz weather FM silent too fits cause 1 (both ranges sit under bit 3).
- Cause 3: CHU on 7.850 or 14.670 MHz USB, ticks every second: heard on VHF but not HF points at the IF stage.
- Cause 4: RF gain 0 then 100: the floor moves = R1 acts; then 28 to match the stock.

## Fix
None. The difference is certain, but the bit is TX-side ("confirm by SWD before driving", hardware-reference), and a fix needs the coordinator's call: drive exp 2 bits 3-4 in receive from `pmr171_rx_after_lo` as the stock's frequency set does (bit 3 up to 174 MHz, bit 4 above, at most one, mask 0x0018, after the trace of `0x0806cfc4`'s receive edge and variant B 3's 4-bit code).

## Next
Owner: the antenna off/on test. Coordinator: SWD row 1, then decide the exp 2 fix; trace `0x0806cfc4` with `stock-ana.sh around` first.
