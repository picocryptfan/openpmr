# rx-trials-2: the decoder rows of rx-trials-1, without the link's control

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 60, hard: 8 for reading, 12 for the runner's new path and its tests, 32 for device rows, 8 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026). Written 10 Dec 2026 by the coordinator.

## Why
rx-trials-1 (`docs/reports/rx-trials-1.md`, this branch: read it whole) was blocked: tuning and decoder control over the link need the operator to accept a prompt on the radio, and the owner is away for two days. Two routes need no control: the stock-style CAT frames (0x09 frequency, 0x0A mode: the coordinator's key-up scripts used them on 9 Dec with no prompt), and the decoders' own settings in RAM.

## Start
Same worktree and branch: `/home/user/Work/pmr171-wt/rx-trials-1`, `rx-trials-1` (main only). Read by search: `firmware/cat/cat_proto.h` (`enum cat_mode`), how a CAT mode becomes a radio mode and which decoder each mode turns on; `pmr171_ft8_mode` (fork `ui_configuration.c:414`, its readers) and any other decoder's setting variable; `docs/device-runs.md` § Guards and the paragraph on RAM settings.

## What to do
1. **The runner's CAT path**: `tools/rx-trial.py` tunes by CAT 0x09 and 0x0A instead of STATE_SET when asked (`--cat`), still listen-only on the link for the pushes. The allowlist grows by exactly those two CAT frames; CAT 0x07 (PTT) and every other CAT command stay refused, with a host test.
2. **Decoders by their settings**: where a decoder follows the mode (CW, and any other), CAT's mode is enough. Where it follows a setting (FT8, FT4 and JS8 by `pmr171_ft8_mode`), write that variable alone in RAM over SWD with the core running (address from the radio's ELF, `/home/user/Work/pmr171-open-source/build/flash/store-16-9de6ba87.elf`, by `nm` or `gdb -batch -nx`), read it back, and put the original back after the row, then a CAT frequency change so a save follows, and read it back once more. Nothing else is written over SWD. Never simulate a key, never answer or clear the control prompt, never write `opctl` state.
3. **Rows**: rx-trials-1's nine rows (`tools/rx-trial-rows.txt`), each one run by whichever route turns its decoder on; a decoder neither route reaches is "needs the owner" (the batch in rx-trials-1's Next). Same limits: receive only, at most 60 minutes of radio time, frequencies inside the ham bands.
4. **For each row**: worked, heard nothing (with the S-meter and spectrum), or failed (with evidence and the likely code, by search). No fixes in this job.

## Privacy and leave alone
As rx-trials-1's brief: counts, SNR ranges and frame types only in anything committed; raw logs in `$CLAUDE_JOB_DIR/tmp/rxt-*`. No firmware or app code, no flash write, no key-up of any kind, no SWD write but item 2's.

## Report
Add `## rx-trials-2` to `docs/reports/rx-trials-1.md`, at most 30 lines: the CAT path and its tests, the rows' table, each failure with its evidence, what still needs the owner. Commit and push after each item. Hand back at most 4 lines: the rows that failed first.
