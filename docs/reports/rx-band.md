# rx-band: the mode each band starts in

Job of 1 Dec 2026 (brief `docs/briefs/rx-band.md`). No device calls.

- `584f4de` (main): `uk_band_mode(model, a, hz)` in `firmware/uikeys`, rows keyed by model identity and variant A as `rxp_row` is: FM on 144-148 MHz and 420-450 MHz, LSB below 10 MHz, USB above. The stock's own per-band choice is not traced (`stock-firmware.md` gives only LSB after a settings reset), so these are the brief's defaults; the PMR-171's rows stand in for every model. Host test `test_band_mode` in `test_uikeys.c`: 40 m LSB, 20 m USB, 2 m FM, 70 cm FM, another model's stand-in, and a mode set on 20 m kept after a trip to 40 m (modelled on the band memory's load rule; the radio's own keeping is UHSDR's and is device step 2).
- `af5e00aa` (fork): the band list and a typed frequency (`UK_A_SET_BAND`, `UK_A_SET_FREQ`) now go through `band_to`, which uses UHSDR's band memory as its band keys do: the old band keeps the dial and mode heard there, the new band loads its own (`UiDriver_SelectBandMemory`). Not during TX; the general-coverage band has no memory. `UiReadSettingsBandMode` (`ui_configuration.c`) takes `Pmr171UiKeys_BandMode` as the default for a band the store holds nothing for, in place of LSB for all.
- Variant A: the band path's glue keeps it to itself, so the glue asks with any-A; every row is any-A today.
- Plan: `docs/device-runs.md`, "the mode each band starts in (rx-band)".

## Warnings
- UHSDR saves every band's memory at each settings save, LSB where none was set. A radio whose store was written by an earlier image so holds LSB on 2 m and 70 cm, and those bands keep it (the brief's rule: a saved mode wins) until a settings reset or FM is set there once. A one-time fix (treating a stored LSB at the band's stock start frequency as unset) would touch the store's read path: the owner's call.
- Tuning across a band edge with the dial does not change band memory (UHSDR's behaviour, unchanged): the band list after such a move saves that frequency and mode into the band last selected.

## Checks
On `0abc280` (main) and `af5e00aa` (fork), `tools/job-checks.sh` pid 2879021: firmware host tests rc=0 (`test_uikeys` 7094 checks, 0 failed, run alone on `584f4de`), panelsim rc=0. The swd tests and the builds (warnings, layout, EEPROM, pin and bool-order checks) were still running at hand-back, out of calls: the coordinator reads `build/job-checks.txt`.

## Next
Read the rest of pid 2879021's results; then the device run of the plan after the next flash. Owner: whether a stored LSB on 2 m and 70 cm from earlier images should give way to FM once (see Warnings).
