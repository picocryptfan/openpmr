# rx-keys: the DSP key, settings kept over a power-off, and mode by band

Agent: pmr171-dev, Opus high (code that runs on the radio, and its settings store). Call budget 45, hard (room for the checks run): about 8 for reading, 22 for code and tests, 6 for the checks, the last 9 for the plan and the report. Items are in priority order: if calls run short, the last ones go undone. Written 1 Dec 2026 16:40 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master` and fork `pmr171` with `rx-spectrum` merged. `rx-waterfall` runs beside you on the spectrum, waterfall, panel driver and audio interrupt: leave those to it.

## Why

Image I (fork `d388ab53`) on the radio since 16:25 UTC. The owner, about 16:31 UTC: "DSP is not doing anything . but all the other buttons you told me to test work." The `key-code` read at 16:33 had code 2 among the codes seen, the only one `firmware/keys/keys_map.c` doesn't name (matrix line 3, line 5): the owner pressed DSP, so code 2 is DSP (likely). `uk_key_of_code` in `firmware/uikeys/uikeys.c` has no case for it, so the DSP key reaches nothing, though `UK_DSP` and its panel exist. `diag` at 16:25:34 (`~/Work/pmr171-re/swd/runs/20261201T162534Z-diag-image-i-later.txt`) read the config store as 0x05, UHSDR's error state: settings aren't kept over a power-off.

## Read only

- `docs/reports/rx-sound.md` (the loader change, `mv_cfg_has_record`), `docs/reports/store-h7.md` and `docs/briefs/store-h7.md` (our flash store on the H7), `docs/reports/ui-panels.md` (the DSP panel).
- `firmware/keys/keys_map.c`, `firmware/uikeys/uikeys.c` (`uk_key_of_code`), `firmware/test/test_uikeys.c`.
- In the fork, by search: where `ts.configstore_in_use` is set (UHSDR's `CONFIGSTORE_IN_USE_*`), the serial EEPROM's detection and our guard against writing it (`eeprom-guard`), the flash store's sectors under `PMR171_BOARD`.
- `tools/swd/run.py`: `STORE_NAMES` and where `diag` reads the store byte.
- `docs/stock-firmware.md`: search mode, band.

## What to do

1. **The DSP key:** code 2 named "DSP" (likely) in `keys_map.c`, a case in `uk_key_of_code`, a host test that code 2 reaches `UK_DSP` and opens its panel. Then the rest, from the owner's taps in order at 16:44-16:46 UTC (`key-code` polled, `~/Work/pmr171-re/swd/runs/20261201T1644*`): SPLIT code 9, R/X code 5, A/B code 12, `.` code 29, each named (likely) and routed to its `UK_` key the same way. A/B has no `UK_` key yet: give it the stock's job from `docs/stock-firmware.md` (search A/B, VFO), or say in Next what's missing.
   - Power's tap logged no key event: find how the Power key reaches `uikeys` (`UK_PWR`: short the meter, long power-off), if at all, and make its short press reach `UK_PWR` without changing the power-off path's timing; if that path is risky, Next.
   - Each tap logged a short press, then a long press of the same code about 3 s later. `keys_step` sends one or the other, so either the owner held the key after the tap, or the line reads held again after the release (a stuck or ghosting matrix line). Say which the code allows, add a host test that one tap gives one short and no long, and a `diag` or `key-code` field that settles it on the radio (for example the press's held time).
2. **Settings kept over a power-off:** find why the store is 0x05 on the radio: which check sets it, and whether it's a fault or a guard doing its job (the serial EEPROM must never be written). Then:
   - If the fix is in the choice of store (the flash store not selected, a detection that fails, a flag), fix it with a host test, so the flash store is used.
   - If the fix needs a new flash write path, or writes to sectors other than those `store-h7` set, don't write it: put the plan in the report for an Opus xhigh review.
   - Either way, never the serial EEPROM, never flash sectors 0, 14 or 15, and the channels' sectors 12-13 untouched.
   - Add whatever one `diag` read needs to show the store chosen and the last save's result.
3. **Mode by band** (`docs/briefs/rx-sound.md` item 5): when the band list or a typed frequency changes band, the mode the stock picks there; where `docs/stock-firmware.md` says nothing, LSB below 10 MHz, USB above, FM on 2 m and 70 cm. A mode the owner sets on a band is kept for that band (UHSDR's band memory) once item 2 keeps settings. Host test.
4. **Plan** in `docs/device-runs.md`: after the next flash, DSP opens its panel; a setting changed, the radio off and on, the setting still there, with a `diag` read before and after; the band list to 40 m, 20 m, 2 m, each mode as item 3 says.
5. **Report** `docs/reports/rx-keys.md`, at most 35 lines: each item with its commits and tests, the store's cause, the warnings, Next.

## Leave alone

No device calls. `ui_spectrum.c`, the panel driver, the audio driver and `tools/panelsim/` (`rx-waterfall`'s). No TX path, `firmware/txpolicy/`, `firmware/expander/`. Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then find its pid with `pgrep -n -f 'job-checks.sh \.'` (not `$!`, which is setsid's) and wait on it in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). Builds queue behind `rx-waterfall`'s: if they are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass; panelsim 9/9.

## Done when

Branch `rx-keys` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
