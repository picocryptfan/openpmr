# mode-key: MODE steps the mockup's list; hold MODE opens the mode list

Agent: pmr171-dev, Opus high (code on the radio). Call budget 38, hard: about 6 for reading, 22 for code, tests and pictures, 5 for the checks, the last 5 for the report. Written 2 Dec 2026 00:04 UTC by the coordinator. Both repositories, no ARM builds (the coordinator builds the image), no device calls. `store-13` works beside you on `uhsdr_flash.c` and `MPU_Config`; `flash-room` on the linker script and `tools/check-pmr171-layout.sh`. Leave those alone.

## Why

The owner, 1-2 Dec 2026: they like the mockup's MODE key, which steps through one list, each mode opening its home screen ("I liked how it was on the artifact where you click mode and cycle through am, FM, ssb, cw, ft8 etc."). They also want "a mode selection for what is displayed when pressing mode", and "I don't care if there is no back option". On the radio today, MODE is UHSDR's own step (`UiAction_ChangeDemodMode`, through `P171_UA_MODE`), and FT8 is reached only by USB plus the SET item (config id 523). Hold MODE is the sideband flip (`UK_A_SIDEBAND`: LSB/USB, CW reverse).

## Read only

`docs/reports/ui-keys.md`, `ui-modes.md`, `ui-fix-3.md`, `js8-screen.md`. `firmware/uikeys/uikeys.[ch]` (`map_main`, `UK_MODE`), `firmware/uimodes/` (`um_home_of`). In the fork, by function: `pmr171_uikeys_glue.c` (the action switch), `UiDriver_Pmr171Action` and `UiAction_ChangeDemodMode` in `ui_driver.c`, how id 523 is read and set (`pmr171_ft8_glue.c`, `pmr171_js8_glue.c`), how DIGI's RTTY and BPSK are chosen. The mockup's `MODES`, `setMode`, `flipSide` and the key handling (by name, not the whole file).

## What to do

1. **The press:** MODE steps our own list LSB, USB, CW, AM, FM, RTTY, PSK31, FT8, JS8, skipping the modes left off the press list; no back step. FT8 and JS8 set USB and id 523 (FT8 keeps FT4 if that was the last choice; JS8 keeps its last submode); any other mode sets 523 to off. RTTY and PSK31 set DIGI and its submode. Each mode keeps its own filter as UHSDR's band memory does; the home screen follows (`um_home_of`). No mode change while transmitting (as today); a change during an FT8 or JS8 send stops it (stop 9).
2. **Hold MODE: the mode list.** A list of every mode, CW-R included as its own entry: the knob moves, a knob press or MENU picks the mode and closes; a key (your choice, shown on the key line) ticks whether a press shows that mode. Mockup first (a "Modes" view in `docs/screen-mockup.html`, P171 Mono, the mockup's colours and key line), then the radio in a file of its own. CW-R is off the press list by default; every other mode is on.
3. **The setting:** the press list as one stored setting (a bit per mode, next free config id, default as above), in the SET menu as well, and readable and settable from the link as every setting is, so the phone or laptop can change it. Host tests in `firmware/uikeys` or `firmware/uimodes`: the step with skips, the 523 values on and off, the list's tick, the default.
4. **Pictures:** a panelsim scene for the mode list; `check.py` (detached, waited with `timeout 590 tail --pid`), `mockup-shot.js` for the new view, `compare.py`; look at the picture yourself and list what differs.

## Leave alone

The store, `uhsdr_flash.c`, `MPU_Config`, the linker script, `firmware/txpolicy/`, the TX path, the JS8 and FT8 send code. Never the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`, no PNGs. Keep any header with `<stdbool.h>` after UHSDR's headers (`tools/check-boolorder.py`).

## Checks

On the final commits: panelsim `check.py` all scenes pass; detached, `setsid -w nohup sh -c 'make -s -C firmware check test > $CLAUDE_JOB_DIR/tmp/modekey-checks.log 2>&1' >/dev/null 2>&1 & echo $!`, waited in one call with `timeout 590 tail --pid=<pid> -f /dev/null; tail -3 $CLAUDE_JOB_DIR/tmp/modekey-checks.log` (the machine is loaded: allow two waits). The ARM compile is the coordinator's image build.

## Report

`docs/reports/mode-key.md`, at most 30 lines: each item with commits and tests, the setting's id, what still differs from the mockup, a device check for the owner, Next. Branch `mode-key` pushed in both repositories. Hand back at most 5 lines.
