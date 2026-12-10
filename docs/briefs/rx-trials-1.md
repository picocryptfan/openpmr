# rx-trials-1: the decoders on air, receive only (FT8, FT4, JS8, the text decoders, APRS, NAVTEX, GPS)

Agent: pmr171-dev, Opus high (a new runner that talks to the radio, and judging what fails). Call budget 70, hard: 10 for reading, 20 for the runner and its host tests, 30 for device rows, 10 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its log; what a row can't show is said to be not known. Written 9 Dec 2026 by the coordinator.

## Why
To-do item 16 and README § "Built, not yet checked on the radio": every decoder was tested on a computer and none on air. The owner is away for two days; this needs nothing from them.

## The radio
It runs store-16's build (`/home/user/Work/pmr171-open-source/build/flash/store-16-9de6ba87.elf`), store valid, TX lock on. Its link is `/dev/ttyACM0` (nothing else uses it; check with `fuser` first). HF antenna through the tuner; the V/UHF antenna is on. Device hours: any time. Read `docs/device-runs.md` § Guards.

## Start
Worktree `/home/user/Work/pmr171-wt/rx-trials-1`, branch `rx-trials-1` (main only). Read by search: `docs/protocol.md` rows 0x09-0x0A (CAT), 0x40, 0x50, 0x90-0x9D, 0x98, 0x99, and how a client turns each decoder on; `pmr171/pmr171/oproto.py`, `transport.py`, `radio.py` (the link code to reuse); `docs/reports/ft8-rx.md` and `decoders-verify.md` (what was checked on the computer).

## What to do
1. **A runner**, `tools/rx-trial.py` (committed, with host tests in `pmr171/tests/` or beside it): per row it sets the frequency and mode, turns one decoder on, sends FT8_CLOCK from the PC's UTC where the decoder uses slots, collects the radio's pushes for a fixed time, turns the decoder off, and writes a raw log under `$CLAUDE_JOB_DIR/tmp/rxt-logs/` plus one summary line (decodes, per-slot counts, SNR range, frames lost or refused). It sends only an allowlist of frame types (frequency, mode, the decoder controls, the clock, subscriptions, state reads) and refuses anything else: never PTT (CAT 0x07), FT8_SEND, JS8_SEND, TEXT_SEND, a PACKET from the client, tune or carrier. A host test shows each refused type is refused.
2. **Rows**, receive only, at most 60 minutes of radio time in all; pick each frequency inside the ham band, from the usual calling frequencies: FT8 on 40 m and 80 m (8 slots each), FT4 on 40 m (8 slots), JS8 Normal on 40 m (5 minutes), the CW decoder on a CW signal you find on 40 m by SPECTRUM (3 minutes), RTTY and PSK31 if a signal is found (3 minutes each, else say none found), APRS on 2 m at the region's APRS frequency (10 minutes), NAVTEX at 518 kHz (5 minutes, if the radio tunes there), GPS state (one read: module present or not, fix or not).
3. **For each row**: worked (decodes that pass the decoder's own checks), heard nothing (with the S-meter and spectrum showing whether there was a signal), or failed (refused, a crash, the link lost, garbage). A failure gets its evidence and the likely place in the code, by search; **no fixes in this job**: fix jobs follow from your report.

## Privacy
Decodes hold other people's callsigns and grid squares. Raw logs stay in scratch; the committed report and tests hold counts, SNR ranges and frame types only, never a callsign, a grid or a message text.

## Leave alone
Firmware code, `uhsdr/`, `firmware/`, `web/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. No flash write, no SWD writes (SWD reads through `tools/capped.sh` only if a row needs one), no key-up of any kind. Scratch under `$CLAUDE_JOB_DIR/tmp/rxt-*`.

## Report
`docs/reports/rx-trials-1.md`, at most 40 lines: the runner and its tests (count), a table of the rows (frequency, minutes, result, counts), each failure with its evidence and the likely code, what's left. Commit and push branch `rx-trials-1` after each item. Hand back at most 4 lines: the rows that failed first.
