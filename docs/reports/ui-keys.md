# ui-keys report

Branch `ui-keys` in both repositories. Main `55ee7bb` (code), merge `8b9c727`; fork `7205e32b`, `31b1b2ae` (merge of `origin/main-view`, clean), `291986f5` (panelsim link fix).

## Done
1. Key map (main `55ee7bb`, fork `7205e32b`): `firmware/uikeys/` holds one map per screen (`uk_map`, main screen only so far) and the stock code to key (`uk_key_of_code`). Fork `drivers/pmr171/pmr171_uikeys_glue.c` queues key events from `Pmr171Keys_Scan` and acts on them in `UiDriver_KeyboardProcessOldClicks`. On the main screen UHSDR's buttons get no keys; MENU held opens UHSDR's menu (a stand-in until `ui-apps`), and the keys go back to UHSDR there until the menu closes. Keys that send (TUNE, `.`, 1-4 held) do nothing, and the key line says "Sends: off in this receive-only image". No TX call is reached. Panels, RIT, NR, the tuner, DMR and the PA range show "Not in this image yet" or "That panel comes in a later image". Host test `test_uikeys`: 157 checks, 0 failed, passing on its first run.
0. Mic keys (fork `7205e32b`): `Pmr171UiKeys_MicRaw` reads ADC3 inputs 7 and 10 through `Pmr171Meters_Read`, in RX only, and ORs `keys_mic_raw` into the panel bits, so each mic key gets its panel key's job. `adc.c` already sets PF8 and PC0 as analog under `PMR171_BOARD`, and `pmr171_full_pins.h` names them; the pin check passed with no change. Nothing else reads those two inputs. PTT is not read. The host test checks all 22 mic codes.
3. Band list, typed frequency, step: 160 m to 6 m as in the mockup, then 2 m and 70 cm, each kept only inside the model's `Pmr171Tune_Limits`. The list is drawn as `drawPop`, and the spectrum redraw waits while it is open. Typing is in kHz, up to 8 digits and a point; MENU tunes, MENU held cancels, any other key cancels and then does its own job, and a value outside the limits gives "Out of range". The knob press steps through 1 Hz to 100 kHz and sets UHSDR's `df.tuning_step`.
4. Key line and sleep: the line shows for 5 s after a key (`bar_always` is ready for SET, but no setting exists yet) and names the keys for the main screen, the list or typing. While the screen is blanked, the first key only wakes it.
6. Image G: `build/flash/rx-31b1b2ae-m8b9c727-ui.elf` (fork `31b1b2ae`, main `8b9c727`). The plan is in `docs/device-runs.md` § "Plan: the keys on the main screen" (`564dae8`).
2, 5: not done (panels, pictures).

## Stock over mockup (docs/stock-firmware.md § 1)
◀ ▶ tune one step, as the knob (mockup: jump to the next signal). ▲ ▼ held tunes 100 steps, the stock's fast step. SPLIT short opens the split screen (mockup: toggle). R/X held opens the RIT/XIT offset (mockup: repeater offset). MENU short has no job on the main screen. Power short cycles the meters, which matches the mockup.

## Defaults chosen
Code 10 is shared by MENU and the knob press (`keys_map.c`), so it is taken as the knob press: a short press steps, a long press opens the menu. The mic's `*` (code 14) is TUNE and `#` (code 11) is NR, as `keys_map.c` has them (likely). Codes 2, 5, 9, 12, 16, 29 and 30 have no names, so SPLIT, R/X, A/B, DSP, `.` and Power can't be pressed until the SWD read; typing has no `.` until then. The list's ▲▼ is drawn as `^v`, and the typed frequency uses UHSDR font 1, which is not checked on the radio.

## Checks (main `8b9c727`, fork `31b1b2ae`; `build/job-checks.txt`, done 04:33Z)
`make -C firmware check test` rc 0. SWD 169 passed. `firmware-pmr171` and `-rx`: rc 0, 37 warnings (baseline 37), with the layout, EEPROM, pin and bool-order checks passing. Panelsim failed there (link: `Pmr171UiKeys_Bar`, `Pmr171UiKeys_Message`). Fixed in fork `291986f5` (weak references); panelsim then gave 9/9 scenes. The firmware builds were not rerun on `291986f5`: the change only touches those two calls.

## Not checked on the radio / for the coordinator
- While the list is open, the S-meter and strip can still draw over it. A typed-in frequency that leaves the band may not update UHSDR's band.
- A knob turn while the screen is blanked wakes it and also tunes.
- With no mic plugged in, the ladders may read as key presses (the plan's step 6 checks for this).
- `docs/device-runs.md` is 291,789 lines on master too, mostly repeated "#From ..." lines. It needs a cleanup job.

## Next
Run the plan with image G (owner's OK for the flash). The follow-up job: item 2 (panels) and item 5 (pictures).
