# usb-entry: restart into the chip's USB updater after a confirm on the radio

Job of 3 Dec 2026 (brief `docs/briefs/usb-entry.md`). Main `usb-entry` db3d7901, fork `usb-entry` d8148b7a.

- **The restart** (`firmware/fwupdate` core, fork `drivers/pmr171/pmr171_fwupdate_glue.c` `Pmr171Update_EnterRom`, PMR-171 builds only: listed in the fork Makefile's PMR-171 SRC line). Refusals, checked at the request and again at the key: transmitting (`ts.txrx_mode == TRX_MODE_TX`), a TX request pending (`ts.ptt_req`, or a link's PTT `Pmr171Oproto_PttActive()`), a low battery (`pwmt.voltage` > 0, in 10 mV, under `meters_low_battery` with `ts.low_power_config`: bits 0-6 + 3.0 V, acting only when its bit 7 is on, default level 9.0 V). Order: save (`UiDriver_SaveForRestart`: `UiDriver_SaveConfiguration`, `UiConfiguration_SaveEepromValues`, `Pmr171Chan_PowerOff`, as the power-off save), 0x99 to `SRAM2_BASE`, `__DSB`, `SCB_CleanDCache`, `NVIC_SystemReset`. No flash write of its own.
- **The command**: `FW_UPDATE` 0xB6 (C, empty, control), answered at once by `FW_UPDATE_STATE` 0xB7: u8 answer 0 OK (confirm up), 1 BUSY (a confirm was already up), 2 REFUSED, u8 reason 1 TX, 2 TX pending, 3 battery. Listen-only gets ERROR 4. Lines in `docs/protocol.md`.
- **The SET row** "Firmware update (USB)", last on SET: the knob opens the same confirm; a refusal shows its reason on the bottom line.
- **The confirm** (a box over the screen; every key goes to it first, `pmr171_uikeys_glue.c`): "The radio restarts into its USB updater. Connect the USB cable and open the web app's update section. The screen may keep this picture or go dark (not yet tested). To leave: the web app's restart, or power off and on (not yet tested). ▶ restart, any other key cancels". Any other key, or 30 s, cancels.
- **Tests**: new `test_fwupdate` (refusals, no restart without the key, cancel, 30 s with the tick's wrap, TX during the confirm, order SWBCR and word 0x99); `test_uiapps` gains the row (asks for the confirm, sets nothing).
- **Checks, on db3d7901 + fork d8148b7a: not finished.** Call budget out first. `make -s -C firmware check test` was still running (slow) at handback: 0 FAIL or `error:` in its first 307 lines; `test_uiapps` 25565 checks 0 failed, `test_fwupdate` ok. Not yet run: the rest of check and test, panelsim (expected change: the SET scenes scrolled to the end only, as the row is last), pytest, the three builds (warnings 37, 37, 38), layout lines and bank 1 free.
- Runner left going: pid 1995501 (`/home/user/.claude/jobs/8d7d82b5/tmp/ue-run/run.sh`, summary in `run.log` there, one log per step). It runs the above in order, the builds one at a time through `tools/build-uhsdr.sh`.

## Device test 1 must check
1. SWD read of `0x1FF09800` (2 words): the ROM's stack inside `0x24000000`-`0x24100000`, or the stock bootloader skips the jump.
2. With the owner there and a dummy load: the SET row, ▶: the stock bootloader takes 0x99 and `0483:df11` appears on the laptop, with the DfuSe interface string.
3. PA9 stays low in the ROM (GPIOA `0x58020000` MODER, ODR, IDR): no key-up.
4. The rail holds (PC13, the expander's power bits).
5. How to leave: the web app's restart (zero-length DNLOAD) and power off and on; then the confirm text's two "not yet tested" go.
6. What the screen does in the ROM.

## Next
- Read `run.log` when the runner ends (RUN-END line); fix any failure. Likely ones: host links of the oproto glue (`check`) lacking `Pmr171Update_Request`, and pytest if the Python package mirrors the C type list (0xB6, 0xB7 not added there).
- The web app's button that sends FW_UPDATE (after `dfu-web` merges); Python package lines for 0xB6 and 0xB7 if wanted.

## usb-entry-2
- **Cause**: `pmr171_fwupdate_glue.h` brought `<stdbool.h>` in ahead of UHSDR's headers, so `bool` was `_Bool` in some declarations and UHSDR's int in others (6 conflicting types, bool order FAIL on 3 files). Fork c28200b1 drops it. That build then had an LTO type mismatch on `Pmr171Update_Key` (warnings 38, not 37): the glue's own definition sits after the portable headers' `<stdbool.h>`. 2bc46a94 moved the include, which failed (conflicting types, `pmr171_fwupdate_glue.c:64`). **Fix, fork b4d6c411: `Pmr171Update_Key` takes and returns int** (new in this job; ints as `pmr171_oproto_glue.h` does). Not built yet.
- **panelsim**: its main build lacked the update's symbols (link: 4 undefined, 2/41). Main e82ef071 adds `firmware/fwupdate/fwupdate.c` and stubs the glue's three functions in `stubs.c`. Not run to the end since, so the changed scenes are not known (expected: the SET scenes scrolled to the end only).
- **Checks**: firmware-pmr171 on c28200b1: rc 0, warnings 38, "layout ok: 4 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff", bank 1 83020 B free. On 2bc46a94: firmware-pmr171 and -rx rc 2 (1 error, bool order FAIL on the glue); `both` rc 0, firmware 38 warnings, bootloader 5. panelsim (capped) on 2bc46a94: stopped by me at the call budget, no result. `make check test`: not needed (no file under `firmware/` changed).
- **Next**: on fork b4d6c411 + main e82ef071: `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx`, `both` (warnings 37, 37, 38, no bool order FAIL), the layout check on each ELF, then panelsim through `tools/capped.sh` (41/41) and name the changed scenes.

## usb-entry-3
On main 4feb8249 (code e82ef071) and fork b4d6c411, 3 Dec 2026 (UTC 4 Dec).
- **Warning**: none to fix. firmware-pmr171 on fork b4d6c411 shows 37 warnings, not 38: the int `Pmr171Update_Key` removed the LTO type mismatch. No code change in this job.
- **Builds**: firmware-pmr171 rc 0, warnings 37, "bool order check: 161 PMR-171 files, 0 failing", "layout ok: 4 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff", bank 1 83052 B free, eeprom ok. firmware-pmr171-rx rc 0, warnings 37, the same layout ok line, bank 1 139516 B free (its log has no bool order lines). `both` rc 0: bootloader 5 warnings, firmware 38.
- **panelsim** (capped): rc 0, "host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, 41/41 scenes pass". `set` passes (3 boxes, build/panelsim/set.png). The scenes compared against main differ only in the fields they want to change (lsb, fm: freq and mode; battery: volt); none differs because of the new SET row, as intended. No scene compares pixels with a master image, so the new row in `set.png` is checked by its boxes only.
- **make check test**: not run, no file under `firmware/` changed.
- **Next**: merge check on the merge result; then device test 1 (above), which needs the owner and a flash OK.
