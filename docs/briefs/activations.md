# activations: park and summit references in the web log, POTA export, self-spots, spot markers on the waterfall

Agent: pmr171-dev, Opus high (web code that writes the operator's log and tunes the radio). Call budget 42, hard: about 5 for reading, 16 for item 1, 8 for item 2, 7 for item 3, the last 6 for checks and the report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 15:08 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/activations`, branch `activations` in main (from `spots`, 8fe9f81) and the fork (`uhsdr/`; not changed). Why: the owner's goal is every ham need met by the radio and a phone or laptop with no other software; this is `docs/reports/potacat.md` § 4's second row and the markers from its first. Read `docs/reports/spots.md`, `docs/reports/web-log.md`, `docs/coverage.md` lines 57 and 66, and `web/README.md`'s log and spots sections. Search, don't read whole files: `web/log.js` (`makeRecord`, `check`, `exportAdif`, `parseAdif`, `fromFields`), `web/log-ui.js`, `web/spots.js` and `web/spots-ui.js` (the spot shape, the tap's tune path), and the waterfall in `web/app.js` (`addWaterfallRow`, near 65).

## What to do

1. **Activation logging** (`web/log.js`, `web/log-ui.js`): the operator's own references (POTA, WWFF, SOTA; several POTA parks at once) set once for the session and stamped on each new QSO; the other station's reference when the QSO is logged from a spot (one press from the spots list fills call, frequency, mode and reference). ADIF 3.1 fields: `MY_SIG`, `MY_SIG_INFO`, `SIG`, `SIG_INFO`, and the per-programme fields ADIF defines for them (check the spec's field list: say which you write and why). Import keeps them. A POTA export: one ADIF file per park for a multi-park activation, named the way POTA's uploader expects (find their rule on pota.app's help pages; say where), with a count of QSOs per park and per UTC day and a warning under 10 for the day. Existing logs and their store keep working: no change to the store's format beyond added fields; old records read as before.
2. **Self-spot (POTA only):** find the endpoint pota.app's own page posts a spot to and whether a browser from another origin may post there: an `OPTIONS` preflight with `Origin:` and `Access-Control-Request-Method: POST` headers only, never a POST, nothing with a real call or reference. If it allows, a "Spot me" form (call, park, frequency from the radio, mode, comment) that posts only on the operator's press after showing what goes out, with the result shown; the CSP's `connect-src` widened only to that host. If not, leave it out and say so. Node tests with a fake fetch only.
3. **Spot markers on the waterfall:** each spot in the visible span drawn as a small labelled mark (call) over the waterfall, filtered as the list is; a tap tunes through the same path as the list's tap (receive only, only when the session may tune, never PTT). Light work per spectrum frame: say what runs per frame.

Node tests in `web/test/` (`log.test.js` and `spots.test.js`, or new files) with made-up calls and references only: the fields written and read back, a multi-park export split, the day counts, old records unchanged, the self-spot's request shape and that nothing posts without the press, the markers' placement and the tap's tune call. Update `web/README.md` (short), and `docs/coverage.md` rows 57 and 66 to "built, untested on the radio" where they become so.

## Leave alone

`web/decoders*.js`, `web/kbdtx*`, `web/olivia*.js` and `web/ft8-ui.js` (another job's), the protocol and its vectors (no new messages), the fork, `firmware/`. No device, no `openocd`, no USB serial port, no key-up. No POST, PUT or sign-in to any outside service; GETs and the one preflight only, with no personal data. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ac-*`, never `/tmp`. Stop every run you start before you hand back.

## Checks

`node --test web/test/` whole, and `make -s -C firmware check`. No `tools/build-uhsdr.sh`, `merge-check.sh` or panelsim. Commit and push after each item (`git push -q -u origin activations` the first time). One commit per change; docs in a commit of their own.

## Report

`docs/reports/activations.md`, at most 20 lines: the ADIF fields and why, the POTA file rule and its source, item 2's preflight answer and what was built, what runs per frame for the markers, the node counts before and after, Next (the radio's own log and a field list on the SPI flash; the DX cluster and RBN from the radio on the LAN or our app). Commit it alone. Branch pushed. Hand back at most 4 lines.
