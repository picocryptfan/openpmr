# oproto-fix-review: an independent read of the link's PTT fixes before any key-up from the link

Agent: pmr171-dev, Opus xhigh. Call budget 25, hard, read only: about 15 for the reading, 5 for the cases below, the last 5 for the report. Written 30 Nov 2026 00:08 UTC by the coordinator. Owner's rules: each TX key-up needs the owner there and their OK; TX stays inside what the filters and PA cover, and that bound is not a setting (`CLAUDE.md`). Roadmap 51, 75.

## Why

`oproto-review` found the link unsafe for key-ups. `oproto-fix` (master `7dd4a3f`, fork `35e71fb0`) fixed its findings, moved the PTT state machine into `firmware/opctl` with a host test, and added a backstop in `RadioManagement_ChangeFrequency` that unkeys when a move in TX leaves the bound. A backstop in a function every tuning path calls can break things the link never touches, so the fixes get a read that isn't the author's.

## Read only

- `docs/reports/oproto-review.md` (the findings and the test plan), `docs/reports/oproto-fix.md` (all), `docs/protocol.md` §5 and §6, `docs/reports/tx-fixes.md` (the unkey order, the watchdogs).
- `firmware/opctl/` and its test, `firmware/txpolicy/`, `firmware/oproto/`.
- Fork at `~/Work/pmr171-open-source/uhsdr`, read only, check out nothing: the change is `git -C uhsdr diff 35e71fb0^1 35e71fb0`. Read all of it, then the callers of `RadioManagement_ChangeFrequency` and UHSDR's TX entry and exit, open by function.

## What to check

For each case: the file and function, what happens, and whether it is safe.

1. Each of the review's findings 1-10: fixed, fixed in part, or open, with the line that does it; whether `opctl`'s test holds each case the review's plan asked for, and a case the test misses.
2. The backstop: every caller of `ChangeFrequency` in TX (the encoder, CAT, the link, RIT and XIT, split, CW and its offset, the tuner, the scan, band keys, a channel recall): what each does now when the move is refused; whether the unkey runs in the right order and context (never from an interrupt, never while the TX path is half set up); whether anything loops (unkey, then a retry keys again); what the operator sees.
3. Take-back: the radio's PTT and LEFT while the link holds TX, and at other times; a bounce or a held key; whether the radio's PTT then keys the radio itself, and whether that is what an operator expects; the 3 s notice.
4. The accept: the 10 s refusal window, a HELLO reset, a reopen between two polls, and the open case the report names (a port reopened with HUPCL off keeps DTR high and isn't seen as a close): its severity and smallest fix.
5. The filter set: the nearest path for each mode, and whether a width set in TX can move TX outside the filters' bound.
6. Anything the fix added that runs in the receive interrupt, and whether it can block.

## Leave alone

No code changes, no builds, no device, no `openocd`. Your one commit is the report, in worktree `~/Work/pmr171-wt/oproto-fix-review`, branch `oproto-fix-review`. Commit nothing from `vendor/` or `swd/`.

## Done when

Report at `docs/reports/oproto-fix-review.md` (at most 60 lines): the verdict (a key-up from the link with the owner there is safe on this image or not, and why); findings ranked, each with its severity (blocks a link key-up, fix before a release, or a note), its failure case and the smallest fix; the device steps in order, with what each should show; Next. Run anything that can loop under `timeout`; stop your processes by pid.

## After

The coordinator writes any fixes into the building lane before a link key-up is asked for.
