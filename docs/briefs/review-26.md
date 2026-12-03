# review-26: SSTV send, WeFax, the passband edges, the satellite pass list, and the bank 2 move

Agent: pmr171-dev, Opus xhigh (a review of a new TX audio source and shared flash layout). Call budget 40, hard: about 6 for reading the reports, 30 for the review, the last 4 for the report. Review only: change no code. Written 3 Dec 2026 09:40 UTC by the coordinator. Past about 150k tokens of context with work left: write what you have, push and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/review-26`, branch `review-26` in main (from master, 85b109c) and the fork (`uhsdr/`, from `pmr171`, 8379b3b8). The last review covered main f54e7ad and fork a9506df4 (`docs/reports/review-25.md`, 26 lines, read it first so nothing is reported twice). This one covers `git diff f54e7ad 85b109c -- firmware web pmr171` (50 files, tests included) and `git -C uhsdr diff a9506df4 8379b3b8` (24 files). The jobs' own reports say what each part meant to do: `docs/reports/sstv.md` (the "SSTV send" section), `docs/reports/wefax.md`, `docs/reports/sat-track.md` (the sat-2 part), the afx-3 part of the audio report (search `afx-3` in `docs/reports/`), `docs/reports/review-25.md`'s Fixed section. Read diffs by file, not whole.

## What to look for, most important first

1. **TX:** SSTV send as a TX audio source (`pmr171_dec_glue.c`, the FT8 glue's hook in the audio interrupt, the ring): it never keys by itself, stops at its last row and when the operator lets go, every TX protection and the TX range check still hold, Crypt refuses it, the RX-only image has none of it, no data race between SSTV_PUT in the main loop and the interrupt's reads of the ring.
2. **The bank 2 move** (fork commits 319907a2 and 26062f4c's neighbours: UHSDR's fonts in `ui_lcd_hy28_fonts.c` and `ConfigEntryInfo` in `ui_configuration.c` now in flash sectors 8-9): the layout check proves no direct call from an interrupt handler reads them, but it misses calls through a pointer. Find any interrupt path (a handler, PendSV's `UiDriver_TaskHandler_HighPrioTasks`, a DMA or USB callback, CAT) that draws text or reads `ConfigEntryInfo`, directly or through a pointer. A read there would stall behind a store erase.
3. **Audio and DSP:** the passband edges' design (`firmware/audiofx/afx_bp.c`, `Pmr171Afx_SetEdges`): stable filters at every edge the menu allows, no update the interrupt can see half-written, nothing different with the edges at their defaults.
4. **Receive and the protocol:** WeFax and SSTV decoders in the mode arena (sizes, a mode switch mid-picture), SAT pass list and TLE handling (`firmware/sat`, `web/` sat pages, the CSP's new `connect-src https://celestrak.org`), the codec changes in `firmware/oproto` (bounds on every new payload).
5. **The web pages:** the new pages' handling of a radio that lacks a cap bit, of a lost link mid-picture, and of untrusted text from the radio or CelesTrak put into the page (no `innerHTML` with outside text).

## Leave alone

Everything: no code changes, no builds, no host test runs unless one is needed to confirm a finding (by name, host only). No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. No device, no USB serial port. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/r26-*`.

## Report

`docs/reports/review-26.md`, at most 30 lines: what was covered (commits), then each finding as one line: severity (high: TX, a protection, flash or user data; medium: a wrong result or a crash; low), `file:line`, the fault in a sentence, the fix in a sentence. Say plainly what you didn't cover. Commit and push (`git push -q -u origin review-26`). Hand back at most 4 lines: the count by severity and the worst one.
