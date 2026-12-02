# birdies: two spurs that sit at the same place on the spectrum wherever the radio tunes, and the spectrum's labels

Agent: pmr171-dev, Opus high (diagnosis of the receive chain). Call budget 22, hard: about 14 for reading and working it out, 3 for a small fix if one is clear, the last 5 for the report. Written 2 Dec 2026 21:35 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/birdies`, branch `birdies` in main and in the fork (`uhsdr/`), from master 6cc75db and fork 05908c8c. The owner's photo of image Z is `$CLAUDE_JOB_DIR/tmp/bd/photo.jpg` (Read it; never commit it). Search the fork and `docs/hardware-reference.md`; don't read whole files.

## What the owner saw (2 Dec 2026, 21:32 UTC, image Z)

"Those two birdies stay on the band no matter where you are." The photo: VFO A 7.108.000 LSB, 3.2k, step 1 kHz. Spectrum labels 7.084 at the left edge and 7.132 at the right (48 kHz across, 8 grid divisions of 6 kHz). Two wavy traces in the waterfall, each zig-zagging in frequency over time: one at about 7.097 by the labels (about 11 kHz below the labels' centre) and one at about 7.128 (about 20 kHz above it). The orange tuning line and the amber passband sit at about 7.119 by the labels, not at 7.108: so the labels and the line disagree by about 12 kHz, which looks like the receive's frequency shift (UHSDR's translate, a quarter of the sample rate) counted in one and not the other. These are pixel estimates from a photo: say so where they matter.

## What to do

1. **Labels and line.** From the code: where the IQ centre (the LO) is, where the tuned frequency sits against it (the translate's size and sign), how the spectrum's edge labels are computed and how the tuning line and passband are placed. Which of the two is wrong, with file and line. If the fix is a few lines and clearly right, make it with a host test or panelsim scene showing the labels and the line agree; otherwise describe it.
2. **The two traces.** Place them against the LO in kHz using item 1. List the sources in our image that could put a spur at a fixed offset from the LO, wavering in frequency: the translate (an LO leak or DC offset showing at the shifted place), the IQ image of anything fixed, the Si5351's spread-spectrum setting (is it on?), PWM timers (the fan on PG12, the backlight, any beeper) and their harmonics and aliases at the IQ sample rate, the display's SPI and DMA, the codec's clocks, the switching regulators in the hardware reference. Rank them by how well they fit both offsets and the zig-zag (a triangle sweep fits spread-spectrum clocking or a regulator's spread spectrum). Say what in the code or the hardware each points to, and what change would move or remove it.
3. **Tests for the owner**, each one quick, that tell the ranked causes apart (for example: the antenna off; the screen dimmed; the fan stopped; the span or sample rate changed; the radio on battery against on its charger), and what each answer would mean.

## Leave alone

Every write to the radio's flash, the store, the keys, the TX path and PTT, `tools/swd/`, the serial EEPROM. No device, no USB serial port, no SWD (the owner is using the radio). Scratch files under `$CLAUDE_JOB_DIR/tmp/bd-*`. PNGs and photos are never committed. Other jobs work at the same time on the keys and mode glue (mode-menu) and `firmware/wspr/` (wspr-speed): leave those.

## Checks

Only if you make the item 1 fix: the host test by name, and panelsim `check.py` after `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true` in the same command, once; if it times out, say so. No ARM build. Commit and push after the fix, the fork first.

## Report

`docs/reports/birdies.md`, at most 30 lines: item 1 with the code lines and the fix or its description; item 2's ranked list with the offsets; item 3's tests with what each answer means; Next. Branches pushed. Hand back at most 5 lines.
