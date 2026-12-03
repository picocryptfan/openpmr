# hc-review: review crypt-data and hop-sync before they reach master

Agent: pmr171-dev, Opus xhigh (a security review). Call budget 40, hard: about 14 for reading, 8 for crypt-data's findings, 8 for hop-sync's, 6 for fixes and their tests, the last 4 for the report. Written 3 Dec 2026 04:52 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/hc-review`, branch `hc-review` (main only), from master 940ffce with `crypt-data` and `hop-sync` merged in (312dc2f; the coordinator kept both sides of the conflicts in `firmware/oproto/`, `web/oproto.js` and `docs/protocol.md`, and brought the protocol's capability and version lines up to date). Read `docs/hop-crypt-design.md` lines 10-108, `docs/reports/crypt-data.md` and `docs/reports/hop-sync.md`; then the code: `git diff 940ffce..312dc2f -- firmware/ web/` (by file, not all at once).

## What to look for

Read the code, not the reports' claims. For each finding: the file and line, what goes wrong with a concrete input, and how bad (a key or plaintext exposed, a forged or replayed frame accepted, a crash or overrun, a wrong channel or time, a nit).

- **crypt-data:** nonce uniqueness (session and chunk counter, across chunks and messages; what an RNG fault or a stuck RNG does); the key per use; what the tag covers (the header, the AX.25 addresses, the length) and whether a frame can be truncated, extended or moved and still pass; the tag compared in constant time; the replay window recorded only after a tag passes (else forged frames fill it), and its eviction; the receiver's try of chunks 0-15 (cost, and whether it widens forgery); every length and bounds check on receive (a short, long or hostile frame); keys and plaintext wiped after use; the APRS-style `{{S` prefix against the APRS spec's user-defined format; CRYPT_STATE's bounds.
- **hop-sync:** the burst's tag (what it covers, 64 bits under the rendezvous key) and whether an old burst replayed later moves a receiver's slot (a bound against the own clock when synced?); TIME_SET's sign (the app's time plus half the round trip), a huge or zero round trip, a time far in the past or future; tick wrap and 64-bit arithmetic in the clock; the pulse filter with a missing, doubled or false pulse; the hold and parking states and every way out; the rendezvous pick (unbiased, the same on both radios); a 374 ms burst at rates above 2 a second against the design's "one dwell off the pattern" (say what the sender and receivers do through it; a design note if the code doesn't say). TIME_SET as a control message: check `firmware/opctl/` (or wherever the control list lives) lists it, and that CRYPT_STATE and the other pushes are refused from a client.
- **The merge:** both messages encode and decode, the tests of both run, the docs match the code.

Fix what is small and sure (with a test that fails before the fix); put the rest in the report as findings with a recommendation. Don't change the frame or burst formats without saying why in the report.

## Leave alone

The fork, `firmware/crypt/` (findings only), `firmware/txpolicy/`, `firmware/txprotect/`, `tools/swd/`. No device, no USB serial port. Another job, tuner-glue, works in the fork and may touch `firmware/oproto/`'s glue on its branch: change only what a finding needs. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/hr-*`.

## Checks

The build lock may be held: no build that takes it, no `make check test`, no panelsim. By-name host tests only (`make -s -C firmware run-cryptdata run-hopsync run-hop run-crypt`, `make -s -C firmware build/test_oproto && firmware/build/test_oproto`, any you touch) and `node --test web/test/`, each in the foreground with a `timeout` above its length; all pass at the end (312dc2f: cryptdata 142, hopsync 33, hop 77, oproto 0 failed, web 95). Commit and push after each fix (`git push -q origin hc-review`).

## Report

`docs/reports/hc-review.md`, at most 30 lines: findings ranked worst first (fixed with its commit, or open with a recommendation), tests by name with counts, anything for the owner. Branch pushed. Hand back at most 4 lines: the count of findings by severity, fixed and open.
