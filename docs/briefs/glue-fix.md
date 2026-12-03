# glue-fix: the glue review's nine findings (hop in TX, crypt's clear voice, the hop LO offset and the rest)

Agent: pmr171-dev, Opus high (retuning beside the TX path, what goes on air in clear). Call budget 50, hard: about 5 for reading, 8 for item 1, 8 for item 2, 10 for item 3, 6 for item 4, 8 for item 5, the last 5 for the report. Items in this order; stop an item that grows past its share plus 4 and put it in Next. Written 3 Dec 2026 06:43 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/glue-fix`, branch `glue-fix` in main and the fork (`uhsdr/`), both from the coordinator's local merge of hop-glue, noise-tools-2 and release-tools-2 (not yet pushed: a merge check runs on it). Read `docs/reports/glue-review.md` (all, 33 lines: each finding has its file, line and fix) and `docs/reports/hop-glue.md`. Then only the lines each finding names; search, don't read whole files.

## What to do

1. **Finding 1, no retune in TX:** `Pmr171Hop_Tick1ms` does nothing while `ts.txrx_mode` isn't RX (and clears `run.have`, so it retunes on the next receive tick); `Pmr171Hop_Changed` with Hop set on in TX starts nothing until receive. A host test if the glue has a host build; otherwise say how the device run checks it.
2. **Finding 2, Crypt on and clear voice or text:** until FreeDV and JS8 are sealed (a later job), with Crypt on, FreeDV key-up and JS8_SEND are refused the way the TX policy refuses, with a short reason ("Crypt: voice not sealed", "Crypt: JS8 not sealed", or shorter to fit) on the status bar and to the app as an ERROR the sender hears; nothing keys. Find every other path that sends our own data on air with Crypt on (FT8 free text, CW text, beacons, RTTY or PSK if built) and refuse those the same way unless they are sealed. With Crypt off, nothing differs from now. Host tests where a glue has one (`test_send_glue`, `test_aprs_glue`).
3. **Findings 3 and 4, where hopping tunes:** the hop path tunes through the same dial-to-LO offset as UHSDR (`RadioManagement_Dial2TuneFrequency` in RX: translate, CW offset, RIT), computed when Hop starts or the mode changes; while Hop runs, a frequency change from the dial, CAT or the app doesn't retune the LO or switch the band filters off the cell (say which you chose: skip, or restart the hop from the new dial when Hop start is 0); at Hop off the LO goes back to the dial's tune frequency, not the frequency from before Hop. Correct the hop-glue report's line on `Pmr171Pll_Tune`.
4. **Finding 5, the retune out of SysTick:** SysTick only pends a low-priority interrupt (PendSV if FreeRTOS isn't using it, or a spare vector) that runs the retune; name the vector and its priority, and say why nothing else uses it. The DWT counts stay.
5. **Findings 6 to 9:** one 64-bit ms count kept in SysTick and read with IRQs off, used by both the crypt and the hop glue (6); the Crypt key row restarts Hop and reloads the keys like KEY_SET (7); `sealed_only` applies only with Crypt on, and with Crypt off a frame that doesn't open with a held key passes as master passed it (8, the design's table at `docs/hop-crypt-design.md:115` gives "clear and sealed" as the default, so Crypt off means all clear); a hop mute of its own, ORed where the audio driver reads `ts.audio_dac_muting_flag` (9). `test_cryptlink` cases for 8.

## Leave alone

`firmware/cryptdata/`, `firmware/crypt/`, `firmware/txprotect/`, `firmware/hop/hop.c` and `hopsync.c` read only, but small API additions with tests. The TX path beyond refusing. The flash, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. No values from this unit; made-up keys in tests. Another job, noise-tools-3, works in the protocol's state pushes, `web/` and the DSP panel: add beside theirs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/gf-*`.

## Checks

By-name host tests any time (`make -s -C firmware run-hopsync`, `test_hop`, `test_hoprun`, `test_cryptlink`, `test_send_glue`, `test_aprs_glue`, `test_oproto`, any you touch) and `node --test web/test/` if `web/` changes. The coordinator's merge check holds the build lock until about 07:30 UTC: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. A syntax check of the changed fork files is allowed without the lock: each file's compile command from the image's `make -B -n` (as `tools/check-boolorder.py` gets them; its `main` shows how) with `-fsyntax-only`, all files in one script call, never a full make. PMR-171 includes inside `#ifdef PMR171_BOARD`, UHSDR headers before any firmware header that takes `<stdbool.h>`. Hand back the build commands as not run. Commit and push after each item, the fork first (`git push -q -u origin glue-fix` the first time in each).

## Report

`docs/reports/glue-fix.md`, at most 30 lines: each finding with its commits and tests (by name, with counts), what refuses and how the sender hears it, the vector and priority for the retune, what's left; Next (the ARM builds and panelsim, not run; the receive-only device run timing the retune with DWT; sealing FreeDV and JS8). Branches pushed (the fork first). Hand back at most 4 lines.
