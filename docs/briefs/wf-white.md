# wf-white: on image AB the waterfall shows only white; find why

Agent: pmr171-dev, Opus high (the receive path on the owner's radio). Call budget 24, hard: 4 for reading, 14 for the search, 6 for the report. Written 4 Dec 2026 00:17 UTC by the coordinator. If you pass about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## What we know

- The owner, 4 Dec 2026 about 00:16 UTC, on image AB: "waterfall only just produces white". Nothing more yet. I've asked whether the spectrum line and the audio look and sound normal, and whether taking the antenna off changes it.
- Image AA (master 501feac, fork 96ead058) drew a waterfall. On AA the owner said the radio "isn't hearing anything" and there were birdies.
- Image AB (master 1a251eb5, fork f049ff69) is AA plus these branches:
  - rx-bandsel: expander 2 reads 0x1848 in receive, so the RF path is switched in for the first time;
  - set-hang;
  - panel-speed: the 320 x 40 RAM band the panel draws through, and the SPI timing;
  - parity-fix: PLL2/3 on the medium VCO, flash latency 3, the SPI kernel at 64 MHz, shorter waits;
  - band-check.
- `diag` on AB read problems none, and expander 2 at 0x1848.

## What to do

Find the cause, or rank the suspects with the evidence for each. Use `git -C uhsdr diff 96ead058 f049ff69` and `git diff 501feac 1a251eb5 -- firmware`, and search them; don't read whole files. Look at least at:
1. **The waterfall's draw path through panel-speed's RAM band**: its rows, its clip, its palette and colour lookup, and its flush.
2. **The clocks**: whether parity-fix's PLL2 or PLL3 change moved the SAI or codec clock, or the sample rate the spectrum assumes. Give the numbers.
3. **The levels**: with expander 2 now switching the RF path in, whether the spectrum's input clips, or the waterfall's scale settles to white. Say what defaults the store gave (`diag` says every setting is at its default), and how UHSDR scales the waterfall.
4. Anything else in the diff that writes the waterfall's buffer or its colour table.

If panelsim can show the waterfall, run it on AB through the cap and compare it with AA. A panelsim scene with a waterfall that passes means the draw path alone is not the cause; say so.

For each suspect, name an existing `tools/swd/run.py` row, or a `symbol` read of a named variable, that would tell them apart. Reads only: no halt, no write. Give the variable names and the values each suspect predicts.

## Leave alone

No device, no `openocd`, no USB, no key-up. Change no code; if the fix is clear and small, describe it in the report. Don't touch `STATUS.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/wf-*`, never `/tmp`. Run any test or panelsim through `/home/user/Work/pmr171-open-source/tools/capped.sh`, and don't raise the cap.

## Report

`docs/reports/wf-white.md`, at most 30 lines:
- the suspects, ranked, each with its evidence (file and line), and how sure;
- the SWD reads that settle it, and the values each predicts;
- the fix you'd make;
- Next.

Commit it alone, and push with `git push -q -u origin wf-white`. Hand back at most 4 lines.
