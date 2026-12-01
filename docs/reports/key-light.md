# key-light: what lights the keys in the stock, and ours doing the same

Brief `docs/briefs/key-light.md`. Static reading of the stock app (`tools/stock-ana.sh`), then code. No device calls.

## 1. Trace (stock)
- KEY-LED (`ts+0x24c`) has one output: `0x0806ccf8` sets expander object 1 (row 1, 7-bit 0x25) pin 14 to the setting, through the one-bit helper `0x0805ecec`. On or off only: no tick or timer touches the pin (high).
- Its four callers: the SET step `0x08043ce0` (menu change), a second menu at `0x08042152`, the start-up settings step `0x080547bc` (called at `0x080955f6`: the saved value applied, medium that this is start-up), and the sleep toggle `0x0806d374` (high on the callers).
- Sleep toggle `0x0806d374`, called from one key case (`0x08057cd8`, which key not traced): going to sleep it sets exp 0 bit 3 low (the amp), clears KEY-LED and remembers it (`0x2405d2c9`), drives pin 14 low, turns PD2 off; waking it sets the amp, PD2 back, and if remembered sets KEY-LED and pin 14 high again (high).
- AUTO-SLEEP's own deadline (`0x0804ffd8`, `ts+0x204`): its expiry path was not found, so whether the timed blank also darkens the keys is open (low).
- TX: no TX path writes pin 14 (high).
- LED_BRIGHTNESS (`ts+0x5c2`) is read only by the menu draw and the 16-step tick `0x0805a17c`, which drives PB9 (`0x0806cf6c`, GPIOB bit 9) by the level's pattern in receive and low in TX (high). PB9 is OVI40's green LED pin; which light it is on this radio has not been seen. So the code does not tie LED_BRIGHTNESS to the keys, and the key light has no brightness.

## 2. Fork
- Fork `b5601a45`: `Pmr171Lights_Poll` (main loop) drives row 1 pin 14 from the board table: high while KEY-LED is on and the screen is not blanked (`ts.lcd_blanking_flag`, UHSDR's blanking, our sleep), low otherwise. KEY-LED menu text and comments updated (a text-only change in `ui_menu_structure.c` and `ui_menu.c`).
- Here `05f384c`: `firmware/lights` `lights_key_step`/`lights_key_result` (writes only on a change; a failed write waits 1 s, 5 tries per level), `LIGHTS_KEYLED_DEFAULT` 1, the PMR-171 row's KEY-LED expander 1. `test_lights`: start-up lit, sleep off, wake on, KEY-LED off, retries and give-up (the new checks fail on the old code: no such functions, default 0, expander none).
- Start-up: the table already holds row 1 bit 14 high (`expander-rx`), so the keys light at power-on; the first poll then sets the stored KEY-LED.
- LED_BRIGHTNESS stays on PB9: the code settles PB9, not the keys. PB9 keeps its levels.
- Default: KEY-LED on (the owner). A unit that saved the old default holds OFF: turn it ON once in SET.

## 3. Plan
`docs/device-runs.md`, "Plan: the key light (key-light)": an optional read-only stock check, then what the owner looks at after the next image.

## Checks
Here `528e28b`, fork `b5601a45`, `tools/job-checks.sh` (one run):
- firmware check test rc=0
- panelsim check rc=1
- swd tests rc=0 168 passed in 226.10s (0:03:46)
- build firmware-pmr171 rc=0 warnings=37 errors=0 (baseline 37)
- eeprom check negative test ok: fails on the upstream fw-i40h7.elf
- pins check negative test ok: fails on the upstream fw-i40h7.elf
- eeprom check tool test ok: a failing nm and an empty name set both fail check 2
- panelsim rc=1 is a host build error in `ui_lcd_hy28.c:873` (`HAL_GetTick` undeclared in `UiLcdHy28_Pmr171_LogCmd`), from `panel-diag` (`b9bfe69c`) on the base; this job does not touch that file. Rerun once: same error.
- Builds not listed above were still running at hand-back: the coordinator reads `build/job-checks.txt`.

## Next
Coordinator: review and merge (fork first). Device: the plan's steps 2-5 with the next image.
