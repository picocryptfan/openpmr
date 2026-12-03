# audio-eq: receive and TX EQ, a TX compressor, passband edges in 50 Hz steps, as host cores (roadmap 15 and 27)

Agent: pmr171-dev, Opus high (audio code a later job puts in the audio interrupt). Call budget 40, hard: about 5 for reading, 12 for item 1, 10 for item 2, 8 for item 3, the last 5 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 07:22 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/audio-eq`, branch `audio-eq` in main (from master 5e5d1c5). The fork is read, not changed, in this job. The owner wants the stock firmware's features kept and heavily improved; the stock radio has mic gain, compression, bass and treble (`docs/stock-firmware.md`, search "CMP" and "BAS, TRB"), and UHSDR has its own bass and treble and TX compressor. Search, don't read whole files: in the fork, how UHSDR does RX and TX bass and treble (search `bass` and `treble` in `drivers/audio/audio_driver.c`: the biquads, the sample rate they run at, the block size) and its TX compressor (`tx_comp_level`, `alc`), and the fork's own host-core style (`firmware/` cores such as `firmware/vox/` or the notch's `pmr171_notch.c`, `firmware/Makefile` for how a core and its `test/test_*.c` are added).

## What to do

1. **An EQ core:** `firmware/audiofx/`: a few bands (a low shelf, peaking bands and a high shelf; say how many and where, with reasons) from the RBJ cookbook formulas, gains in dB as settings, coefficients computed only when a setting changes, one call per audio block in float32 (the radio's DSP type); one instance for receive, one for TX. UHSDR's bass and treble are its first two bands with the same meaning, so the stock's BAS and TRB still read right. Tests: the gain at each band's centre within 0.2 dB, flat with all gains at 0 (within 0.01 dB), stable at the extremes (-20 and +20 dB), and the cost per block in multiplies.
2. **A TX compressor:** RMS level, threshold, ratio, attack and release, make-up gain and a hard ceiling, one call per block; a setting of 0 is off and passes the audio unchanged. Say how it sits against UHSDR's ALC so the two don't fight. Tests: a step up and down with the attack and release times within 10 percent, the ceiling never exceeded, off bit-exact.
3. **Passband edges in 50 Hz steps:** from a low and a high edge, the coefficients of a band-pass the receive path could use in place of a fixed width (FIR by windowed sinc, or a biquad cascade; say which and why, with its tap count or order and the cost at UHSDR's rate). Tests: the -6 dB edges within 25 Hz of the asked edges for SSB and CW cases, the stopband at least 50 dB down one 300 Hz step outside. If it doesn't fit, its design in the report and the core in Next.

## Leave alone

The fork (`uhsdr/`, read only), the TX path, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`, `web/`. No device, no `openocd`, no USB serial port. Another job works in `firmware/sat/`. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ae-*`.

## Checks

By-name host tests any time (`test_audiofx` and any you add; `make -s -C firmware check test` is allowed, host only, no lock). The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin audio-eq` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/audio-eq.md`, at most 30 lines: each core's API in a line or two, the band plan, the test cases by name with counts and the measured errors, the cost per block, how each would go into the fork (where in `audio_driver.c`, which settings rows and menu items; the rows not taken), and Next. Branch pushed. Hand back at most 4 lines.
