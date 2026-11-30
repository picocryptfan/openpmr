# encoder-2: a tuning knob that never hops back

Agent: pmr171-dev, Opus high (code that runs on the radio). Call budget 30, hard: about 6 for reading, 16 for code and tests, 3 for builds, the last 5 for docs and the report. Written 30 Nov 2026 05:00 UTC by the coordinator. Building lane; both repositories if item 2 changes the fork.

## Why

The owner, 30 Nov 2026: "the encoder is a known problem on this radio. it hops back sometimes when your going the other way. fixing that would be awesome".

The device read `~/Work/pmr171-re/swd/runs/20261130T045128Z-watch-encoder.txt` (5 detents each way, GPIOD sampled about every 0.45 ms) shows:
- Each detent is a full cycle of 4 states. The rest state is A=1 B=1 (A is PD4, B is PD5).
- Clockwise, A falls first: 11, A0 B1, 00, A1 B0, 11. Counter-clockwise, B falls first.
- A detent's cycle takes 60-150 ms, with detents 0.8-1 s apart in this test. No bounce was seen at this sample rate; shorter bounce can't be ruled out.
- The stock counts at A edges only, +2 per detent, clockwise up. Ours does the same: `firmware/keys` `keys_quad_edge`, A edges with B sampled.
- The runner listed one 94 ms detent as a blip, under `--min-ms` 100.

## Read only

- `firmware/keys/` (the encoder part and its tests); `docs/hardware-reference.md`, the Encoder bullet (search `Encoder** (stock`); `docs/pin-map.md` rows for PD4 and PD5.
- The fork: `drivers/pmr171/pmr171_keys_glue.c` and `pmr171_tune_glue.h`, and the UHSDR dial code they feed (search for where the encoder count is read).
- `tools/swd/run.py`: the `watch` row's encoder set and `WATCH_MIN_MS` (search, don't read the whole file).

## What to do

1. **A full-state decoder in `firmware/keys`.**
   - It reads both pins and keeps the last state.
   - A table takes only valid single-bit steps; a two-bit jump is ignored.
   - It gives one step per detent, only when it reaches the rest state 11 after a full valid cycle in one direction. Bounces between neighbouring states cancel.
   - Feed it either from EXTI on both PD4 and PD5, or from a fixed-rate poll of 1-2 kHz on a timer the firmware already runs. Either way, read both levels in the handler. Before using EXTI line 5, check that no other port's pin claims it, in our pin map and in the stock's set-up. Pick one and say why in the report.
2. **What UHSDR sees.** The fork's dial glue gives UHSDR the count per detent its dial code expects. Say what that is and how it's met. Clockwise raises the frequency.
3. **Host tests:**
   - clean cycles each way at the record's timing;
   - 1-20 bounces on either pin at each edge, 5 µs to 2 ms long;
   - a reversal mid-detent and a reversal at rest;
   - a missed state;
   - a fast spin, 10 ms per detent;
   - a reversal right after a detent never gives a step the wrong way.
   The existing keys tests pass, or the report says why each was changed.
4. **The runner.** `watch --set encoder` gets a default `--min-ms` of 10, and the summary prints detents (full cycles each way) next to the stock count. Add tests on the stand-in.
5. **Docs, in their own commit.** The hardware reference Encoder bullet: 4 states per detent, the rest state, which pin leads each way, the stock's +2 per detent, and our decoder.
6. **Report** `docs/reports/encoder-2.md`, at most 40 lines: the decoder, the feed and why, what UHSDR gets, and the commits the checks ran on.

## Leave alone

- No device calls: no `openocd`, no runner commands against the probe.
- No config ids.
- The pin allow-list changes only for PD5 as an EXTI input, if item 1 needs it, and the report says why.

## Checks

On the final commits:
- `make -C firmware check test`
- `~/Work/.venv/bin/python -m pytest -q tools/swd`
- If the fork changed: `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay 37 and 37, or the report says why.

## Done when

Branch `encoder-2` is pushed, with the checks passing, from worktree `~/Work/pmr171-wt/encoder-2` (from `origin/master`; the fork's at `~/Work/pmr171-wt/encoder-2/uhsdr` from `origin/pmr171`). Hand back at most 10 lines.
