# link-keys: the link's encoder steps, KEY_DONE in its own frame, and the symbol read past 64 words

Agent: pmr171-dev, Opus high (the link protocol in firmware and clients, and a read-only SWD tool). Call budget 50, hard: 10 for reading, 22 for the code and host tests, 9 for the builds, 9 for checks and the report. Run times on this busy machine: a build 3-6 min; run each long one detached with a summary file and wait on it yourself in calls of at most 280 s. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): every claim with its source. Written 11 Dec 2026 by the coordinator.

## Why
radio-check-10 (`git show 95207f02:docs/reports/radio-check-10.md`, Findings): (a) a link KEY ENCODER frame moved the dial 500 Hz whatever its step count (1, 4, 53, 127), though `docs/protocol.md` 0x32 says the count is encoder steps; (b) each KEY_DONE came back in the reply window of the next frame, so a client reading right after a key saw the state before it; (c) `tools/swd/run.py symbol` reads at most 64 words, so `ts.digital_mode` and the tune step (`ts` +0x190) couldn't be read. The app is meant to control the radio fully: a knob from a phone must turn as the knob does.

## Start
Worktree `/home/user/Work/pmr171-wt/link-keys`, branch `link-keys` in both repositories (based on merge 23). Read by search: `docs/protocol.md` (KEY, 0x32 ENCODER, KEY_DONE), `firmware/oproto/` and the fork's `pmr171_oproto_glue.c` (how a KEY frame is queued, applied and answered), the encoder path the knob takes (the fork's encoder driver, the tune step), `pmr171/pmr171/oproto.py` and `web/oproto.js`, and the `symbol` row in `tools/swd/run.py` with its tests.

## What to do, in this order
1. ENCODER: a frame's step count turns the dial that many knob steps at the radio's tune step, signed, as the knob would (any acceleration the knob has: say whether the link should get it). A cap per frame if one is needed, said with why. Host test.
2. KEY_DONE answers in the frame that carried the key, after the key has been applied (or say why it can't, and what a client must do instead, in `docs/protocol.md`). Host test.
3. `symbol`: an offset and a word count past 64 (read only, word-aligned RAM, a sane cap), with tests.
Each test fails with its line taken out. TX range, TX lock and every protection hold as they are; no key reachable by the link may key the radio that can't today.

## Leave alone
`firmware/txcarrier/`, `firmware/txswitch/`, the calibration code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. No device, no flash write, no key-up. A file you change that this brief's checks don't name: search the build files and check scripts for its name and run the harnesses found. A new fork call the panel can reach gets a stub in `tools/panelsim/main/stubs.c`. Scratch under `$CLAUDE_JOB_DIR/tmp/lk-*`.

## Checks and report
On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx`, one build per image (rc 0, warnings at most 36, guards ok, bank 1 free stated), the host tests you touched with their mutants (each under `tools/capped.sh`, as the Makefile runs them), `tools/capped.sh python3 -I -m pytest -q pmr171 tools/swd` and `node --test web/test/` if those changed. The full `make check test` and panelsim are the coordinator's. Commit and push after each item, in both repositories where both change. Report `docs/reports/link-keys.md`, at most 20 lines, with the receive-only radio rows that would confirm each item. Hand back at most 3 lines.
