# panel-speed: menus that flash when scrolled, and pages that draw top to bottom

Agent: pmr171-dev, Opus high (the display path on the radio, the SPI2 bus it shares with the BK4819, the flash chip and PD6). Call budget 50, hard: about 6 for reading, 10 for item 1, 16 for item 2, 4 for item 3, 5 for item 4, the last 9 for the builds, checks and report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 15:44 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/panel-speed`, branch `panel-speed` in main (from local master c96f35a) and the fork (`uhsdr/`, from local `pmr171`, 4f130707). The owner, on image AA (fork 96ead058) at about 15:42 UTC 3 Dec: "sometimes in menus when you scroll the lettering and and box inside the menu flashes. also the screen loads from top to bottom when opening a menu or changing a page. stock was not like this". Read `docs/hardware-reference.md` 96-110 (the panel: ST7789V on SPI2, 320x240 RGB565; the stock's clock, 64 MHz / 4 = 16 MHz, with its /8 setting written only after a touch transfer, and touch isn't fitted) and `docs/reports/rx-panel-dma.md` (our DMA path, and its line 18: SPI2 at 8 MHz). Search, don't read whole files: `SPI_PRESCALE_LCD_*` in `uhsdr/mchf-eclipse/drivers/ui/lcd/ui_lcd_hy28.c` (near 660), the menu's line draw in `drivers/ui/menu/ui_menu.c` and `pmr171_menu_glue.c`, the page and screen draws the Pmr171 screens use (`ui-*.md` reports name them), `firmware/spidma`, `tools/panelsim/README.md`.

## What to do

1. **Find out, with numbers:**
   - The clock ours actually runs at on SPI2 against the stock's (prescaler, kernel clock, and whether the stock ever reaches its /8).
   - In panelsim, one menu scroll step: pixels sent, SPI transactions (window sets), and pixels written more than once in that step. A box filled and then text drawn over it is the flash the owner sees.
   - One page change (open a menu, change a page): the same counts and the time at our clock.
   - Say what each cause adds. Label a guess as a guess.
2. **Fix it:**
   - Run SPI2 at the stock's rate if that's what the stock really runs; nothing faster than the stock without a reason from the ST7789V's write timing. The bus is shared, so the BK4819, flash and PD6 transfers keep their own rates: show where the rate is set and restored.
   - Each changed menu row (box, text, highlight) built once in a RAM row buffer and sent in one window by the existing DMA path, so no pixel is shown twice per step. On a scroll, only the rows that change are redrawn.
   - A page change drawn without a clear-first, in bands sent by DMA, so it appears as one quick change rather than a wipe.
   - The end frames must be pixel-identical to before in every panelsim scene; only how they get there changes. Say any scene that differs and why.
3. **A measure for the radio:** the last menu step's and the last page change's draw time in microseconds (`DWT->CYCCNT`), in one variable the `symbol` SWD row can read (`--sym <name>`); say its name, and the before and after figures panelsim or the clock math give.

4. **The starting volume:** the owner, about 15:44 UTC 3 Dec: "also please start the flash at a lower volume level". Image AA came up loud after a fresh flash. Find the AF volume a fresh or blank store starts with (UHSDR's default and ours), whether our store keeps the owner's last volume across a power-off, and what the stock starts at if its store in the backup shows it (read only). Lower the fresh-start default to a quiet level: the stock's if found, else about a quarter of the range, and say why. A volume the owner has set and saved still wins. A host or panelsim check where it's cheap.

## Leave alone

The waterfall's own line path beyond sharing the faster clock, the protocol and its vectors, `web/`, `firmware/olivia/`, `firmware/datac/`, `firmware/arq/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ps-*`, never `/tmp`. Stop every run you start before you hand back; a build still waiting for the lock near the end of your budget is stopped, and you say so.

## Checks

panelsim: every scene, end frames compared against the base (say the count). `make -s -C firmware check`. `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` once each (it waits for the shared lock; never start two), then `tools/check-pmr171-layout.sh` on each ELF: quote the result lines, warnings at 37 each, bank 1 free. Skip `make test`. Commit and push after each item, in both repositories where both change (`git push -q -u origin panel-speed` the first time in each).

## Report

`docs/reports/panel-speed.md`, at most 25 lines: the clock ours and the stock's, the counts per scroll step and page change before and after, what was changed, the scenes compared, the measure's name, both images' layout lines and bank 1 free, the check counts, what the owner should see on the radio, Next. Commit it alone. Branch pushed in both repositories. Hand back at most 4 lines.
