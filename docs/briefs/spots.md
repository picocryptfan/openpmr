# spots: POTA, SOTA and WWFF spots in the web app, tap to tune, tune links (roadmap 86)

Agent: pmr171-dev, Opus high (web code that tunes the radio). Call budget 40, hard: about 5 for reading, 5 for item 1, 18 for item 2, 5 for item 3, the last 7 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 14:51 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/spots`, branch `spots` in main (from master 4e4f2a5) and the fork (`uhsdr/`; not changed). Why: the owner's goal is every ham need met by the radio and a phone or laptop with no other software; spots are roadmap 86 (`docs/roadmap.md` 104) and `docs/reports/potacat.md` § 4 (its first and "Tune links" rows). Read those two places, `web/README.md`, and how the app tunes today (`web/app.js` `tune()` near 197, and the frequency and mode messages in `web/oproto.js`; search, don't read whole files). `web/sat.js` is the one module that fetches from the internet now (celestrak; the page's Content-Security-Policy in `web/index.html` line 6 allows only it): follow its pattern.

## What to do

1. **Can the page reach them:** for POTA (`api.pota.app`), SOTA (`api2.sota.org.uk`) and WWFF (its public spots feed), find the read-only spots endpoint each public site's own page uses and whether it answers a browser from another origin (a `curl -sI` with an `Origin:` header; read the `Access-Control-Allow-Origin` answer). GET requests only, nothing posted, no sign-in, no personal data in any request. Say per service: page, or needs the radio or our app (then leave it out of this job and say so).
2. **The spots page:** new files `web/spots.js` (fetch, parse into one shape: call, reference, frequency in Hz, mode, time, comment, source; filters by band, mode, source and age; refresh on the operator's press and at most once a minute while the page is open) and `web/spots-ui.js` (a list; a tap tunes the radio to the spot's frequency and mode through the same path as `tune()`, only when the session may tune, and never keys TX), with small hooks in `index.html` and `app.js` and the CSP's `connect-src` widened only to the hosts that answered. A mode the radio can't take (or one that would leave the TX range) still tunes for receive; say what the app does with each spot mode (CW, SSB, FM, FT8, FT4, data).
3. **Tune links:** `#tune=<Hz>&mode=<m>` in the page's address shows the frequency and mode and offers a Tune button; nothing tunes or keys without the press. Bad values refused and shown.

A node test in `web/test/spots.test.js` with made-up spots in each service's shape (no real calls copied from the feeds; parse, filters, the tune call made with the right frequency and mode, nothing tuned while the session is listen-only, the tune link's checks). Update `web/README.md` with one short section, and the coverage rows (`docs/coverage.md`: activations, and the spots row's web part) to "built, untested on the radio".

## Leave alone

`web/decoders.js`, `web/decoders-ui.js`, `web/kbdtx*` and the send box (another job's), `web/olivia*.js` and `web/ft8-ui.js` (another job's), the protocol and its vectors (no new messages: tuning uses what exists), the fork, `firmware/`. No self-spotting or any POST, no device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/sp-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

`node --test web/test/` whole, and `make -s -C firmware check`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim (nothing in the firmware changes). Commit and push after each item (`git push -q -u origin spots` the first time). One commit per change; docs in a commit of their own.

## Report

`docs/reports/spots.md`, at most 20 lines: item 1's answer per service (endpoint, CORS, page or not), the files and hooks, the CSP change, what each spot mode tunes to, the tune link's rules, the node counts before and after, Next (activation logging and self-spots from potacat § 4's second row, the DX cluster and RBN by the radio). Commit it alone. Branch pushed. Hand back at most 4 lines.
