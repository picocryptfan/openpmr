# parity-fix: fix the worst places where ours is worse than the stock (clocks, a 1 s freeze, a DMA-tied clock, start and stop waits)

Agent: pmr171-dev, Opus high (the clock tree and the main loop's timing on the radio). Call budget 55, hard: about 6 for reading, 12 for item 1, 8 for item 2, 12 for item 3, 6 for item 4, the last 11 for the builds, checks and report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 16:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-fix`, branch `parity-fix` in main (local master f65c0bc9) and the fork (`uhsdr/`, local `pmr171` 4f130707). Read whole, from the review branches (`git show origin/parity-radio:docs/reports/parity-radio.md`, `git show origin/parity-ui:docs/reports/parity-ui.md`, 40 lines each): each item's files, lines and fix. Search, don't read whole files, in the fork: `basesw/ovi40-h7/Src/main.c` near 280-330, `firmware/spidma/spibus.h`, `UiDriver_ShowTxProtect`, the key scan and knob's tick, the start-up and power-off waits. `docs/reports/first-boot.md` line 53 (our boot test's clock values).

## What to do

1. **Clocks (parity-radio 1-3).** The coordinator confirms the two rules from RM0433. With 1 to 2 MHz into a PLL, use the medium VCO, 150 to 420 MHz; the wide VCO needs 2 to 16 MHz in. At VOS1, 2 wait states reach 185 MHz and 200 MHz needs 3. Our boot test already uses medium and 3.
   - PLL2 and PLL3: set the medium VCO, with their input-range bits right. Check each VCO lands inside 150 to 420 MHz.
   - Flash latency: 3.
   - PLL3: set its P output so the SPI1-3 kernel clock is the stock's 64 MHz (from the 192 MHz VCO, P3). USB stays exactly 48 MHz and the ADC's clock stays as it is in Hz.
   - Make `spibus.h` and every prescaler that assumed 64 MHz match. Give a table of the BK4819's, the flash's, PD6's and the panel's SPI rates before and after. `panel-speed` owns the panel's prescaler: don't change it; just report it.
   - The stock bootloader may leave PLLs running, so turn each PLL off before reconfiguring it.
   - Expected: no visible change, except safer margins.
2. **The 1 s freeze (parity-ui 1).**
   - Notes such as the SWR or TX-timer trip, tuner end and refused save are shown for their time without blocking the main loop.
   - A trip and a PTT release act at once.
   - Host test where the glue allows.
3. **A clock that doesn't depend on the audio DMA (parity-ui 2).**
   - Keys, the knob, the main screen's tasks and the codec retry run on a tick that doesn't stop if the audio DMA stops: SysTick, `HAL_GetTick` or DWT.
   - Add a stall check: no audio half-transfer for about 100 ms restarts the audio path through the existing codec retry, and counts the restarts in a word the `symbol` row can read. Say the word's name.
   - Host test for the stall check.
4. **Start and stop waits (parity-ui 3-4).**
   - Start-up and power-off waits are brought to the stock's times as the report gives them.
   - A warning at start-up stays readable: it stays up until a key or a short time, whichever comes first.
   - Say each before and after.

Items 5-9 of parity-ui and 4-6 of parity-radio go to Next, unless one is a one-line change with no risk.

## Leave alone

- `panel-speed`'s areas: `ui_lcd_hy28.c`'s prescalers, the menu and page draw path, the volume default.
- `rx-deaf`'s areas: the receive chain's relays, filters, LO words and codec gain.
- The protocol and `web/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`.
- No device, no `openocd`, no USB serial port, no key-up.
- Don't touch `STATUS.md` or `docs/status-archive.md`.
- Scratch under `$CLAUDE_JOB_DIR/tmp/pf-*`, never `/tmp`.
- Stop every run you start. Stop a build still waiting for the lock near the end of your budget, and say so.

## Checks

- Host tests covering what changed, by name; `make -s -C firmware check`. Skip `make test`.
- `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx` and `firmware-pmr171-boot` once each. It waits for the shared lock; never start two.
- `tools/check-pmr171-layout.sh` on the two app ELFs: quote the result lines, with warnings at 37 each and bank 1 free.
- Commit and push after each item, in both repositories where both change (`git push -q -u origin parity-fix` the first time in each).

## Report

`docs/reports/parity-fix.md`, at most 30 lines:
- each item, fixed or not and how;
- the SPI rate table;
- the stall word's name;
- the waits before and after;
- tests;
- layout lines and bank 1 free;
- the SWD reads that will confirm the clocks on the radio (RCC and FLASH_ACR, read only);
- Next.

Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
