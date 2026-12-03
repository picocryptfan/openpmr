# crypt-keys: key slots, the RNG, the keys screen and the apps' key entry (hop-crypt job 2)

Agent: pmr171-dev, Opus high (key storage and security code). Call budget 44, hard: about 7 for reading, 26 for the code and tests, 5 for the checks, the last 6 for the report. Items in priority order; stop an item that grows past 12 calls and put it in Next. Written 3 Dec 2026 01:27 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/crypt-keys`, branch `crypt-keys` in main and in the fork (`uhsdr/`), from master 4bab65f (local commits not yet on origin's master; your branch push carries them) and fork 5d7ae9d7. Read `docs/hop-crypt-design.md` §2 "The key" and "Nonces" (lines 38-52), line 128 (KEY_*), tests 2 and 3 (lines 132-133), and `docs/reports/crypt-core.md` (its API and Next). Then search, don't read whole files: how the config store in sectors 10-11 lays out its records and how a reader skips what it doesn't know (the fork's store code and `firmware/` host tests of it), `firmware/t9`, how `firmware/oproto/` defines a control message and refuses one by link, the H743's RNG use in the fork if any (`RNG`, `HAL_RNG`), how a fork screen with text entry is built (the channel name or callsign entry), and `web/oproto.js` with one of `web/test/*.test.js` for the test style.

## What to do

1. **PBKDF2, faster and in slices:** HMAC's inner and outer SHA-512 states computed once per call (Monocypher's SHA-512 calls, not its HMAC: the coordinator's call, 3 Dec 2026; the same output, which the vectors prove), and an init, step (n iterations), finish form so the radio can spread 200 000 iterations over its main loop without stopping audio. Every `crypt.json` vector still passes; host time for 200 000 before and after.
2. **Slots:** four, each a net name (0-12 characters), the 16-bit key id and the 32-byte master, as §2 says, in the config store as a record of its own, added so the current reader skips it: a test that a store holding key records still gives every other setting back unchanged. Never the serial EEPROM, never sectors 0, 14 or 15. Store, load, clear one, clear all. The master is never sent back by any message (write-only, as §2 says and Waiting on me item 22 recommends). Test 2's radio half.
3. **KEY_LIST, KEY_SET, KEY_CLEAR** in `firmware/oproto/` as line 128 says (additive, protocol 1.3's crypt capability bit), control only, KEY_SET refused on any link but USB and paired Bluetooth (the sealed LAN session doesn't exist yet: refused there too for now). Encode, decode and refusal tests; `docs/protocol.md` in the same words as its other messages.
4. **The RNG:** a small port over the H743's RNG with its seed and clock error flags, stubbed on the host; the 64-bit session value per §2 "Nonces"; a fault refuses sealed TX and says so. Test 3's first two parts (a new session each key-up and message; a fault refuses). The replay part goes to crypt-data (Next).
5. **The web app's key entry:** passphrase and net name to the master by WebCrypto's PBKDF2 and HKDF (no library), the key id shown, then KEY_SET; a test in `web/test/` that reads `firmware/test/vectors/crypt.json` and gets the same master and id as the C (test 2's web half; one character changed gives another id).
6. **The radio's Keys screen** (the fork), only if calls remain, else Next: the four slots (net name, id or empty), a slot's passphrase by T9 and net name, PBKDF2 in slices with progress, the id shown when done; a panelsim scene.

## Leave alone

The TX path and PTT, the serial EEPROM, sectors 0, 14, 15, `tools/swd/`, `firmware/hop/`, `firmware/swrsweep/`. No device, no USB serial port. Another job may be working in the fork's screens and panelsim (swr-ui) or `firmware/hop/` and `firmware/oproto/` (hop-core): add to shared lists (`firmware/Makefile`, `check.py`, oproto's message table) so a merge keeps theirs too, and take message numbers after the last one on master. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch files under `$CLAUDE_JOB_DIR/tmp/ck-*`. No real passphrase or key anywhere: test values only.

## Checks

By-name host tests any time (`test_crypt`, `test_oproto`, the store's test, anything you touch) and `node --test web/test/` for the web part. Panelsim, the ARM builds and `make check test` each wait for the build lock in the same command: `flock -w 590 ~/Work/pmr171-open-source/build/merge-check.lock true`, once; if it times out, don't wait again: commit, push, hand back with those listed as not run. If the fork changed: `tools/build-uhsdr.sh firmware-pmr171-rx` and `tools/check-pmr171-layout.sh build/uhsdr/fw-i40h7-pmr171-rx.elf` (that exact file), and panelsim `check.py` (timeout 590 s) all scenes passing. `make -s -C firmware check test` once at the end. Each in the foreground with a `timeout` above its length. Commit and push after each item, the fork first.

## Report

`docs/reports/crypt-keys.md`, at most 25 lines: each item with commits and tests (by name, with counts); PBKDF2's host time before and after and the slice size; the store record and how old readers skip it; the message numbers; the RNG port and its fault handling; flash bytes of the receive image if the fork changed; Next (with the device check that times PBKDF2 on the radio). Branches pushed. Hand back at most 4 lines.
