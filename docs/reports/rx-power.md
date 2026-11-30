# rx-power: the power hold, the power key and the black screen

Brief: `docs/briefs/rx-power.md`. Branch `rx-power`: fork `65f4e189` (from `7af89e9a`), here `7456e44` (code). No device calls.

## 1. Power: every path that clears the hold (fork lines at `65f4e189`; the same code at `eab2844b`)
- `hardware/uhsdr_board.c:382` `Board_Powerdown` drives PC13 low. Callers: `Board_HandlePowerDown` (:352, 30 loop passes after `ts.powering_down`) and `UiDriver_KeyTestScreen` (`ui_driver.c:5679`, BUTTON_PWR held over 75 passes).
- `ts.powering_down` is set only by `UiDriver_PowerDownCleanup` (`ui_driver.c:4932`), from: the low-voltage shutdown (:5064: needs bit 0x80 of `low_power_config`, default 60 without it, and 600 s of `ts.sysclock`), `UiAction_BandPlusHold` with BUTTON_PWR (:6858), `UiAction_PowerHold` (:6880).
- BUTTON_PWR is never set on the PMR-171: no key code maps to it (`pmr171_keys_glue.c` `km_buttons`) and `km_direct` reads PC8 as released. So none of the paths above can fire, and the low-voltage one not within 1 s (sure, from the code).
- A reset releases PC13 (input after reset): the fault path (`pmr171_fault.c:129`), UHSDR's restart (`uhsdr_board.c:444`), a brown-out. Until this job the hold was set only in `Board_InitMinimal` (stage 0x11), after `HAL_Init`, the clocks and every `MX_*_Init`.
- What fired at 14:52 and at each start with Power held: no code path (above). Guess: a reset or a supply drop each time, with the hold released from reset until stage 0x11; the 1 s windows fit a restart loop as well as power cuts. Expander 2 bits 5 and 6 were not re-checked this job.
- Fix (fork): `Pmr171Power_HoldEarly` is the first call in `main` (before `HAL_Init` and the heartbeat): PC13 high, level before mode, pull-up; it also keeps `RCC_RSR` (the reset cause) in `pmr171_diag`. The power key: PC8 (guess, pin-map row PC8: code 16, the power-button candidate; now in the allow-list, input with pull-up) read each `STATE_HANDLE_POWERSUPPLY` pass by `Pmr171Power_Poll` through `firmware/power/power_key.c`: off only on a 3 s hold, and only once the key was released for 50 ms since start-up; one sample counts at most 250 ms; once per hold. Then `UiDriver_PowerDownCleanup(true)` in RX (saves the config as UHSDR does) and `Board_Powerdown` 30 passes later. UHSDR's own BUTTON_PWR paths stay unmapped.
- Test: `firmware/test/test_power.c` (held at start 10 s and 60 s, a 20 ms bounce, 20 short presses, 2.9 s, a 10 s stalled sample, once per hold, re-armed after release): passes. No test failed before the fix: the decision is new.
- Warnings: if PC8 is not Power, the 3 s hold of whatever key code 16 is turns the radio off, and Power does nothing. Whether the cleanup saves the channel store was not checked.

## 2. Black screen and unlit keys
- Keys (sure): the key light is never driven. `pmr171_key_led` is stored only, its expander bit not traced (`pmr171_lights_glue.h:11`); `Pmr171Lights_Tick` drives the green LED PB9 and the fan only. Lighting the keys needs that bit traced (SWD read of the stock).
- Screen: not settled by code. PD2 is set at the start-up screen (`ui_driver.c:6081`) and after the main screen draws (:1888), then switched each audio interrupt by `UiDriver_BacklightDimHandler` (level 0 is full on) or held off while `ts.lcd_blanking_flag` is set. Only the ST7789V is in `display_infos[]` (no probe). Candidates (guesses): the restart loop above before anything drew; the blanking flag; the panel's start-up in the full image.
- Added `pmr171_diag` (fork, symbol in RAM: address from `nm` on the ELF; read with the generic memory read, no `tools/swd` decoder yet): magic 0x44494147, RCC_RSR at main, `dim_ticks`, backlight word (level, blanked << 8, PD2 level << 16, PD2 mode << 24), display (type, device code << 16), power key (pressed, seen released << 8, held ms / 10 << 16), polls, LEDs (PB9, key light setting, LED level). The expander words are not in it (the expander glue has no getter).
- What a read decides: RSR shows why each restart (BOR bit 21, pin 22, software 24, IWDG1 26: guess from RM0433, check); `dim_ticks` rising about 1500/s means the audio interrupt runs; PD2 high in output mode with a black screen points at the panel's start-up, PD2 low at the dimming or blanking; device code 0x7789 means the ST7789V was picked; the power-key byte while Power is held settles PC8.

## Checks (fork `65f4e189`, here `7456e44`)
- `make -C firmware check`: passed. `make -C firmware test`: my 280 s timeout cut it off (rc 124); every suite that ran passed, `test_power` included; the last line before the cut: "si5351: ok (0 failures)". Not a pass of the whole suite.
- `firmware-pmr171-rx`: rc 0, 37 warnings, 0 errors; flash guard 59 checks; layout, eeprom, pins (50, PC8 new) ok. `firmware-pmr171`: rc 0, 37 warnings; layout, eeprom, pins, saicheck, bool order ok.
- Not run (budget): `firmware-pmr171-negtest`, `make -C firmware hamlib`, `pytest -q` in `pmr171/`.

## Next device run must show
1. Read `pmr171_diag` within 2 s of a start, then at 30 s: magic, RSR, `dim_ticks` moving, the backlight and display words.
2. The screen draws. The keys stay unlit (expected, see 2).
3. Power held at start for 10 s: stays on. A short press: stays on. A 3 s hold after a release: off, config saved.
4. With Power held, the power-key byte reads 1 (else PC8 is not Power).

## Next
Run the full `make -C firmware test` with a longer timeout, the negtest build, hamlib and pytest on these commits; then the review the brief names.
