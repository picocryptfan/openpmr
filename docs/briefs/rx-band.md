# rx-band: the mode each band starts in

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard (room for the checks run): about 6 for reading, 14 for code and tests, 6 for the checks, the last 4 for the plan and the report. Written 1 Dec 2026 18:00 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master` ff9ca9c, fork `pmr171` aad08d02. `rx-store` runs beside you on the flash store (`uhsdr_flash.c`): leave it alone.

## Why

`rx-keys` item 3 ran out of calls (`docs/reports/rx-keys.md` Next). Today the band list and a typed frequency change band but keep the old mode, so 2 m comes up in LSB.

## Read only

`docs/briefs/rx-sound.md` item 5 and `docs/reports/rx-keys.md` Next. `docs/stock-firmware.md`: search mode, band. In the fork, `mchf-eclipse/drivers/pmr171/pmr171_uikeys_glue.c` (`UK_A_SET_BAND`), UHSDR's band change (`RadioManagement_SetBand` or the like) and its band memory (`vfo` per band, the mode saved with it). `firmware/uikeys/uikeys.c`, `firmware/test/test_uikeys.c`.

## What to do

1. **Mode by band:** when the band list or a typed frequency moves to another band, the mode the stock picks there; where `docs/stock-firmware.md` says nothing, LSB below 10 MHz, USB above, FM on 2 m and 70 cm. A band the owner has used keeps the mode they last set there (UHSDR's band memory); the default applies only to a band with nothing saved. Any table goes keyed by model and board variant as the receive filters do, never hard-coded to the PMR-171. Host tests: 40 m LSB, 20 m USB, 2 m FM, 70 cm FM; a mode set on 20 m kept when coming back to 20 m.
2. **Plan** in `docs/device-runs.md`: after the next flash, the band list to 40 m, 20 m, 2 m and 70 cm, the mode shown at each, and a mode changed on 20 m kept after a trip to 40 m and back.
3. **Report** `docs/reports/rx-band.md`, at most 20 lines: commits and tests, the warnings, Next.

## Leave alone

No device calls. `uhsdr_flash.c` and the store (`rx-store`'s), the spectrum, panel and audio drivers. No TX path, `firmware/txpolicy/`, `firmware/expander/`. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid -w nohup tools/job-checks.sh . >/dev/null 2>&1 & echo $!` (that pid lives for the whole run; never find it with pgrep), then wait on it in one call: `timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running. If its builds are still queued after two waits, hand back with the pid; the coordinator finishes them. Warnings within `tools/warnings-baseline`, the layout, EEPROM, pin and bool-order checks pass, panelsim 9/9.

## Done when

Branch `rx-band` is pushed in both repositories with the checks passing. Hand back at most 6 lines.
