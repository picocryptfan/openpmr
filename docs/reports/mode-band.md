# mode-band report

Brief: `docs/briefs/mode-band.md`. Branch `mode-band` in both repositories.

## Items

1. **The mode.** Main e8c81da: an air-band row (118-137 MHz, AM) in `uk_bmode_rows`, `UK_BM_AM`. Fork 51b4230a: `Pmr171UiKeys_BandMode` maps it to `DEMOD_AM`; `band_to` now saves the old band's mode on any move off it (before, only band to band: CW on 20 m was lost through general coverage), and entering the air band from outside it sets AM (general coverage has no band memory). LSB below 10 MHz, USB above, FM on 2 m and 70 cm were already in place (rx-band). The MODE press list is not consulted.
2. **Tests** (e8c81da, `test_uikeys.c` `test_band_mode`): 40 m LSB, 20 m USB, 2 m FM, the air band and its edges AM; CW on 20 m, out to the air band (AM) and back: CW; typed 21074, 3700, 145500 give USB, LSB, FM on new bands, typed 14200 and 7100 give the kept modes. Before the fix the AM checks did not compile. The memory steps are modelled in the test as `band_to` does them (the glue is not host-built); the entry path and the defaults are the real code.
3. **Plan:** `docs/device-runs.md`, "Plan: mode-band".

## Where the band memory lives

- RAM: `vfo[VFO_A|VFO_B].band[i]` (`decod_mode`, `digital_mode`, `dial_value`), per VFO, by UHSDR band index. `band_to` (glue) and `UiDriver_ChangeBand` write the old band's entry on a change; `UiDriver_SelectBandMemory` loads the new one.
- Store: `UiReadSettingsBandMode` (`ui_configuration.c`) reads variable `band_mode + i` at power-on; `UiWriteSettingsBandMode` writes it in `UiConfiguration_SaveEepromValues`, called at power-off with settings saved (`ui_driver.c` 5035, 5085). Store code unchanged.
- "Not used yet": no flag. A band whose variable the store does not hold gets `Pmr171UiKeys_BandMode` as its default at power-on. After the first save every band holds a value, so a later change to the default rows does not reach bands already saved, and a store saved by an image before rx-band holds LSB on every band.
- The air band is not a UHSDR band: no memory, AM on each entry, the operator's mode kept while staying inside it.

## Choices

- `docs/stock-firmware.md` gives only the manual's convention (LSB below 7 MHz, USB above 14, FM above 28): not a traced pick, so the brief's fallback holds (6 m and 10 m USB).
- No ARM build (the coordinator builds); the glue change is not compiled here.

## Checks (main e8c81da, fork 51b4230a)

`test_uikeys`: "uikeys: 7214 checks, 0 failed". `test_uimodes`: "test_uimodes: 107 checks, 0 failed".

## Next

ARM build of fork 51b4230a with main e8c81da, then the plan's rows after the next flash. Not checked: whether `diag` prints the mode; the plan reads it from the screen.
