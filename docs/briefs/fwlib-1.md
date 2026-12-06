# fwlib-1: the app offers testing and stable firmware from our private GitHub repository

Agent: pmr171-dev, Opus high (the app's path that picks what gets written to the radio). Call budget 35, hard: 6 for reading, 18 for the code and tests, 7 for the checks, 4 for the report. `node --test web/test/` about 15 s, `tools/web-smoke.js` about 1 min. Written 6 Dec 2026 03:30 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner (5 Dec 2026): "Its all got to be accessible via github I guess for public users. So new firmware shows up and the user is prompt to backup their own working copies or select one of our own firmware versions or old stock firmware versions", and (6 Dec): "in the app we should have an option to use the private repo to download testing firmware or stable firmware". The repository `picocryptfan/openpmr` is private, so reading its releases needs a token: a fine-grained, read-only one the user makes on GitHub and pastes into the app once. The app keeps it on that computer only; it is never logged, sent anywhere but api.github.com, or shown again in full. The native app is being built at the same time (appshell, `docs/native-app.md`): a page in it can fetch without the browser's cross-origin limits, a plain browser may not; handle both.

## Start

Worktree `/home/user/Work/pmr171-wt/fwlib`, branch `fwlib` (main 0ce85018). Read by grepping and reading ranges only: `web/dfu-flow.js`, `web/dfu-ui.js` and the serial flow (the "firmware built in" choice and "Use another file"), `web/fwimage.js` (`checkImage`, the kept backups), `app/firmware/manifest.json` as `tools/tester-zip.sh` makes it, `docs/native-app.md` §3 (`fetchAny`), `web/test/` fakes.

## What to do

1. **Releases as channels**: on GitHub, a pre-release is "testing" and a release is "stable"; each carries `FW-NEW.bin` and `manifest.json` (version, size, SHA-256, model, variant). The update flow's first step lists, newest first: the firmware built into this package, the latest testing and the latest stable from GitHub (when a token is set), your kept backups, and "Use another file". The default choice is the newest stable, else the built-in one; testing only when the user picks it.
2. **The token**: a "GitHub access" item in the app's settings: paste, check (one call that lists releases), forget. Kept in the app's local storage on that computer; shown as its last 4 characters only. Plain words on what to make: a fine-grained token, this one repository, Contents read-only.
3. **Download and check**: the asset by the API (the octet-stream way), its size and SHA-256 against the manifest and `checkImage` before it is offered; a failure says why in plain words. Through `fetchAny` when the native app gives it, else the browser's fetch; if the browser blocks it, say so and offer "download it yourself and use Use another file", with the link.
4. **A publish script** for the coordinator: `tools/publish-firmware.sh R testing|stable` makes the release on the private repository with `gh` from a release folder (`R/out/FW-NEW.bin`, the manifest), refusing a public repository or a tag that exists. Write and test it with `--dry-run` only: publishing needs the owner's word.
5. **Tests**: the list's order and default, the token's keeping and masking, a fake GitHub API (releases, assets, a bad checksum, a 401, a blocked fetch), the publish script's dry run. `tools/web-smoke.js` still passing.

## Leave alone

Firmware, `uhsdr/`, `web/dfu.js`'s safety, the update flows' steps after the choice (another job, confirmlocal, is changing their "press ▶" text: don't touch those lines), `app/` (appshell's), `tools/swd/`, `STATUS.md`, `docs/status-archive.md`, `docs/tester-guide.md`. Never run `gh release create` or any call that writes to GitHub. No device, no USB serial port, no key-up. Every test runs through `tools/capped.sh`. Stop every run you start, and check by working folder that nothing of yours is left. Scratch goes under `$CLAUDE_JOB_DIR/tmp/fl-*`, never `/tmp`.

## Checks

- `node --test web/test/` through `tools/capped.sh`: rc 0, with the count;
- `node tools/web-smoke.js $CLAUDE_JOB_DIR/tmp/fl-smoke` through `tools/capped.sh`: no FAIL, with its ok count;
- `bash -n tools/publish-firmware.sh` and its `--dry-run` on a fake release folder.

Commit and push after each step.

## Report

`docs/reports/fwlib.md`, at most 20 lines: what the user sees, the token's handling, the download path in the native app and in a browser, the publish script, the tests with counts, what the owner must do (make the token; say yes to publishing), Next. Commit it alone. Push the branch. Hand back at most 4 lines.
