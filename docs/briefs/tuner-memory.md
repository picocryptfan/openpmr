# Brief: tuner-memory (Written WHEN; queued 16 Dec 2026 05:15 UTC)
Model Opus, effort xhigh. Budget about 35 calls. Design and review, docs only.

## Goal
@picocryptfan (16 Dec 2026), to "a tuner memory that saves a match for each part of a band": "Yes. We should also review we are using the storage efficently." Two parts, one report, `docs/reports/tuner-memory.md`:
1. Design a tuner match memory per part of a band, not one per band, so going back to a frequency needs no tune: the part's size on each band (from the tuner's relay steps and how fast a match drifts with frequency, where known), how many matches, where they are stored and in what form, what a miss does (the nearest part's match as the search's start), how today's per-band match carries over, how the app shows and clears them. Read `docs/reports/tuner-plan.md` (merged or `origin/tuner-plan`), `firmware/tuner/`, the stock's tuner in `docs/stock-firmware.md`, and `origin/tuner-stock-search` (#38).
2. Review how well the radio's storage is used: the settings store (ids in use, ids free: 964 is the first free after #53, what each id costs, dead or duplicate ids), the flash sectors (settings 10-11, channels 12-13, no free sector; never 0, 14, 15 or the serial EEPROM), the channel store's extension limit (STATUS Queue), the NOR flash. Rank savings by bytes freed and risk, and say what the tuner memory and `pwr-table` (#53, ids 880-963) need from them.
3. Questions for the owner: numbered yes-or-no, each yes your recommendation, with what happens if nothing is said.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/tuner-memory` on branch `tuner-memory` (made by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit. Your report is `docs/reports/tuner-memory.md`, at most 80 lines, pushed as it grows.
- At the end: `git merge origin/master`, push, open a DRAFT pull request with `gh pr create --draft`. Never merge, approve or mark it ready.
- No TX, no radio, no builds. Never commit anything under `vendor/` or `swd/`; the stock image only through `tools/stock-ana.sh`; never read calibration sectors, the EEPROM or TX IF values. Public repository: no personal details.
- Never guess: what you can't check, write as not known. Reply in at most 15 lines: result, branch, last commit, PR number, the questions for the owner word for word.
