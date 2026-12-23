# Screen read by the firmware, over USB

What was built of the design this file held (screen-read part 5): a development image reads its own panel and sends the pixels over the USB cable, so the real screen can be seen with the case closed, no probe and no halt. The design had the tool write its request into RAM through the probe; a link message (SCREEN_GET) took that block's place. It hasn't been tried on a radio yet.

Why not only the probe: the SWD read needs SPI2 idle at the moment of a halt, and on the radio 400 halts over 27.8 s once found none (15 Dec 2026). The firmware knows when its panel bus is free; the probe doesn't. The probe's read (`run.py screen --write`) stays, and stays the default: it works on any image, and a radio that has hung answers nothing over USB.

## Use
- `PMR171_DEV_PEEK=1 tools/build-uhsdr.sh firmware-pmr171`, the image with PEEK (`docs/working.md`).
- `tools/swd/run.py screen --usb [--port /dev/ttyACM0] [--region x,y,w,h] [--out A.png]`: the same PNG as the probe's read, and `tools/swd/screen_compare.py` compares either with the other or with panelsim's. Exit 0: whole. 1: written but not whole, or the link failed (then nothing is written). 2: refused, with the reason, and nothing is written.

## The radio's side
- The message is in `docs/protocol.md` (0xD5 and 0xD6). One ask is at most 8 rows and 507 pixels, what an answer of 1024 bytes holds.
- `firmware/devpeek/scrread.c` does the read, through the few register and pin accesses that `ui_lcd_hy28.c` gives it: wait for the bus, open the window, send RAMRD, turn SPI2 into a half-duplex receiver on PI3, read the 18-bit format after 8 dummy clocks, keep RGB565, let the panel go, put SPI2 back as it was, off. `firmware/test/test_scrread.c` runs it over a stand-in SPI2 and panel, with the next draw after each read.
- It runs where a main loop pass begins: no draw is open there. One read a pass, never in an interrupt.
- Clock: 4 MHz, 250 ns a cycle. The panel's limit for a serial read is 150 ns (ST7789VW datasheet V1.0, page 44, table 6, TSCYCR), and the next step up, 8 MHz, is 125 ns. The panel's id reads 85 85 52 on the radio; the datasheet of the V without the W wasn't found.
- Time: 507 pixels take 3.05 ms of clock, plus the interrupts meanwhile, which were never measured. Pixels that don't come are given up in under 10 ms. With SPI2 dead, the window's 12 bytes and the read command first wait up to 100 ms each, about 1.3 s an ask, as any draw would. Waiting for an earlier pixel run to end keeps the driver's own cap of 100 ms, as every draw does.
- Refused: while transmitting or PTT is asked, while tuning or in a sweep, while the update question shows, and on a key page. After a key page closes, each row stays refused until a draw as wide as the screen has covered it. PEEK refuses the three buffers that pixels pass through on their way to the panel, for the same reason.

## Torn pictures
The radio counts the draws on each strip of 8 rows, and each answer has the count. Draws and reads are both the main loop's, so one answer can't be torn. A full-width strip takes six asks: if their counts are equal, nothing was drawn on it in between. If not, the tool reads the strip again, five tries in all, then keeps the last try and names the rows. Rows that change all the time (the scope, the waterfall) may never read whole at full width; `--region` with 63 columns or fewer reads a strip in one ask. Strips are read one after the other, so a picture that moves is not of one moment; the probe's isn't either.

## In a release
Not there, and layout check 8 fails a release that holds any of it. Showing the radio's real screen in the app is an idea for later; its cost in flash is the difference between the two development builds' `layout: bank 1` lines, before and after this change.
