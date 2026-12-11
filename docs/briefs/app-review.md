# app-review: the companion app against the owner's goal, and a ranked plan to get there

Agent: pmr171-dev, Opus xhigh (design review). Call budget 50, hard: 25 for reading and looking, 15 for writing, 10 for checks and the report. Read only: no code change. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source (file:line, a screenshot you looked at, a report); nothing claimed about other products that you can't source in this repository; what isn't known is said so. Written 11 Dec 2026 by the coordinator.

## Why
The owner: "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application" (29 Nov 2026), and "I want our app to be world class, to compete with $1000's of dollar professional software" (9 Dec 2026). On 11 Dec they asked whether the app is more refined. Since 8 Dec it got function fixes (the TX panel, power steps, refusal texts, the knob press, action rows), but nobody has looked at the whole against that goal.

## Start
Worktree `/home/user/Work/pmr171-wt/app-review`, branch `app-review` (main only). Read `STYLE.md` in `~/claude-guides/claude-style-guide/` § 1 and § 2 in full first. Then by search: `docs/app-design.md`, `docs/native-app.md`, `docs/settings-app.md`, `docs/web-demo.md`, `docs/protocol.md` (the message list), `web/` (its views and `index.html`), `app/` (the Tauri desktop app), `pmr171/` (the command line client), the settings table `firmware/settings/settings.c`, the key map `firmware/uikeys/`, the apps `firmware/uiapps/uiapps.c:12-27`, and `docs/coverage.md`.

## What to do
1. **Control gaps.** Every setting (by id), key action, app and mode on the radio, against what the web app and the desktop app can read, set and show. A table of the gaps, each with where it lives on the radio (file:line) and what the protocol lacks, if anything.
2. **What a user sees.** Run the web app on its demo radio with headless chromium (`/usr/bin/chromium --headless --screenshot=... --window-size=...`, at a laptop size and a phone size; the demo is in `web/index.html`), take one screenshot per view, and look at each (Read the PNG). Judge layout, legibility, what's on screen at once, the flow to tune, change mode, read the meters, run a decoder, edit channels and settings, and errors, against STYLE.md § 2. Screenshots stay in `$CLAUDE_JOB_DIR/tmp/ar-*`, never committed. If the demo can't run headless, say why and judge from the code.
3. **The plan.** Ranked refinements, what a user meets first at the top: each with what changes, why (a gap or a screenshot), size (S, M, L) and the model per `~/claude-guides/claude-working-guide/GUIDE.md` § 2. Mark what needs the radio, and what needs the owner's choice (with your recommendation).

## Leave alone
All code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no build. Scratch under `$CLAUDE_JOB_DIR/tmp/ar-*`.

## Report
`docs/app-review.md`, at most 80 lines: the gap table, what the screenshots showed, the ranked plan. Commit and push branch `app-review`. Hand back at most 4 lines: the three biggest gaps and the first three jobs.
