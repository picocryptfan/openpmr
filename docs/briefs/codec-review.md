# codec-review: the codec's share of the soft I2C bus, reviewed before any image with it is flashed

Agent: pmr171-dev, Opus xhigh. Call budget 26, hard: about 16 for reading and tracing the paths, the last 10 for the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:11 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/codec-bus.md` § After.

## Why

codec-bus put the WM8731-class codec's register writes on the soft I2C bus (PH7/PH8), which also carries the expanders, the Si5351 and the serial EEPROM holding this unit's calibration. Our firmware must never write that EEPROM, and an audio interrupt must never start a codec write in the middle of another transaction. This review is the gate before any image holding codec-bus is flashed.

## Read only

- `docs/reports/codec-bus.md` (all of it), `docs/reports/expander-bus.md` (how the glue holds the bus).
- Here: `firmware/codec/`, `firmware/softi2c/` (the EEPROM rule) and their tests; `git log --oneline -12 -- firmware/softi2c` (codec-bus pushed `3b76d45` and reverted it in `9058655`).
- Fork, branch `pmr171`: `git -C uhsdr diff d51c2ff2..93dcae97` (codec-bus's whole change), then `drivers/pmr171/pmr171_expander_glue.[ch]`, `codec.c` (`Codec_WriteRegister`, `Codec_ReadyForIrqCall`, `Codec_RestartI2S`, `Codec_Reset`) and every caller of the glue's bus functions, open by function. The EEPROM check in the fork's Makefile or `tools/` that `firmware-pmr171` runs.

## What to review

Worktree `~/Work/pmr171-wt/codec-review`, branch `codec-review` here, the fork at its `uhsdr/` on branch `codec-review` from `origin/pmr171` (the coordinator makes both and sets the commit identity). No code changes: findings only.

1. The EEPROM: can any path from the codec code, or anything codec-bus touched, put a write on the bus at 7-bit 0x50-0x57 or the reserved addresses, or reach the bus without softi2c's rule? Is `softi2c` byte-for-byte what it was before `3b76d45`? Does the build's EEPROM check still catch a write path to the part, given the name-suffix miss codec-bus hit (`softi2c_write` matched inside `wm8731_softi2c_write`): can a real write path hide the same way?
2. Bus sharing: every place an interrupt can call into the codec, the expander glue or the Si5351 code. Is the "bus held" flag set before the first edge and cleared after the stop on every path, early returns and NAKs included? Can a main-loop transaction and an interrupt both see the bus free (check then set, not atomic)? Can an interrupt write start between a main-loop transaction's bytes?
3. `Codec_RestartI2S` writes from an interrupt without `Codec_ReadyForIrqCall`; its write is dropped when the bus is busy. What does a dropped write leave the codec in (no audio until the next restart, a wrong format), and how often can it happen?
4. Failure handling: a missing ACK is counted and shown; check no loop without a cap, no hang with the bus held, and that a NAK mid-sequence in `Codec_Reset` leaves the bus released.
5. Anything else in the diff that could harm the board or the calibration.

## Leave alone

No device, no `openocd`, no flashing, no builds unless a finding needs one to confirm (then one, through `tools/build-uhsdr.sh`). No code commits. Commit nothing from `vendor/` or `swd/`, no stock disassembly, no values from this unit.

## Checks

- Before handing back, list the processes in your worktree and stop yours by pid.
- One docs commit of the report, plain one-line message, no trailers; `git push -u origin codec-review`.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

Report at `docs/reports/codec-review.md` (at most 50 lines): findings ranked most severe first, each with file and function, the failure it causes, how likely, and the fix; a verdict line: safe to flash as merged, safe after named fixes, or not safe; Next. Hand back at most 15 lines.

## After

The coordinator merges `codec-review` and puts any named fix first in the building lane before an image with codec-bus is flashed.
