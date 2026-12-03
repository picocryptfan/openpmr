# datac-fit: can codec2's data modes run on the radio, and how (ARQ design, job 2's plan)

Agent: pmr171-dev, Opus xhigh (design and measurement for a modem the radio will run). Call budget 36, hard: about 5 for reading, 10 for item 1, 8 for item 2, 7 for item 3, the last 6 for item 4 and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 10:02 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/datac-fit`, branch `datac-fit` in main (from `datac-host`, 7eba0e6) and the fork (`uhsdr/`, from `pmr171`, 8379b3b8; read only). Read `docs/reports/datac-host.md` (30 lines: the API, the heap peaks, DATAC0 at 100% of the 256 KiB arena, DATAC1 1.27 MB, 230 KB at open, receive 69-164 ms of PC time a second of audio) and `docs/arq-design.md` §1 and §4. Search, don't read whole files: `firmware/datac/` (the API and `datac_heap.c`), `firmware/arena/arena.h`, the fork's linker script for the H743 (RAM regions and what fills them; the map from the last image build is `build/uhsdr/firmware-pmr171.map` if present), and how the FreeDV 700D copy in the fork is sized and scheduled (PendSV, `UiDriver_TaskHandler_HighPrioTasks`).

## What to do

1. **Where the receive time goes:** a host build of `test_datac` (or a small driver over `firmware/datac/`) with `-pg` into `$CLAUDE_JOB_DIR/tmp/df-*`, receiving 10 s of noise and 10 s with bursts in DATAC4, DATAC3 and DATAC1; gprof's flat profile, top functions a mode, split into acquisition (the burst search over silence), demodulation and LDPC.
2. **What it costs on the M7:** the hot functions from item 1 compiled one file at a time with the toolchain `tools/build-uhsdr.sh` uses (`-O2 -mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard`, into scratch, never a make), their inner loops' instructions counted from `objdump -d`, times calls a second, to a cycles-a-second estimate at 400 MHz for each mode, marked estimate with its method. Compare with the time FreeDV 700D gets today if a figure exists in `docs/reports/`. Say which parts fit the audio budget and which don't.
3. **What fills the RAM:** the heap from `datac_open` to a received frame, by caller (`ofdm_create`, the burst `rxbuf`, LDPC tables, FFT plans; `datac_heap.c` can log sizes with a caller tag or a backtrace on the host) for DATAC0, 3, 4 and 1; which are constant tables that could live in flash, which scale with the mode, which are codec2 being generous. Then the RAM the radio has: the H743's regions, what the image uses now, what a data mode could have while it runs (FreeDV, FT8 and SSTV don't run at the same time; the mode arena is shared), and whether the arena could grow for it without touching another mode.
4. **The plan:** for each mode, one of: runs on the radio as is, runs on the radio after named slimming (an FFT for the DFT, int16 LDPC, a lean receiver state, a cheaper acquisition, tables in flash), or runs in the app with the radio carrying audio (say how: Bluetooth carries no audio, so only USB audio on a laptop). With a guess at each slimming step's size in agent calls. Rewrite `docs/arq-design.md` §4's job rows 2 and 3 to match, and list the owner questions this raises, each with your recommendation and what happens if they say nothing.

## Leave alone

Every source file: this job measures and plans, it changes no code under `firmware/` (a scratch driver goes in `$CLAUDE_JOB_DIR/tmp/df-*`), nothing in the fork. The store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. No code copied from codec2 into our files.

## Checks

The coordinator's merge checks hold the build lock: don't run `tools/build-uhsdr.sh`, `merge-check.sh`, panelsim or a full make of the fork. Host builds of `test_datac` and its codec2 at `-j2` (the machine is shared). Single-file ARM compiles into scratch are fine. Commit and push the doc changes (`git push -q -u origin datac-fit` the first time). One commit per change.

## Report

`docs/reports/datac-fit.md`, at most 40 lines: the profile (top functions a mode, with shares), the M7 estimate a mode (marked estimate, with method), the RAM by caller and the radio's RAM, the plan a mode, the owner questions, Next. Branch pushed. Hand back at most 4 lines.
