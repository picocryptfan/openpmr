# app-design: the native apps' design and toolkit (roadmap 52-54, next-jobs 1)

Agent: pmr171-dev, Opus xhigh (design). Call budget 22, hard: about 8 for reading, 9 for the design, the last 5 for the report. Written 3 Dec 2026 06:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/app-design`, branch `app-design` (main only, from master 14282ed). The owner's goal: "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application", and done means every ham need met by the radio and a phone or laptop, "without the need of any other software". Read `docs/roadmap.md` items 51-56 and 75 (search "^5[1-6]\." and "^75\."), `docs/link-plan.md` (all, it's short), `docs/coverage.md`'s rows marked app, web or laptop (search, don't read it whole), `docs/reports/settings-proto.md` and `docs/reports/potacat.md` § 4 by section. Search, don't read whole files: `web/README.md`, `web/link.js` (which links it opens: Web Serial, WebUSB, Web Bluetooth, WebSocket), `docs/protocol.md`'s headings and capability bits.

## What to do

`docs/app-design.md`, at most 120 lines:

1. **What the web app does and can't, by platform** (Linux, Windows, macOS, Android, iOS; Chrome, Firefox, Safari): each link (USB serial, USB audio, Bluetooth classic and LE, the LAN page), background running with the screen off, files, raw TCP and UDP, notifications, the GPS of the phone. A table; each cell with how sure (known, from memory with its date, guess) because you have no web search: a fact from memory is marked so, to confirm before building.
2. **What only a native app gives**, tied to coverage rows by number: QSL signing, telnet clusters, the internet tunnel, linked repeaters, and anything else the coverage list needs that item 1 rules out for a page. Say which rows the web app alone already meets.
3. **The toolkit**: compare at least a thin shell around our web app (Tauri 2, Capacitor or a WebView of our own), a native Kotlin app, Qt, and Flutter, on: reuse of `web/` and its tests, USB serial and audio on Android, Bluetooth classic on Android, raw sockets, background service, size, build on this machine, licence fit with GPLv3, one codebase for Linux and Android. Recommend one with its reasons and what would change the choice.
4. **The first native release's scope**: the smallest app that closes the rows item 2 lists, in order, each a job of small, medium or large, and what the radio's firmware or protocol must add for it (or nothing).

Add one line to `docs/roadmap.md` item 52 pointing to the design, and nothing else there.

## Leave alone

Every file but `docs/app-design.md`, the one roadmap line and this job's report. No builds, no device, no USB serial port, no installs, no network fetches. No legal commentary. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ad-*`.

## Report

`docs/reports/app-design.md`, at most 15 lines: the recommendation in two lines, the rows only a native app closes, the first release's jobs, the facts marked to confirm (count and the three that matter most), commits. Commit and push (`git push -q -u origin app-design`). Hand back at most 4 lines.
