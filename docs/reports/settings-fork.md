# settings-fork: the stock's lights, fan, sleep and key beep as settings

Brief `docs/briefs/settings-fork.md`. No device, no `openocd`, no flashing.

## Commits

- Here (`settings-fork`): `0ec8998` lights module and tests, import-table test; `fb195df`, `0bfc338` lights without stdbool (UHSDR's menu code has its own bool: the first fork build failed 7 errors on it); `e7463a7` hardware-reference lines; this report.
- Fork (`settings-fork`): `c435fd70` ids, menu group, glue, AUTO-SLEEP, KEY-VOLUME.

## Items

1. `firmware/lights` (`test_lights`): the 6-level table (16, 12, 8, 4, 2, 1 of 16, spread as UHSDR's own dimming table), the fan rule (on at or above FAN-EN-TEMP, off below it less 1 degC, both ways tested), FAN-AUTO levels (t-30)/10 capped at 3 as pattern row 3 - level, unknown temperature runs it full; board table keyed by model id and variant (the PMR-171 row takes every model for now). `test_eepromcal` checks the import table takes none of stock ids 34, 39, 44, 68, 69.
2. Config ids used: 495 KEY-LED, 496 LED_BRIGHTNESS, 497 BACKLIGHT (into UHSDR's `ts.lcd_backlight_brightness`, which had no id), 498 FAN-EN-TEMP, 499 FAN-AUTO; 500-504 unused. Menu group 12 "PMR-171 Lights and Fan", items after the Bluetooth ones, so MENU_READ, SET_VALUE and SET_STEP reach them through the generic walk. Levels shown as the stock does (5 - stored, 5 brightest).
3. Drivers (`pmr171_lights_glue.c`): tick = the audio interrupt's 1500 Hz, where UHSDR already dims PD2; 16 steps give 93.75 Hz at the dimmest level, 187.5 Hz or more at the others: no visible flicker. Brief said a main-loop tick; the main loop's 10 ms clock would give 6 Hz, a visible flicker, so the code's existing tick wins. PD2 stays UHSDR's (blanking forces it off). PB9 lit in receive only (stock: PB9 low in TX). PG12 added to the full allow-list and set up only by the glue. Fan rule once a second from `Pmr171Meters_PaTempC` (merged). KEY-LED: which expander holds pin 14 is not traced, so its driver is left out; the setting is stored only. (Later: row 1, driven since `key-light`, `docs/reports/key-light.md`.)
4. AUTO-SLEEP: UHSDR's id 177, 0-15, menu default 8, 10 s per unit (timer x1000 centiseconds), shown as seconds. KEY-VOLUME: MAX_BEEP_LOUDNESS 20 on the PMR-171; the beep flag follows the volume at every load (UHSDR's menu already sets it on change). DBM_EN: UHSDR's dBm display, off/dBm/dBm-Hz; its "dBm" is the stock's ON, label left as is.
5. `docs/hardware-reference.md`: PD2, PB9, PG12 lines.

## Checks (here `e7463a7` + this report, fork `c435fd70`)

- Builds: firmware-pmr171, -rx, -negtest rc 0, warnings 37 each; layout, EEPROM and pin checks ok (PG12 now touched, allowed).
- Host: test rc=0 panelsim rc=1 web rc=0 ; FAIL lines 0. Panelsim: 2/5 scenes pass. Web: ℹ pass 31 ℹ fail 0 . The first `make test` run hit my 280 s cap while two builds ran; the rerun alone is the one counted.

## Open

- UHSDR's separate Key Beep on/off item can still turn the beep off with the volume above 0 until the next load.
- Conflict: hardware-reference lists EXTI line 12 on PG12 as an interrupt input; pin-map and settings-trace show PG12 set up as an output and written by the fan code. A device run should confirm before PG12 is driven.

## What a device run would confirm

1. Each BACKLIGHT and LED_BRIGHTNESS level dims PD2 and PB9 visibly, no flicker. 2. The fan starts at FAN-EN-TEMP and stops 2 degC below, and runs with no reading. 3. The screen blanks after AUTO-SLEEP x 10 s. 4. PG12 is the fan and nothing else.

## Next

Coordinator: review and merge (fork first). Later: trace KEY-LED's expander, then add its driver.
