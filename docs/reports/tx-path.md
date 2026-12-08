# tx-path: the mic PTT read and the TX switching as the stock does them (8 Dec 2026)
Brief `docs/briefs/tx-path.md`; stock facts from `docs/reports/tx-static.md`. Fork paths under `uhsdr/mchf-eclipse/`. No device, no key-up. Brief vs code: the brief puts the switching in `Board_EnableTXSignalPath`, but `tools/check-pmr171-pins.py` lets PB1/PA9 be written only inside `RadioManagement_SwitchTxRx`, so the steps run there (inline) and `Board_EnableTXSignalPath` stays empty on the PMR-171.

## Items
1. **ptt-pin** (main `2b5d07ca` `99c2f768`; fork `084c8cfd`-`39dec1db`, `390b89c0`). `firmware/pttpin/pttpin.c`: model table (PMR-171, id 6, any variant: PG10 PTT, PC2, PB8), edge actions, release hold. Glue `drivers/pmr171/pmr171_pttpin_glue.c`: inputs, pull-up, EXTI falling, priority 14, one constant set-up per pin (allow-list `PMR171_FULL_PTT/KEY_DAH/KEY_DIT`, `pmr171_full_pins.h`). `src/uhsdr_main.c:81` routes each edge, `:481` sets the pins up once the model is loaded; `stm32h7xx_it.c:243-246` EXTI2, 9_5, 15_10; `uhsdr_board.c:864` "PTT held" = PG10 or PC2 low (stock `0x0806d1d4`). Press: `Pmr171Ptt_Press`, then `RadioManagement_Request_TxOn`; nothing switches before `SwitchTxRx`'s checks pass. PC2/PB8 act only in CW, RTTY, PSK, CW text; PB8 asks no TX in straight-key mode. Dit/dah: the stock's isn't decoded (`0x080378ec`, `0x08037a8c`), so PC2 is UHSDR's PTT/dah line (its straight key) and PB8 its dit; in those modes a PTT press also sends UHSDR's dah. Release `radio_management.c:1810`: the stock's 3 ticks in our ticks, `HAL_GetTick()/10` = 10 ms each; a press cancels. Not done: the stock's press gates `ts+0x454`, `ts+0x1e1` bit 3 (meaning not known).
2. **tx-switch** (main `6af7221e`; fork `390b89c0` `9db572f7`). `firmware/txswitch/txswitch.c`: the steps by band from a model table (`:14`). `radio_management.c:1240` refuses the key-up after every other check: new reason **`TXPR_TX_NOT_KNOWN`** ("NO TX: TX VALUES NOT KNOWN", `firmware/txprotect`; for tx-indicator's merge) via `Pmr171TxProtect_Refused`, `CatDriver_DropPtt`, `Pmr171Oproto_TxRefused(TXP_RESULT_COUNT)`. Order: steps 1-3 UHSDR's (`DisablePaBias`, now both DACs 0, `uhsdr_board.c:748`; `Codec_PrepareTx`; the muting count 2 and its wait = `ts+0x224`); 4-6 then LEDs (7) at `:1310`; 8, 9 UHSDR's; 10 at `:1364`. Unkey `:1347` on every end of TX (PTT release, keep-alive, link close, TX timer, SWR trip all reach `SwitchTxRx(RX)`): DACs 0, PB1, PA9, exp 2 bits 3-4 low, tuner 6 then 4. SWR trip: `Pmr171TxProtect_PaOff` drops DACs and exp 2 at once, PB1/PA9 at its `SwitchTxRx(RX)`. UHSDR's nonzero bias is ignored. DAC1 ch1: UHSDR's speaker volume on it (`codec.c:131`) is compiled out on the PMR-171 already; the speaker uses the codec's own volume (`Codec_VolumeSpkr`). Tuner codes (`pmr171_tuner_glue.c:106`) write only with `-DPMR171_TUNER_RELAYS`.
3. **Not known** (`txswitch.c:14`, PMR-171 row; a fill sets its bit in `.known`). Every band needs all but the other band's DAC values:

| Entry | Filled by | Goes in |
|---|---|---|
| DAC roles `TXSW_K_DAC_ROLES` | keyed DOR1 `0x4000742c`, DOR2 `0x40007430` at two power settings: the one that moves is drive | `.dac_bias_ch`, `.dac_drive_ch` |
| HF DACs `TXSW_K_DAC_HF` | keyed HF SSB, same reads (the stock scales a calibration byte by float factors, `0x08045f88`-`0x08046056`: no static value) | `.dac_bias/.dac_drive[TXSW_HF]` |
| VHF/UHF DACs `TXSW_K_DAC_VU` | keyed 2 m FM, same reads | `[TXSW_VU]` |
| Band split `TXSW_K_BAND_SPLIT` | static decode of `0x0806d1a0`, or GPIOA/B ODR keyed either side | `.vu_from_hz` |
| Tuner codes `TXSW_K_TUNER_SOURCE` | the exp 5/6 SWD check (HWR Tuner relays), caches `0x24000b20`-`3f` keyed | build with `PMR171_TUNER_RELAYS` |
| `0x24033d80` `TXSW_K_SKIP_FLAG` | its read on the sitting list | the bit (we never skip) |

Also gating: DAC1 isn't started (no `MX_DAC1_Init`; the pin check fails an image with the DAC clock on), so `hdac.Instance` NULL refuses too. Not gating: step 11's delays (UHSDR's muting instead), step 2's WM8731 writes, step 8 (not compared).

## Tests (host; each failed with its code taken out in a scratch copy)
`test_pttpin`: hold 0 (5 fail), no straight-key check (1), PC2 in every mode (1), no cancel (3). `test_txswitch`: key gate out (crash), drive gate out (6), steps 4/5 swapped (3), tuner codes always (2), VHF/UHF values not needed (2).

## Checks
Builds on main `01f5bc2e`, fork `51613f9f`: `firmware-pmr171` rc 0, 36 warnings, layout ok, bank 1 97,944 B free (floor 65,536), pins ok; `firmware-pmr171-rx` rc 0, 36 warnings, layout ok, bank 1 157,756 B free. ELF `build/flash/tx-path-51613f9f.elf` (9,269,528 B). The pin check gained two rules (`72ab8ee1`, `01f5bc2e`): the key lines may be set up as EXTI inputs in `Pmr171PttPin_Init` only, never written; `Pmr171TxSwitch_PinsInit` counts as TX switching. `node --test web/test/` 263 pass, 0 fail (main `72ab8ee1`; `web/` unchanged since). Panelsim at `72ab8ee1` failed to link (the new symbols); stubs added `e09ebbc8`, rerun: PANELSIM. `make check test`: MAKE.

## Next
NEXT
