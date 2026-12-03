# arq-burst: the SNR reading on a multipath channel, and 1 to 4 frames on one preamble

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for). Call budget 42, hard: about 4 for reading, 14 for item 1, 16 for item 2, the last 8 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 13:48 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-burst`, branch `arq-burst` in main (from `arq-steps`, daff23d) and the fork (`uhsdr/`; not changed). Read the arq-steps section of `docs/reports/arq-host.md` (lines 67-76: the measured readings, the per-mode table, item 3 and Next) and `docs/arq-design.md` §2 "Speed steps" and the burst lines (search "burst" and "preamble"). Search, don't read whole files: `firmware/datac/datac.c` (the per-mode table, `freedv_set_frames_per_burst` at line 48, the send at lines 100-110), `firmware/test/test_datac.c` (the `--snr` measurement), `firmware/test/test_arqmodem.c` (`sigma_at`, `hear`), and codec2's own channel model `firmware/third_party/codec2/src/ch.c` (its multipath options and how it fades; read it, don't copy it) and its burst receive (`freedv_set_frames_per_burst`, the OFDM receiver's burst state in `ofdm.c`).

## What to do

1. **Multipath:** the per-mode table was measured on AWGN. Measure the corrected reading on codec2's multipath-poor channel (MPP: two paths, 2 ms apart, 1 Hz Doppler; the same model `ch` uses, built as a host tool or called from a test, no codec2 code copied into our files) at the levels the step rule decides at (1 to 10 dB, several bursts each): say how far the corrected reading sits from the true SNR there, and whether a step-up on MPP lands in a mode that then fails (DATAC1's step-up at 8 dB off DATAC3; DATAC1 needs about +5 dB on MPP, `docs/arq-design.md` line 13). If it does, change the margin (a setting) or the rule so both channels hold, update §2 in a sentence, and add a test; if not, say so with the numbers. Add an MPP run of the rising case to `test_arqmodem` only if it fits under its 60 s a case.
2. **Frames on one preamble:** today each frame is its own burst (preamble, frame, postamble) and the receiver opens with 1 frame a burst. §2 says 1-4 frames on one preamble. Find out from codec2's receiver whether it can take a burst of a length it doesn't know in advance (for example frames per burst set to the most, with the burst ending at the postamble or at a lost sync), then make `datac_send` take 1-4 frames on one preamble and the receiver take them, with a test that each count is received whole at the step's floor plus 3 dB, and the air time saved per burst. If codec2's receiver can't do it without knowing the count, say what it would take (a count in the first frame, or the ARQ telling the receiver) and leave the code as it is.

No mode known in advance anywhere in the receive path: the finder stays honest.

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (nothing edited in the submodule), the TX path on the radio, `firmware/oproto/`, `firmware/cwtext/`, `web/`, the radio's flash store and its format, cryptdata version 2, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ab-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

By-name host tests any time (`run-arq run-arqsim run-arqx run-cryptdata`, `test_busy`, `test_datac`); `make -C firmware arqmodem` after each item (about 95 s of PC: run it in the foreground with the Bash tool's timeout at 300000). Host builds of codec2 at `-j2` (the machine is shared). Skip `make test`, but run `make -s -C firmware check` once at the end. Another job and the coordinator build the radio's images: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin arq-burst` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/arq-burst.md` (new; `arq-host.md` is full), at most 26 lines: the MPP readings against the true SNR per mode, whether a step-up fails there and what changed, item 2's finding and result (frames a burst, received whole or not, air time saved), any §2 change, the check counts before and after, PC time of `make arqmodem`, Next. Branch pushed. Hand back at most 4 lines.
