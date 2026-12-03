# parity-radio: where our firmware's back end is slower or worse than the stock's, with numbers

Agent: pmr171-dev, Opus xhigh (a review across the radio's timing, buses and audio path, before the owner flashes another image). Call budget 38, hard: about 6 for reading, 26 for the review, the last 6 for the report. Written 3 Dec 2026 16:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Why

The owner, 3 Dec 2026 about 15:58 UTC, after finding on image AA that menus flash and pages draw top to bottom where the stock didn't: "It would be helpful for you to do a review and catch these sort of things yourself (especially back end stuff I can't visually see) this will save us a lot of time and flashes if you are more thurough". The display's draw path, the panel's SPI clock and the starting volume are already being fixed by another job (`panel-speed`): leave those out. A sister review (`parity-ui`) covers the screen, keys, knob, start-up and settings saves; this one covers the radio itself.

## Start

Worktree `/home/user/Work/pmr171-wt/parity-radio`, branch `parity-radio` in main (local master c96f35a) and the fork (`uhsdr/`, local `pmr171` 4f130707). Read `docs/hardware-reference.md` by section (search its headings: clocks, SPI and I2C buses, the BK4819, the codec, the relays and filters), `docs/stock-firmware.md` §2 and §4, and `tools/stock-ana.sh`'s usage (the stock app from the SWD backup, read only: its clock tree, bus prescalers, timer and DMA set-up, delays). Search, don't read whole files, in the fork and `firmware/`.

## What to look at, each ours against the stock's

For each: our value, the stock's, how it's known (measured, read from code or the stock's listing, or a guess, labelled), what the owner would notice, and the fix with its size.

1. **Clocks and memory:** core and bus clocks, flash wait states, caches, where the DSP buffers and hot code sit (DTCM, AXI, bank 1); anything hot in slow memory or in flash bank 2.
2. **The audio path:** sample rate and block size, the interrupt's load per block in each mode with NR, NB, notch, EQ and compressor on (host timing scaled, or cycle counts where code exists), headroom left, receive audio latency (antenna to speaker) and mic-to-RF latency from the buffers' sizes.
3. **Buses:** SPI to the BK4819 and the flash chip, I2C to the expanders, the serial EEPROM and anything else: clock rates and whether transfers block the main loop or an interrupt; time for one tuning step (knob detent to the new frequency set).
4. **Switching:** band change, filter and relay switching, mode change, TX/RX turnaround (PTT to RF, unkey to receive audio), and the waits in each against the stock's.
5. **Links:** CAT and the USB serial and audio: response time to a CAT read, throughput, buffer sizes.
6. **Receive behaviour:** AGC attack and decay, receive audio level for the same signal, S-meter scale and update rate, against the stock where the stock's values can be found.
7. **Anything else** that makes ours slower or worse than the stock: blocking delays (`HAL_Delay`, busy waits) on the main loop or in interrupts, polling where the stock uses interrupts or DMA.

Where a number needs the radio, write the SWD read rows that would measure it (`tools/swd/run.py`, existing rows such as `heartbeat` with its `DWT_PCSR` samples and `symbol`; no halt, no write) for the stock and for ours. The coordinator runs them later; you run no device.

## Leave alone

Every source file: this job reads and reports. The display draw path, the panel's SPI clock and the starting volume (`panel-speed`'s). No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/pr-*`, never `/tmp`. Never copy the stock's code or listings into a file in the repository: describe them in our own words. Stop every run you start before you hand back.

## Checks

`make -s -C firmware check` once at the end. No builds, `merge-check.sh` or panelsim.

## Report

`docs/reports/parity-radio.md`, at most 40 lines: a table ranked worst first (item, ours, stock, how known, what the owner notices, fix and size), then the SWD reads to run, then what was checked and is as good as or better than the stock. Commit it alone. Branch pushed (`git push -q -u origin parity-radio`). Hand back at most 4 lines: the three worst and the count.
