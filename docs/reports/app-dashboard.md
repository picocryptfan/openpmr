# Report: app-dashboard (the app as a dashboard: design and mock-ups)

21 Dec 2026, branch `app-dashboard` from master `68c7a0ff`. Docs only; nothing in `web/` changed. No radio.

## Done
1. Design `docs/app-dashboard.md` (95 lines): the frame, Radio with the screen and keys, the menu and popups, the mode dashboards, the keyboard, what was taken from the studied apps, where it departs from the owner's words, today's nav shell by file:line, and the build plan. Commit `8b555e59`.
2. Mock-ups in `docs/design/app-dashboard/`: `dashboard.html`, `menu.html`, `ft8.html` (sending), `js8.html`, `settings.html`. Commit `8b555e59`.
3. Fit check on those files: 5 pages at 1366x768 and 1920x1080 (mouse), 1280x800 and 820x1180 (touch emulated, `pointer: coarse` confirmed), light and dark: 40 of 40 with no page scroll, nothing off screen, no box scrolling sideways, transmit in view, and no target under 44 px with touch. The first run found two faults (a class clash that made the status line's mode button 20 px tall; a 43 px bar tab) and its shots two more (a gap above the menu's tiles; Heard's Last column wrapping); all four fixed before the second run, whose results these are.

## Scope change
The owner, through the coordinator, about 17:05 UTC: "we won't worry about the phone app yet". The brief's phone fit-down and the phone shots were dropped; the phone is item 10 of the build plan, as a tablet mode and a phone mode, not designed.

## Defaults chosen
- Transmit at the right end of the bar on every page (as the nav design's laptop strip), not at the panel's PTT spot; the panel's PTT key also works.
- Targets 44 px everywhere; list rows 30 px only under a mouse (`pointer: fine`).
- Nine text modes on one Text dashboard with a switch (design §7).
- Digits type a frequency; F-keys as the stock's USB keyboard; `[` and `]` step through dashboards. The nav design's 1-6 group keys go.
- Keys with no KEY id drawn dashed with the reason, not hidden.
- The Power key sends a short press only (the meter cycle): see question 1.

## Brief against the code
- `nav-stop` (the nav design's job 5, one stop for every sending): not on master (`git log` has no such merge); `#ft8-stop` and `#js8-stop` are separate buttons (`web/index.html:570`, `:594`). It is job 5 of the build plan.
- #81 and #99 are drafts: the panel table (`PANELS`) and the front panel section of `docs/hardware-reference.md` are on their branches, not master. Job 3 waits for them.

## Not known
- Whether the app shows S units today (the nav design gave them to review job 11; not checked).
- JS8Call's own layout: not read in this job. WSJT-X's layout is from its user guide 2.7.0, §11 and §6.2; how WSJT-X's mouse sets RX and TX was not found there, so the mock-up's click for RX and right-click or long press for TX is ours.
- Large text (24 px default), a real tablet, and browser zoom: not checked.
- Text, CW and Pictures dashboards: described, not mocked.

## How the check ran
- Pages are written by `make.js` and checked by `fit-check.js` (Node 26, `/usr/bin/chromium` headless over its DevTools socket), both in `~/.local/state/openpmr/jobs/app-dashboard/`, outside the repository; shots and `fit.json` in `shots/` there. A merge check was running when the job started (17:01 UTC); the fit check is a headless Chromium run of about 4 minutes, not a build or panelsim, and ran beside it.

## Tests
No code changed, so no host tests ran. The fit check above ran on the files of `8b555e59`.

## Docs made out of date once the build lands
`docs/app-nav-design.md` §3 (side list, strip, 1-6 keys) for landscape; not changed here.

Dependencies added: none. Permission changes: none. Device steps: none.

## Question for the owner
1. Should the app's Power key send only the short press (the meter cycle) and never power the radio off, since the app can't turn it back on? Recommended: yes. With no answer, the app sends the short press only.

## Next
The coordinator reviews the draft pull request. First build job: `dash-frame` (design §8, job 1).
