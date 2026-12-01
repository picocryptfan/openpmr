# rx-waterfall: the spectrum and waterfall's lag and resolution, and the audio interrupt's rate

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 55, hard (room for the checks run): about 8 for reading, 33 for measuring, code and tests, 6 for the checks, the last 8 for the plan and the report. Items are in priority order: if calls run short, the last ones go undone. Measure before you change anything, and keep each fix small: the last two jobs on this screen ran out of calls with half their items left. Written 1 Dec 2026 16:38 UTC by the coordinator. Building lane, both repositories. Worktrees and base commits in the start message: `master` and fork `pmr171` with `rx-spectrum` merged.

## Why

Image I (fork `d388ab53`) has been on the radio since 16:25 UTC. The owner, about 16:31 UTC: "The sound is great ... But the spectrum and waterfall still need work its laggy and low resolution. The blue rectangle is still there". `rx-spectrum` has since removed the blue box (UHSDR's AGC box) and done the layout. It didn't measure or fix the waterfall (`docs/reports/rx-spectrum.md` Next). `diag` at 16:25:34 (`~/Work/pmr171-re/swd/runs/20261201T162534Z-diag-image-i-later.txt`): `dim_ticks`, the audio interrupt's count, moved 332 in 1 s, against about 1500 expected. The spectrum's samples come from that interrupt.

## Read only

- Reports: `docs/reports/rx-spectrum.md`, `docs/reports/rx-sound.md`, and `docs/briefs/rx-sound.md` item 5a (the owner's words on the waterfall, and what to measure).
- The mockup's `drawSpec`, `drawWf`, `PAL` and `wfShift` (`docs/screen-mockup.html`).
- In the fork:
  - UHSDR's `ui_spectrum.c`: the FFT, the trace, the waterfall and how often each is drawn.
  - The panel driver `ui_lcd_st7789.c` / `ui_lcd_hy28.c` under `PMR171_BOARD`: the SPI clock, DMA or polled writes, and window writes.
  - The audio interrupt's driver and its block size.
  - Where `dim_ticks` is counted, and what the `diag` decoder's "about 1500 expected" is based on (`tools/swd/run.py`).

## What to do

1. **The audio interrupt's rate:** from the code, say what sets it (sample rate, block size, DMA half and full transfers) and what it should be. Then say whether 332 a second means a fault (an interrupt blocked by long display writes with interrupts off, a clock set wrong) or a wrong expectation in the decoder. The sound is good, so a wrong sample rate is unlikely: check it anyway. Fix it if it's a fault, or correct the decoder if it isn't. Add whatever one `diag` read would need to settle it.
2. **Measure the screen's cost:** in a table in the report, with the numbers from the code:
   - the SPI clock and bytes per second, and polled or DMA;
   - the time to write the waterfall area (320 by 120) and the spectrum area (320 by 60);
   - the FFT size and bins per screen column;
   - whether a column or a row is repeated;
   - the palette's colour steps;
   - the lines a second at each waterfall speed;
   - how a new line reaches the screen: the whole area rewritten, a shift, or one line.
3. **Fix what's cheap, in this order:**
   - The audio fix from item 1.
   - One data line per waterfall row, and each column its own bins, taking the strongest of the bins it covers, never a repeated pixel.
   - The palette's smooth steps, as the mockup's `PAL`.
   - Writes as one window per line or area (no per-pixel commands), by DMA if the driver allows it without risk.
   - The SPI clock as high as the ST7789's write cycle allows, with the margin you choose stated.
   - The fast speed near 25 lines a second with no tearing.

   What isn't cheap goes in Next with its cost.
4. **The trace's smooth edges and the centre line** (`docs/reports/rx-spectrum.md` Next 2), as `drawSpec`.
5. **The Spectrum panel** (BW held): its rows drive the settings items 2-3 settle, and lose their ` *` mark.
6. **Plan** in `docs/device-runs.md`: a `diag` read after the next flash (the interrupt's rate), then the owner watches the waterfall at each speed and says how it scrolls.
7. **Report** `docs/reports/rx-waterfall.md`, at most 40 lines: the measurements table, each item with its commits and tests, the warnings, Next.

## Leave alone

No device calls. No TX path, `firmware/txpolicy/`, `firmware/expander/`, `firmware/keys/`, the band list and mode code (another job may change them in parallel). Never write the serial EEPROM or flash sectors 0, 14 or 15. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits, one run: `setsid nohup tools/job-checks.sh . >/dev/null 2>&1 &`, then find its pid with `pgrep -n -f 'job-checks.sh \.'` (not `$!`, which is setsid's) and wait on it in one call (`timeout 590 tail --pid=<pid> -f /dev/null; cat build/job-checks.txt`, again if it is still running). If its builds are still queued after two waits, hand back with the pid and `build/job-checks.txt`; the coordinator finishes them. Warnings within `tools/warnings-baseline`, or the report names each new one; the layout, EEPROM, pin and bool-order checks pass; panelsim 9/9.

## Done when

Branch `rx-waterfall` is pushed in both repositories with the checks passing. Hand back at most 8 lines.
