# Stock backup test that failed under load (21 Dec 2026)

Branch `fix-stockbackup-flake`, from master a299ea5f. Brief: `stockbackup-flake`.

## Cause
- The link's reply wait is a real-clock timer: `web/stockbackup.js:109`, `setTimeout(..., this.timeout)`; when it runs
  out, `read()` asks again (`web/stockbackup.js:117-119`, up to `tries`).
- The test gave that wait 20 ms (`linked()`, now `web/test/stockbackup.test.js:80`), and the stand-in radio answers on
  `setImmediate`. When the host stalls 20 ms or more between the request and the next turn of the event loop, the
  timers phase runs before the check phase, so the wait runs out first and the channel is asked again. The merge
  check (check-206) saw channel 38 asked twice, in a test that took 1155 ms.
- Shown on a299ea5f's code: a script whose stand-in stalls 25 ms once, at channel 38, gets "channel 38 asked 2 times".
- Product code unchanged: the wait is 500 ms with 3 tries by default, a read changes nothing on the radio, so asking
  again after a slow answer is the intended behaviour. Only the test's 20 ms real-clock wait was wrong.

## Fix (commit 12515f68, test only)
- Each stand-in radio turns on node:test's mock timers (`setTimeout` only) for its test, so the wait moves only on a
  fake clock. The stand-in moves that clock past the wait when it doesn't answer (`silent`), when its answer is not
  taken (a bad checksum), or before a late answer (new mode `late`). On a loaded host the wait can't run out early.
- What the tests check is unchanged: each of the 1000 channels read once when the radio answers; the silent radio
  still asked twice; one bad checksum still read again; two still reported.
- New test: an answer that comes after the wait. Channel 38 is asked again, once, the late answer is dropped, and the
  backup goes on (40 channels, 0x41 sent for 0-38, 38, 39).
- The Web Serial and page tests build the same stand-in, so their waits (20 ms and the page's 500 ms) are on the
  fake clock too.

## The same pattern elsewhere (first look, before web-flake-2; see its section below)
- `web/serial-update.js:264`, `nextAck()`: a real-clock wait; the test sets `ackMs: 100`
  (`web/test/serial-update.test.js:168, 352`), and on a timeout the chunks in flight are sent again. The test's
  assertions found by search check the flash contents and the saved images, not a count of chunks, so a resend under
  load may still pass; not run under a stall, so not known.
- `web/link.js:104`, the session's reply wait: 1000 ms by default, 2000 ms in `serial-update.test.js`; a timeout
  rejects, it doesn't ask again. A stall that long would fail the test, not double-count it.
- `web/test/demo-caps.test.js:17`, `demo-gps.test.js:15`: 20 ms sleeps waiting on the demo radio; not analysed.

## Loop runs (20 runs each, `node --test web/test/stockbackup.test.js`, commit 12515f68)
- Run by the coordinator on 21 Dec 2026, 08:24-08:26 UTC, on fc1a1967 (this branch with the web-flake-2 changes; stockbackup
  files are the same as in 12515f68): idle 20 passed, 0 failed; beside 8 `yes` processes (load 10.85 at the start,
  15.96 at the end) 20 passed, 0 failed.

## web-flake-2: serial-update and the demo tests (commit fc1a1967, tests only)
Forced stalls are in `scratchpad/webflake/stall.js` (not committed): `STALL_AT=n` runs the n-th `setImmediate` (the stand-in's
answer) from a timer callback that first busy-waits `STALL_MS`; `STALL_CRYPTO=ms` delays every `crypto.subtle.deriveBits`.
- `web/test/serial-update.test.js:168, 352` (`ackMs: 100` against `web/serial-update.js:264`): CAN fail. On the old
  code, a 150 ms stall at the 100th answer failed "write over Bluetooth" (1 of 16; 40 and 300 passed, so it depends on
  where the stall falls). A late ACK loses to the timer, the chunks go again, and the stand-in's count or window checks
  (`maxInflight <= 4`, `acks.every(a => a === 0)`) see the resend. I did not read which assertion fired.
- `web/test/demo-caps.test.js:33`: CAN fail. `await tick()` (20 ms) waits for the KEY_LIST that comes after
  `Keys.keyId`'s HKDF; with the HKDF slowed 30 ms, "a key set, a list ..." failed (`lists.length` 0, expected 1).
  The wait at line 74 was already a loop of up to 50 ticks and was not changed.
- `web/test/demo-gps.test.js:15`: cannot fail from a stall: `tick` is defined and never called. Not changed.
- Fix: `serial-update.test.js` uses `ACK_MS = 1500` in both rigs; only "a bad CRC and a lost chunk" (it needs an ACK wait
  that runs out) passes `ackMs: 100`. `demo-caps.test.js:33` waits in a loop (up to 500 ticks) until the list arrives.
  Nothing asserted was weakened. Cost: the tests where a link drops wait 1.5 s instead of 0.1 s for it.
- After the fix: 150 ms stall at the 100th answer: 16 passed; 1600 ms there: 16 passed (so that stall did not hit a
  wait, not a proof that 1.5 s is safe); HKDF slowed 30 ms and 300 ms: 4 passed. The margin is 1.5 s, not zero: a stall
  longer than that in the right place can still fail `serial-update.test.js`; not shown either way.
- 10 runs each, fc1a1967: demo-caps 10/10 passed (4 tests), demo-gps 10/10 (2 tests), serial-update 10/10 (16 tests,
  24-41 s each, beside a merge check).
