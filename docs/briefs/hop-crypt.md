# hop-crypt: the open designs for frequency hopping and encryption (roadmap 42 and 43)

Agent: pmr171-dev, Opus xhigh (design). Call budget 26, hard: about 12 for reading, 9 for writing, the last 5 for the report. Written 3 Dec 2026 00:00 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/hop-crypt`, branch `hop-crypt` (main only; the fork is read, never changed), from master 3317bff. Read `docs/roadmap.md` items 42 and 43 (lines 85-86). Then search, don't read whole files: `docs/reports/dmr-trace.md` (hop, HFSS, Hop Count, TIM4, PB5, Encryption, Secret Key, OWN, Target), `docs/hardware-reference.md` (Si5351, BK4819, PB5, GPS, relay, filter), `docs/coverage.md` (rows for hopping and encryption), `docs/reports/coverage-design.md` (flash and RAM budgets), the protocol doc (search `docs/` for `oproto`), the FreeDV glue in the fork (search for the codec2 frame), and the web app's crypto use if any (`web/`).

## Why

The owner, 27 Nov 2026: encryption and frequency hopping "are features we will keep and improve on". The stock's settings are stored but change nothing on air (`dmr-trace`); ours should work between our radios and apps, open and documented. No legal commentary anywhere: using them is the operator's call.

## What to do

Write `docs/hop-crypt-design.md`, at most 160 lines, in plain words:

1. **The stock, briefly**, in our own words: what its settings are and what they do.
2. **Encryption.** Which of our modes can carry it (FreeDV's codec2 frames, packet and APRS-style data, JS8 and FT8 free text, the apps' chat and the protocol to the apps) and what analog FM, SSB and CW can and can't carry. The cipher: one with an open, reviewed spec and a licence that fits a GPLv3 fork and a web app; compare two (for example ChaCha20-Poly1305 and AES-CTR with an authentication tag) on M7 cost, flash, RAM and the browser's WebCrypto support, and pick one. The key: a shared passphrase to a key by a named derivation, a key id, entry on the radio (T9) and from the apps, where it's kept (never the serial EEPROM or sectors 0, 14, 15). Nonces over a lossy link with no reuse across power-offs. The overhead per frame and what it costs each mode (FreeDV's bit rate above all). How the stock's Encryption, Secret Key and OWN and Target ID settings map onto ours.
3. **Hopping.** What hops and in which modes; the pattern from the shared key and a time base (GPS pulse on PB5 and GPS time, the apps' time, or none: how two radios sync without GPS); the dwell this hardware can reach (synthesizer retune, codec and filter delays, the relays: a hop set kept inside one filter's range; the BK4819 on VHF and UHF), with each figure marked measured, from a datasheet or a guess; the channel set (a list or a range and step), the TX range rule checked at every hop; what the receiver does when it loses sync; how the stock's Hop Count maps.
4. **Settings, screens and protocol:** the rows (names, ranges, defaults), what the screens show, the protocol fields for the apps, and the host tests that would prove each part.
5. **Jobs to build it**, in order, each with a rough size and what it needs from the device or the owner.

## Leave alone

Code, the fork, the mockup, `tools/`. No device. No code or text copied from elsewhere; a named algorithm or library with its licence is fine. Other jobs at the same time: swr-sweep (fork and `firmware/`) and status-trim-4 (`STATUS.md`, `docs/status-archive.md`): don't touch those two files. Scratch files under `$CLAUDE_JOB_DIR/tmp/hc-*`.

## Checks

None beyond `wc -l` on the design doc. Commit and push the design doc, then the report.

## Report

`docs/reports/hop-crypt.md`, at most 25 lines: the cipher and key choice in two lines with the reason; the hop dwell range and how sure each figure is; the jobs in order; at most three questions that are truly the owner's to decide, each with a recommendation and what happens if they say nothing; Next. Branch pushed. Hand back at most 4 lines.
