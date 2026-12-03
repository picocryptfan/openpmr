# arq-steps: a true SNR reading per mode, so the ARQ's speed steps climb, and the rising case passing

Agent: pmr171-dev, Opus high (a protocol the radio will key TX for). Call budget 42, hard: about 4 for reading, 16 for item 1, 12 for item 2, 4 for item 3, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 12:42 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/arq-steps`, branch `arq-steps` in main (from `data-busy-2`, 3488f95) and the fork (`uhsdr/`; not changed). Read the data-busy-2 section of `docs/reports/arq-host.md` (lines 56-66: "Why the steps stop" and Next) and `docs/arq-design.md` §2 "Speed steps" (lines 50-53). Search, don't read whole files: `firmware/datac/datac.c` (where `snr_db` is set from `freedv_get_modem_stats`, near line 193), `firmware/test/test_datac.c`, `firmware/test/test_arqmodem.c` (`sigma_at`, the rising case, its step checks), and in `firmware/arq/arq.c` where a frame's SNR picks the step.

## What to do

1. **The reading:** codec2's estimate for DATAC3 reads 7.4-7.9 dB at a true 15 dB in 3 kHz (DATAC4 13.5). In `test_datac`, measure each mode's estimate (DATAC0, DATAC4, DATAC3, DATAC1, and DATAC13 if datac carries it) against the true SNR in 3 kHz at several levels (for example 0, 5, 10, 15, 20 dB, several frames each, the noise set as `test_arqmodem`'s `sigma_at` does), and say whether the error is an offset, a slope or a ceiling. Then a per-mode correction in datac (a table keyed by mode, applied where `snr_db` is set, the raw value kept if the ARQ or the app needs it), with a test that the corrected reading is within about ±1 dB of the true SNR over the range the steps use (a ceiling you can't correct: say where it is and what the step rule must do about it).
2. **The steps:** the step rule reads the corrected value, with §2's margins unchanged unless the measurements show they're wrong (then say why and update §2 in a sentence). The rising case gets a message long enough to climb to DATAC1 after reaching 15 dB, and its step and step-up checks pass; a falling case (15 dB down to 0) too if it fits, checking it steps down at once. Each case under its 60 s check.
3. **Optional, if the budget allows:** several frames a burst with codec2's own preamble and postamble TX calls, as §2 describes; otherwise put it in Next with what you found.

No mode known in advance anywhere in the receive path: the finder stays honest.

## Leave alone

The fork (`uhsdr/`), `firmware/third_party/codec2` (nothing edited in the submodule), the TX path, `firmware/oproto/`, `firmware/cwtext/`, `web/`, the radio's flash store and its format, cryptdata version 2, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. No codec2 code copied into our files. Scratch files under `$CLAUDE_JOB_DIR/tmp/as-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

By-name host tests any time (`run-arq run-arqsim run-arqx run-cryptdata`, `test_busy`, `test_datac`); `make -C firmware arqmodem` after items 1 and 2 (about a minute: run it in the foreground with the Bash tool's timeout above its length). Host builds of codec2 at `-j2` (the machine is shared). Skip `make test`, but run `make -s -C firmware check` once at the end. Another job and the coordinator build the radio's images: no `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin arq-steps` the first time). One commit per change: never a test file in the report's commit.

## Report

Add an "arq-steps" section to `docs/reports/arq-host.md`, at most 12 lines, keeping the file at most 78: the measured error per mode (a short table or one line each), the correction and its test, the step rule's change, the rising (and falling) case's results (frames, retries, air time, top step, PC time), item 3 or why not, any §2 change, the check counts before and after, Next. Branch pushed. Hand back at most 4 lines.
