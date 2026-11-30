# settings-tx: OUT-BAND-EN recall rule and VOX on USB audio

Brief: `docs/briefs/settings-tx.md`. Budget 50 calls, all used; checks incomplete (see Checks, Next).

## Commits

- Here (`settings-tx`): `0e98925` firmware/vox and firmware/bandpull with host tests; `27568b9` docs/stock-firmware.md (two cells); report commits.
- Fork (`settings-tx`): `fecf4d5b` glue, ids, menus, hooks; `ec2b17a9` drop `<stdbool.h>` from the glue header (it turned UHSDR's `bool` into `_Bool` and broke 7 calls in ui_menu.c); `d66f9822` menu label BAND-PULL.

## Items

1. Band-recall rule: `firmware/bandpull/bandpull_apply` (band = [start, start+size], edges kept; outside goes to start + 3 kHz, or the top of a band under 3 kHz wide). Test `test/test_bandpull.c`: inside, below, above, another band, both edges, rule off, no edges. Fork: `Pmr171BandPull_Band` in `UiDriver_SelectBandMemory` with UHSDR's own `RadioManagement_GetBandInfo` (the generic band is left alone); `Pmr171BandPull_Recall` in the channel recall (`pmr171_chanui_glue.c`): a frequency in no ham band goes to the current band's start + 3 kHz; the split TX frequency is not moved. No TX code touched.
2. `firmware/vox`: 50-packet average of each packet's peak as 0-100 % of full scale; keys over the threshold (0 off), releases 50 ticks (0.5 s at the 10 ms tick) at or under it; a stream with no packet for 5 ticks counts as silent. Test `test/test_vox.c`: threshold both ways, hang, no key with another source / at 0 / VOX off; release when VOX goes off, the source leaves USB, USB drops or the stream stops while keyed; a refused key-up is asked once and not retried until the level falls; a trip or the TX timer clears the request; another path's TX is left alone. Both new tests pass.
3. Fork glue `drivers/pmr171/pmr171_vox_glue.[ch]`: `Pmr171Vox_Tick` runs in the main loop's 10 ms SysTick block, just before `RadioManagement_HandlePttOnOff`. The USB interrupt only counts packets (`out_pkt_count++` in `usbd_audio_if.c`); the level is read from the main loop (`UsbdAudio_OutRecent`, the newest 96 samples). USB up = device configured and the audio interface not inactive. TX source = `TX_AUDIO_DIG` or `TX_AUDIO_DIGIQ`.
   - How a VOX request reaches the TX check: VOX_KEY calls `RadioManagement_Request_TxOn` (only if `RadioManagement_IsTxDisabled()` is false, as CAT TX does); the PTT handler then calls `RadioManagement_SwitchTxRx`, whose PMR-171 block runs `Pmr171TxPolicy_KeyUp` (hardware bound, TX lock, region lock) and `Pmr171TxProtect_KeyUp`. Under `-DPMR171_RX_ONLY`, `Request_TxOn` refuses it (`Pmr171TxPolicy_RxOnlyRefuse`). A refusal, trip or TOT leaves the radio in RX with no request pending; VOX sees that next tick and drops its request, locked until the level falls. VOX holds TX in the PTT release logic as CAT does, except when `ts.tx_stop_req` is set.
   - Gap: no host test compiles the glue under `-DPMR171_RX_ONLY`; `test_vox` shows the refused path with a fake radio that refuses every key-up, and the RX-only image builds (rc 0).
4. `docs/stock-firmware.md`: one sentence each in the OUT-BAND-EN and VOX_EN rows.

## Config ids and defaults (under `PMR171_BOARD && PMR171_CAT`, SET menu group)

- 505 `EEPROM_PMR171_BAND_PULL`, menu BAND-PULL, 0-1, default 0 (keep). Named BAND-PULL, not OUT-BAND-EN: the stock's OUT-BAND-EN on means keep (stock-firmware.md row), so ours is the same rule the other way round.
- 506 `EEPROM_PMR171_VOX_EN`, 0-1, default 0 (off).
- 507 `EEPROM_PMR171_VOX_THRESHOLD`, 0-100, default 50. settings-trace-5 gives no default, so 50 per the brief; but `docs/stock-firmware.md` lists 1 (code) on the stock's own scale ((n + 4) × 10 of a byte). Ours is % of full-scale peak, where 1 would key on noise. Owner's call.
- 508-512 unused. `EEPROM_FIRST_UNUSED` unchanged (523).
- Differs from the stock: ours keys on the level only, not when the stream merely runs.

## Checks

- `firmware-pmr171` on `ec2b17a9`: rc 0, 37 warnings, layout, EEPROM, pins, SAI ok. `firmware-pmr171-rx` and `firmware-pmr171-negtest` (started on `ec2b17a9`, during `d66f9822`): rc 0, 37 warnings, negative tests ok. `d66f9822` changes one menu string only; not rebuilt.
- pytest in `pmr171/`: 32 passed. panelsim: 0 new warnings, "2/5 scenes pass" (not compared with the base).
- Not finished: `make -C firmware check test` cut off by my 230 s timeout while the builds ran (test_vox and test_bandpull ok, no FAIL before the cut-off); `make -C firmware hamlib` cut off at 60 s; web tests not run.

## Device run would confirm

1. BAND-PULL off: a band change and a channel recall keep a frequency outside the band; on: it goes to the band start + 3 kHz.
2. With the owner at the radio, on their antenna or a dummy load: VOX keys on USB audio over the threshold, drops about 0.5 s after it stops, and does nothing with TX lock on or the source not USB.

## Next

Exact next step: with no build running, `timeout 900 make -C firmware check test` and `make -C firmware hamlib`, the web tests (`web/test`), and panelsim's 2/5 against the base; then `tools/build-uhsdr.sh firmware-pmr171` on `d66f9822`.
