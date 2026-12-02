# status-trim: STATUS.md back under its size, history moved to the archive word for word

Agent: pmr171-dev, Sonnet (docs). Call budget 14, hard: about 3 for reading, 7 for the moves and checks, the last 4 for the report. Written 2 Dec 2026 08:49 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/status-trim`, branch `status-trim` (from master 5e0b0f9). You change only `STATUS.md`, `docs/status-archive.md` and your report; commit as `trashphyer <trashphyer@pm.me>` (set with `git config` first), plain one-line messages, push the branch after each commit. Do not merge into master.

## Why

`STATUS.md` says to keep it under about 2,500 words; it holds 17,880. Every session reads its Session handoff, Pick up here and Waiting on me, and Pick up here alone is 6,695 words (lines 31-62), most of it about images, merge checks and jobs from 30 Nov to early 2 Dec that later work superseded. The Usage section is 7,472 words.

## What to do

Move, never delete: each line that leaves `STATUS.md` goes to `docs/status-archive.md` word for word, under a new heading at the top of the archive (newest first), "## 2 Dec 2026 (moved from Pick up here at HH:MM UTC)", with HH:MM from `date -u` in the same script. Use a script to move the lines (by line number or exact prefix), not retyping; then check that each moved line appears in the archive exactly once (`grep -cF`).

1. **Pick up here** keeps only: the "My last message" line, the "Waiting" line (image X), the Running line, the "Mockup fixed" line, the "Merged locally" line (it holds the amber mark to check on X), the line pointing to `docs/findings.md`, and any line that names something still owed or open: a check to make at the next flash or boot, an open question, a device step still to do. Read each other line (lines 38-62) and move it unless it holds such an owed item; when a long line holds one owed item among old history, move the whole line and add one short new line in Pick up here naming the owed item and "(detail in docs/status-archive.md, 2 Dec)". List the owed items you kept in your report.
2. **Usage**: keep the lines dated 2 Dec 2026 and the section's heading and any lines above its first dated entry; move the older dated lines to the archive under "## Usage before 2 Dec 2026 (moved HH:MM UTC)".
3. Leave Session handoff, Waiting on me, Decisions in force, Parked, Queue and Routines as they are.
4. Count: `wc -w STATUS.md` and the words of Pick up here before and after.

## Leave alone

Every other file. No PNGs, nothing from `vendor/` or `swd/`.

## Report

`docs/reports/status-trim.md`, at most 15 lines: words before and after (the file and Pick up here), lines moved (count), the owed items kept, anything you weren't sure about (left in place, named). Branch pushed. Hand back at most 3 lines.
