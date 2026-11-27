# cat-glue: the PMR-171 CAT and channel modules inside the UHSDR fork

Brief: `docs/briefs/cat-glue.md`. Done 27 Nov 2026. No device, no `openocd`, no push (no remotes).

## Commits

- `uhsdr/` branch `pmr171`: `a69ee964` adds `drivers/pmr171/pmr171_cat_glue.{c,h}`; `b5cfb621` adds the `PMR171_CAT` block to `mchf-eclipse/Makefile`.
- This repo, branch `bringup-h7`: `321cbd0` adds `tools/build-uhsdr.sh firmware-pmr171`; this report in its own commit after it.
- `firmware/cat` and `firmware/channel`: unchanged (no ARM build errors in them).

## How it fits

- Flag off: the Makefile block is skipped, so the build is upstream's (sizes and warnings identical to the baseline).
- Flag on (`CONFIGFLAGS` contains `-DPMR171_CAT`): `drivers/cat/cat_driver.c` (the FT-817 emulation) is dropped from `SRC`, and the glue plus `$(PMR171_FW)/cat/cat_{proto,dispatch,status}.c` and `$(PMR171_FW)/channel/channel_manager.c` are added; `PMR171_FW ?= ../../firmware`. Objects land next to those sources (gitignored `*.o`/`*.d`); the script cleans them at the end.
- The glue defines the same `CatDriver_*` exports as `cat_driver.h`, so no upstream C file changed: `CDC_Receive_FS` (USB interrupt) calls `CatDriver_InterfaceBufferAddData`, which fills a 512-byte ring; the main loop's `CatDriver_HandleProtocol` (`ui_driver.c:7365`) drains it into `cat_rx(..., CAT_IF_USB, ...)`. Replies go out through `CDC_Transmit_FS`, only while USB is configured. On USB disconnect the ring and parser are reset.
- `CatDriver_CatPttActive` (used by `cw_gen.c` and `radio_management.c`), `CatDriver_CWKeyPressed` (DTR) and the RTS PTT emulation behave as upstream's. `CatDriver_CloneOutStart`/`CloneInStart` (menu) return false: FT-817 clone mode does not exist here.
- UHSDR's `bool` is an `int` typedef (`uhsdr_types.h`); the modules use `<stdbool.h>`. The glue keeps the `int` type on the `cat_driver.h` exports (`uhsdr_bool`), which fixed the one build error.

## Hook mapping (`struct cat_radio_ops` has 14 hooks, not 16 as the brief says)

| hook | UHSDR side |
|---|---|
| `set_freq(a, b)` | active VFO: `df.tune_new` (minus the digital-IQ offset), applied by the main loop, the way the FT-817 driver does it; other VFO: `vfo[other].band[current].dial_value` |
| `set_mode(a, b)` | active VFO: `RadioManagement_SetDemodMode` + `UiDriver_UpdateDisplayAfterParamChange`, only if changed and `RadioManagement_IsApplicableDemodMode`; other VFO: `decod_mode` register |
| `set_ptt(tx)` | as upstream `CatDriver_CatEnableTX`: `RadioManagement_Request_TxOn` if not `IsTxDisabled`, else nothing; off: `Request_TxOff` |
| `select_vfo(b)` | `UiAction_ToggleVfoAB` if it differs |
| `set_split(on)` | `UiDriver_SetSplitMode` if it differs |
| `set_level` | `SPK_VOL` -> `ts.rx_gain[RX_AUDIO_SPKR].value`; `MIC_GAIN` -> `ts.tx_gain[TX_AUDIO_MIC]` (max 99, used at the next TX switch); `POWER_LEVEL` -> `RadioManagement_SetPowerLevel(ts.band, level)`; every other level ignored |
| `chan_read` / `chan_write` | `chan_read_wire` / `chan_write_wire` |
| `fill_status` | TX state, both VFOs' frequency and mode, RIT, high power (`PA_LEVEL_FULL`); the rest 0 |
| `set_band`, `fill_params`, `fill_meter`, `spectrum_enable`, `power_off` | NULL: the dispatcher then does nothing and sends no reply, as for an unsupported command |

Modes: USB, LSB, AM (and SAM out), NFM <-> FM, DIGI map both ways; CW maps to `CWR` when `ts.cw_lsb` is false and `CWL` when true (a guess from the names). WFM, PKT and DMR in are ignored.

## Stubbed (no UHSDR equivalent, or not wired yet)

- DMR, GPS, Bluetooth, LoRa, e-compass: status bits report off; DMR mode in is ignored; no DMR channel fields stored.
- Model identity: 0x27 is answered by the dispatcher itself (data 0), unchanged.
- Band 0x1D and the channel `band` field: the PMR-171 band numbers 1..13 are not documented, so not mapped (`band_from_hz` NULL).
- 0x2E params, 0x2D meter, 0x39 spectrum, 0x0C power off (UHSDR's power-down cleanup is `static` in `ui_driver.c`).
- Levels other than the three above (RF/IF gain, squelch, AGC, NR/NB, RIT/XIT set, CTCSS, filter...), status voltage, UTC, meters, filter, span.
- Channels: RAM only, 1000 x 32 bytes, empty at boot; `TODO(flash)` in `chan_ram_load`/`chan_ram_store`. No flash layout invented.

## Defaults I chose

- Power percent to UHSDR level: >= 90 FULL, >= 60 HIGH, >= 30 MEDIUM, >= 10 LOW, else MINIMAL. The power-level display may lag until the next UI refresh (`UiDriver_HandlePowerLevelChange` has no prototype in a header).
- The other VFO's frequency is stored in the current band's register even when it lies in another band (as `RadioManagement_ToggleVfoAB` reads it). No band check added or changed.
- RX ring 512 bytes, drained in 64-byte chunks.

## Checks (main `321cbd0`, uhsdr `b5cfb621`)

- `tools/build-uhsdr.sh both`: bootloader rc=0, 5 warnings; firmware rc=0, 40 warnings, 560,132 / 3,224 / 106,552 (text/data/bss): identical to the baseline.
- `tools/build-uhsdr.sh firmware-pmr171`: rc=0, links, 40 warnings, the same messages as upstream's (diffed), none from our files. Image 562,156 / 3,224 / 138,656 (+2,024 text, +32,104 bss, of which 32,000 is the channel store); vectors sp=0x2407fff8 reset=0x080602d9. No FT-817 symbols left in the ELF (5 upstream).
- `make -C firmware check test`: cores compile clean, all self-tests passed.

## Not done, and other notes

- Dependencies added: none. Permission changes: none. Device steps: none.
- Docs out of date: none found; the script's usage line documents the new target.
- TX gating untouched: no `CONFIG_TX_*`, PA limit or band-check change; PTT goes through `RadioManagement_Request_TxOn`.
- The glue has no host test; everything was checked by compile and link only. A PTT "up" (0x07 with 1) calls `Request_TxOff` even when CAT did not key, as the FT-817 driver's PTT off does.

## Next

1. Board support brief (linker, pins, bootloader), then a device run of the CAT path over USB with the owner's OK.
2. Map PMR-171 bands 1..13 and the remaining levels once `docs/hardware-reference.md` or the RE work documents them; fill 0x2E params.
3. Channel flash backing once the stock config-flash layout is known.
