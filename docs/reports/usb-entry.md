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
