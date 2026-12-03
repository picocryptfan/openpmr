# release-checklist-review: an independent check of Beta 1's release steps and the source archive script

Agent: pmr171-dev, Opus xhigh (a release decision). Call budget 16, hard: about 5 for reading, 7 for fixes, the last 4 for the report. Written 3 Dec 2026 03:41 UTC by the coordinator.

## Start

Worktree `/home/user/Work/pmr171-wt/release-checklist`, branch `release-checklist` (main only). Read `docs/release-checklist.md` and `tools/source-archive.sh` in full (81 and 40 lines), then by section: `~/claude-guides/claude-working-guide/RELEASE.md` §2 to §8 (lines 14-69); `docs/release-1-roadmap.md` lines 17-50 and 70-75; `docs/reports/usb-update.md` (search "sector", "1,703,936"); `CLAUDE.md`'s own rules.

## What to check, and fix in place

1. Every RELEASE.md step is there or its absence is said and justified; the order is right (nothing built, tested or published before the step it depends on).
2. Owner's-word gates: tags, making a repository public, any release or upload, the daily updates (only under the roadmap's After release conditions). No step does any of these without saying the owner's word is needed first.
3. The image: built twice with matching SHA-256, its size under the limit that keeps sectors 14 and 15 untouched, sector 0 never written, the serial EEPROM never written; the must-pass rows run on that exact file, by hash.
4. GPLv3: every binary given out comes with its source (both repositories at the tagged commits); the archives hold nothing from `vendor/`, `swd/`, keys, build outputs or this unit's values.
5. `tools/source-archive.sh`: quoting, `set -euo pipefail`, the inside-a-repository refusal (including a path through a symlink or `..`), a bad ref fails cleanly, no partial output left on failure. Run `bash -n` and one test into `$CLAUDE_JOB_DIR/tmp/rcr-out`, then delete the output.
6. Plain words, Canadian spelling, no legal commentary.

## Leave alone

Every file but the two above and this job's report. No builds (the build lock is held by the coordinator's merge check), no device, no tags, no pushes but this branch. Don't touch `STATUS.md` or `docs/status-archive.md`.

## Report

Append a "Review" section of at most 12 lines to `docs/reports/release-checklist.md`: what was wrong and fixed, what's left for the owner or a later tool, and whether the checklist is fit to use for Beta 1. Commit and push. Hand back at most 4 lines.
