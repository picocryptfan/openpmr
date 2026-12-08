# tx-drive: DAC1 as the stock starts it, the band split decoded, the TX-values refusal joined (8 Dec 2026)
Brief `docs/briefs/tx-drive.md`. Fork paths under `uhsdr/mchf-eclipse/`. No device, no key-up; the build still can't key (every band refused, the fill table below is empty).

## Items
1. **Refusal joined** (main `aa641303`, fork `f123d1c5`). `TXR_TX_NOT_KNOWN` after `TXR_NO_SWR` (`firmware/txrefuse/txrefuse.h`, text `txrefuse.c:40` "TX off: TX values not known", screen 0: the protection's strip already shows "NO TX: TX VALUES NOT KNOWN"); wire code 45 (32 + `TXPR_TX_NOT_KNOWN`); `radio_management.c:1261` sets `why`, so `Pmr171TxRefuse_Note` tells every link; the glue's own `Pmr171Oproto_TxRefused(TXP_RESULT_COUNT)` (code 17, "none named") went. `web/oproto.js` names 45; `docs/protocol.md` "33-45". Before: the merged tree didn't compile `txrefuse.c` (its static assert counted 13 protection reasons against 14).
2. **DAC1** (fork `50c81025`, main `4716998f`). The stock (`tools/stock-ana.sh`): `0x0802f404` = HAL init of DAC1, both channels no sample-and-hold, no trigger, output buffer on, external pin, factory trim; MSP `0x0802f46c`: DAC12 clock, PA4/PA5 analog, no pull; `0x0806cc20` (from the radio's start-up `0x0806d250`): start ch2, write 0, start ch1, write 0, 8-bit right-aligned (`HAL_DAC_SetValue` align 8). Ours: `main.c:166` `MX_DAC1_Init` on the PMR-171 too (not in the receive-only image), `dac.c:115` PA4/PA5 analog no pull, `uhsdr_board.c:133` `Board_Dac_Init`: both 0, then each on and 0 again. Pin check (`tools/check-pmr171-pins.py:87`): DAC12 clock only in `HAL_DAC_MspInit`, PA4/PA5 set up only there, only analog no pull, never written; all of it still fails with `--rx`. Negative test: the negtest image enables the DAC clock and sets PA5 up in `Board_InitMinimal`; `build-uhsdr.sh` requires both FAILs.
3. **Band split** (no code). `0x0806d1a0(1)`: `0x0804ee70()` 0 sets PB1, else PA9 (`0x0806d164`). `0x0804ee70` takes the band index of the TX frequency (`0x0804591c`: the active region list behind `.data` `0x240003e4`, 17 bands + 17 for none) and picks PA9 for index 12-13 when `ts+0x5bd` is neither 0 nor 4, else 11-15. The five lists (flash `0x08131a20`, 18 each): lists 1-3 index 11 = 26-28 MHz, 12 = 118-225, 13 = 300-520; lists 4-5 index 10 = 50-74, 11 = 74-118, 12 = 118-230 (118-134 in list 5), 13 = 400-520, 14-15 = 225/230-400. So below 74 MHz is PB1 and 118-225, 300-520 MHz PA9 in every list; 74-118 MHz, 225-300 MHz and any frequency outside the list (index 17: PB1) depend on `ts+0x5bd` and which list it picks. Not settled, `.vu_from_hz` stays unfilled: what settles it is a decode of the writers of `ts+0x5bd` and `0x240003e4` (the region pick), or keyed GPIOA/B ODR reads at a frequency in 74-118 MHz. One frequency can't hold the stock's rule; a fill of 118 MHz matches it only if our TX range never includes 74-118 or 225-300 MHz (not checked).
4. **The fill** (main `453f5af3`, fork `b61b4eb4`). `firmware/txswitch/txswitch.c:17-32`: each entry one `#define` line, first field 1 when known; `.known` and the values follow from them, with static asserts (roles 1 and 2, values 8-bit). DAC values are now the stock's 8-bit right-aligned (DHR8R1/2; the glue `pmr171_txswitch_glue.c:114` writes align 8), and step 10 ramps ch1 v>>2, v>>1, v as `0x0806cf28`, then ch2 (`0x0806cf58`). `test_txswitch_fill` builds the row with the six lines set by `-D` and checks HF and VHF/UHF keying (steps 4-6, then step 10) and the full unkey. The five ends of TX all reach that unkey through `SwitchTxRx(RX)` (tx-path); that routing has no host test.

| Entry | Line | Filled by (SWD, the owner keyed) |
|---|---|---|
| DAC roles | `:17` `1, <bias ch>, <drive ch>` | DOR1 `0x4000742c`, DOR2 `0x40007430` at two power settings: the one that moves is drive |
| HF DACs | `:20` `1, <bias>, <drive>` | HF SSB keyed: DHR8R1 `0x40007410`, DHR8R2 `0x4000741c` (or DORx >> 4) |
| VHF/UHF DACs | `:23` `1, <bias>, <drive>` | 2 m FM keyed, the same reads |
| Band split | `:26` `1, <Hz>u` | item 3 |
| Tuner codes | `:29` `1` | the exp 5/6 SWD check; build with `PMR171_TUNER_RELAYS` |
| Skip flag | `:32` `1` | `0x24033d80` reads 0 keyed |

## DAC writers
`Board_Dac_Init` (start-up, 0 only); `Board_SetPaBiasValue` `uhsdr_board.c:757` (both 0, 8-bit; nonzero ignored), called by `RadioManagement_DisablePaBias` (`radio_management.c:763`, every key-up and unkey), UHSDR's bias set (`:791`, nonzero: no write) and the trip's `Pmr171TxProtect_PaOff` (`pmr171_txprotect_glue.c:74`); the TX steps' `TXSW_OP_DAC` (`pmr171_txswitch_glue.c:114`: step 10, unkey 0). `AudioPA_Volume` (`codec.c:131`) stays compiled out on the PMR-171; `test_spkvol` has no DAC. `MX_DAC1_Init` writes no value.

## Tests (failed before, on the code taken out in a scratch copy)
`test_txrefuse`: old `txrefuse.c` doesn't compile (2 errors). `test_txswitch`: the old drive (no ramp) fails 2. `test_txswitch_fill`: the old `txswitch.c` (no fill lines) fails 9. Web: `oproto.test.js` asserts 45.

## Checks
CHECKS

## Next
NEXT
