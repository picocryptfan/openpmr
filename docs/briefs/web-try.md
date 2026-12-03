# web-try: walk the web app's demo in a headless browser, at laptop and phone widths

Agent: pmr171-dev, Sonnet (a scripted walk and small page fixes). Call budget 30, hard: about 4 for reading, 10 for item 1, 12 for item 2, the last 4 for the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 10:01 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/web-try`, branch `web-try` in main (from `review-fix-26`, fcdc777). The fork is not changed. Read `docs/web-demo.md` (how the owner tries the demo: Try the demo, Ask for control, Allow) and the top of `tools/mockup-shot.js` (how this repository already drives `/usr/bin/chromium` from node). Search, don't read whole files: the `<section` ids in `web/index.html` (21 sections), how the demo radio is started (`web/demo*.js` or search "Try the demo"), and how a section is shown or hidden by a cap bit.

## What to do

1. **The walk:** a node script in `$CLAUDE_JOB_DIR/tmp/wt-*` (no new dependency: chromium headless with `--remote-debugging-port` and node's own `WebSocket` for the DevTools protocol, or whatever `tools/mockup-shot.js` does) that opens `web/index.html` from a file URL at 1280x800 and at 390x844, starts the demo, asks for control, allows it, then visits each section in turn and does its first harmless action (a button that only reads or draws: no send, no key-up, though in the demo nothing reaches a radio). For each section and width it records: console errors and warnings, uncaught exceptions, failed resource loads, the page wider than the window (`document.documentElement.scrollWidth > innerWidth`), text cut off or overlapping where cheap to detect, and a screenshot into scratch.
2. **The fixes:** each fault the walk finds in `web/`, worst first: fix the ones whose cause is plain (one commit each, with a `web/test/` case where the fault is in logic, not layout), and rerun the walk to show it gone. A fault whose fix is a design choice (what a section should show at phone width, a missing feature) goes in the report, not the code.

## Leave alone

The fork, `firmware/`, `pmr171/`, the protocol and its vectors, the CSP (report a CSP fault, don't loosen it). No device, no USB serial port, no Bluetooth, no network fetch other than what the page itself does (the CelesTrak fetch may fail headless: report it, don't work around it). Don't touch `STATUS.md` or `docs/status-archive.md`. Screenshots stay in scratch: never commit an image.

## Checks

`node --test web/test/ 2>&1 | grep -E '^. (tests|pass|fail) '` before and after the fixes. No builds: don't run `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim (the coordinator's merge checks hold the build lock). Commit and push after each fix (`git push -q -u origin web-try` the first time). One commit per change: never a test file in the report's commit.

## Report

`docs/reports/web-try.md`, at most 30 lines: how the walk runs (the script's path in scratch and its command, so a later job can rerun it; copy the script into `tools/web-walk.js` if it is under 200 lines), each section by width in a short table (ok, or the fault), the fixes with commits, the faults left with the reason, node's counts before and after, Next. Branch pushed. Hand back at most 4 lines.
