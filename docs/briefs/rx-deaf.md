# rx-deaf: the radio hears no stations on HF

Agent: pmr171-dev, Opus xhigh (a diagnosis across the receive chain, hardware and firmware). Call budget 45, hard: about 8 for reading, 25 for the diagnosis, 12 for a fix if one is found, the build and the report. Written 3 Dec 2026 16:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## The symptom

Image AA (fork 96ead058, built from local master c96f35a's fork base) on the radio since 15:37 UTC 3 Dec. The owner, about 16:05 UTC, on 20 m USB at 14.074 and 14.144 MHz around midday local time: "it also seems like the radio isn't hearing anything". Their photos: a flat noise floor across the 48 kHz spectrum, the S-meter at S5 to S7 on that noise, no FT8 signals at 14.074 (it's normally busy then), only the known drifting traces (`docs/reports/birdies.md`: free-running, entering after the mixer). It isn't known yet whether any image of ours has ever received a real station, or whether the antenna was connected. The coordinator is asking the owner both.

## Start

Worktree `/home/user/Work/pmr171-wt/rx-deaf`, branch `rx-deaf` in main (local master f65c0bc9) and the fork (`uhsdr/`, local `pmr171` 4f130707). Read by section: `docs/hardware-reference.md` (the receive chain: antenna and T/R switching, attenuator and preamp, the band filters, the LO chip on SPI4, the mixer, the codec's inputs), `docs/stock-firmware.md` on receive, `docs/reports/rx-switch.md`, `rx-band.md`, `rx-config.md`, `birdies.md`. The stock's recorded tune runs, `~/Work/pmr171-re/swd/runs/20261130T03*-tune-*.txt` (7.1, 70, 145 and 435 MHz: what the stock wrote), and `docs/device-runs.md`'s row table. Search, don't read whole files: `firmware/spipll`, `firmware/rfpath`, `firmware/expander`, `firmware/codec`, and the fork's glue for them.

## What to do

1. Walk the HF receive chain stage by stage and, for each stage, set what ours does for 14.074 MHz USB beside what the stock does. Say how each is known (code, a stock run record, the stock's listing via `tools/stock-ana.sh`, or a guess, labelled):
   - antenna and T/R relays;
   - attenuator and preamp;
   - the band-pass and low-pass filter picked for 20 m (tables keyed by model and board variant);
   - the LO chip's words: reference, dividers, output, and any times-2 or times-4 the mixer needs, checked against the stock's words at 7.1 MHz;
   - the I/Q order and the translate;
   - the codec's input, its gain and its rate;
   - RF gain and AGC at a fresh start;
   - the S-meter's reading on bare noise (S5 to S7 suggests it is off too).
2. Rank the causes that would give a flat noise floor with no stations. For each, write the read-only SWD rows (no halt, no write) that would settle it on the radio, ours against the stock at the same dial frequency where it helps. The coordinator runs these; you run no device. Also write one test the owner can do by ear or eye in under 2 minutes for each (a known signal such as CHU on 7.850 or 14.670 MHz).
3. If a cause is certain from the code (a wrong word, a wrong table entry, a relay left in the wrong state), fix it in the smallest change, with a host test. Then build both images and quote their layout lines (see Checks). If none is certain, change no code.

## Leave alone

The panel and menu draw path, `ui_lcd_hy28.c` and the volume default (`panel-speed`'s). The clock tree in the fork's `main.c` and `spibus.h` (`parity-fix`'s), but say if a clock could cause this. The protocol and `web/`, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/rd-*`, never `/tmp`. Never copy the stock's code or listings into the repository: our own words. Stop every run you start, and stop a build still waiting for the lock near the end of your budget, and say so.

## Checks

Only if code changed: the host tests that cover it by name, `make -s -C firmware check`, then `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` once each. It waits for the shared lock; never start two. Then `tools/check-pmr171-layout.sh` on each ELF: quote the result lines, warnings at 37 each, bank 1 free. Commit and push after each step, in both repositories where both change (`git push -q -u origin rx-deaf` the first time in each).

## Report

`docs/reports/rx-deaf.md`, at most 35 lines:
- the stage table, ours beside the stock's;
- the ranked causes;
- the SWD rows and the owner's quick tests;
- any fix with its test, layout lines and bank 1 free;
- Next.

Commit it alone. Push the branch. Hand back at most 4 lines: the likeliest cause, whether it's fixed, and the first read or test to run.
