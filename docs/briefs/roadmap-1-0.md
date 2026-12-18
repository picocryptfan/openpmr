# Brief: roadmap-1-0 (Written WHEN; queued 16 Dec 2026 05:15 UTC)
Model Sonnet. Budget about 25 calls. Docs only.

## Goal
`docs/roadmap.md` and `docs/release-1-roadmap.md` take the 1.0 stable meaning and lists of `docs/reports/stable-plan.md` (merged, #49), with @picocryptfan's answers to its §5 (16 Dec 2026, about 05:10 UTC), quoted: "1. Yes. Including the changes above. 2. Yes. 3. Yes 4. No. 5. Yes, but what is our current time limit? 6. Yes 7. Yes. We should also review we are using the storage efficently." The changes above: "We can use our method of tuning if its reliable." and "Swr trip appears to work." Also: "The 80m limit can remain until we have figured out heat protections. But ideally I want our power output setting in watts to decide the power output in bands".
- Q1: 1.0 is §1's core, the rest of `docs/coverage.md` in 1.x. Our tuner search may be the default once the radio shows it reliable. The SWR trip was seen acting (60 m at SWR 4, 16 Dec, `docs/reports/power-run-16dec.md`).
- Q2: the phone app and Bluetooth after 1.0; the web app and the Linux and Windows apps in it. Q3: VHF/UHF TX in 1.0. Q4: no 2-week tester gate; 1.0 is tagged on the owner's word. Q5: a duty-cycle limit and temperature derating in 1.0; the TX timer today is 40-60 s or off, 60 s by default (setting 437). Q6: only kept UHSDR parts with a fault seen on the radio are rewritten before 1.0. Q7: a tuner match memory per part of a band, and a storage review (job `tuner-memory`).
- Also bring up to date: `docs/install.md` ("Not yet tried on a radio", where README records the stick install both ways on 7 Dec), `docs/coverage.md`'s summary (3 Dec), `docs/release-1-roadmap.md` § Where we stand. Keep each doc's own style; no dates or durations you can't support.

## Rules for this job
- Work only in your worktree `~/Work/pmr171-wt/roadmap-1-0` on branch `roadmap-1-0` (made by `tools/wt-new.sh`). Commit identity `trashphyer <trashphyer@pm.me>` (already set). Plain one-line messages, no trailers. Push after each commit. Your report is `docs/reports/roadmap-1-0.md`, at most 80 lines, pushed as it grows.
- At the end: `git merge origin/master`, push, open a DRAFT pull request with `gh pr create --draft`. Never merge, approve or mark it ready.
- No TX, no radio, no builds. Never commit anything under `vendor/` or `swd/`; the stock image only through `tools/stock-ana.sh`; never read calibration sectors, the EEPROM or TX IF values. Public repository: no personal details.
- Never guess: what you can't check, write as not known. Reply in at most 15 lines: result, branch, last commit, PR number, the questions for the owner word for word.
