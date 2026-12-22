# release-notice report

Branch `release-notice` from `origin/master` 845abc2b. Code: a5e02d7f. Brief: the app says when we publish new firmware (22 Dec 2026).

## What it does
- When the app connects to a radio (not the demo), at most once a day it asks GitHub for our releases through `fwlib.js`'s `listReleases` (the same one call to `api.github.com`, the same token rules; no second client). The answer is kept in local storage, so a reconnect the same day asks nothing and still shows the line.
- It compares the newest release on the watched channel with the release name the radio gives in HELLO_ACK (protocol 1.3, `ack.release`, e.g. `1.0-beta1-test.12`; the tag is `v` plus that name, `tools/publish-firmware.sh`). Newer: one line in a notice at the top of the view column (above the control notice, on every view), e.g. "OpenPMR 1.0-beta1-test.13 (testing) is out; this radio has 1.0-beta1-test.12.", with "Open the update" (`#radio/update`), "The release on GitHub" and "Hide for this release". Same or older: nothing. The link is the release's own page only when it starts with `https://github.com/`, else our releases page (review of #286, first low).
- A radio that gives no release name (older than 1.3): compared with the name this app last wrote (the radio's own answer after a cable update, else the file's release or version; a file with neither clears the record), and the line says "this radio doesn't say which version it runs; this app last wrote X to a radio". With no record either, the radio's version is unknown and nothing shows (review of #286, Aram's second low: I chose "not at all" over "once per release per radio", since the app has no id for a radio to key that on).
- No network, a refusal (its hourly limit, a 404) or any other failure: nothing shown, no error banner. A refusal counts as the day's ask; no network doesn't, so the next connect may ask again.
- Setting: in Radio › Update, "Firmware to write" box, beside "Look on GitHub again": a checkbox (on by default) and a stable/testing choice (stable by default). Off: GitHub isn't asked. Hidden releases stay hidden (the last 20 tags kept); a newer one shows.
- The notice goes when the link closes.

## Files
- New: `web/fwnotice.js` (logic, loads in node), `web/fwnotice-ui.js` (page), `web/test/fwnotice.test.js`.
- Hooks: `web/app.js` 2 lines (connected after HELLO, closed), `web/dfu-ui.js` 2 lines (what was written, after a cable update and after a USB updater write), `web/index.html` (the notice, the setting, two script tags).
- Docs: `web/README.md` line 3 said the app loads nothing from the internet; it now says the daily check goes online, on by default, and where to turn it off.

## Defaults I chose
- Release order: numbers, then a pre-release word (alpha < beta < rc, then its number) below the plain version, then `-test.N` below the name it carries (a build for testers ahead of that name, `docs/release-checklist.md` 1.2). A `dev-` build has no order: the line shows and says "this radio runs a development build (dev-...)".
- Watching testing also counts a newer stable (a tester hears of 1.0-beta1 when it's newer than the newest test build).
- The channel is a choice of its own in the setting, not taken from the update list's pick.
- Storage keys `pmr.fwnotice.*` (on, channel, asked, seen, hidden, wrote).

## Tests on a5e02d7f
- `node --test web/test/fwnotice.test.js web/test/fwlib.test.js`: 21 tests, 21 pass (fwlib 10, fwnotice 11). fwnotice: (order; newer, same, older; stable by default and testing; testing counts a newer stable; once a day, the next day, a clock set back; no network; refused; setting off; hidden across days and a newer one; no release name with and without a written record; dev build; storage off).
- Not run: the page load in headless Chromium (a merge check was running, so this heavy step is handed back): `cd ~/Work/pmr171-wt/release-notice && tools/capped.sh timeout 120 node tools/page-load.js`. The full `web/test` suite: left to the merge-check queue.
- Not tried: the packaged app and a real radio. The packaged app loads `web/` as is (`app/tauri.conf.json` `frontendDist`), and its CSP allows `connect-src https:`, so it should work the same; not checked by a run.

## Review of #286 (Aram, at fc790522, two lows)
- Fix 1ce2e81c, test fix 90b45fc1. Both new tests failed on fc790522's code (the link test; the unknown-version test). On 90b45fc1: `node --test web/test/fwnotice.test.js web/test/fwlib.test.js` 22 of 22 pass (fwnotice 12, fwlib 10).

## Next
- Draft pull request #286. Run the page load above; then the merge check.
