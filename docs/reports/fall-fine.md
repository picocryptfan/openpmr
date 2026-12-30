# fall-fine: a fine waterfall wherever the page is

Branch `fall-fine`, from `page-send` (fc833cd92). No firmware, no radio used. Not run: the full host suite, a real line.

## What is there
- **The rows** (`app/link/src/fine.rs`). The mathematics of `web/iq.js`'s `Sharp`, for the newest line. `fine_tests.rs` runs `iq.js` in node over the same made-up samples (noise, a steady, a keyed and a sliding carrier, lost messages) and compares every line: at most 0.025 dB apart, bound 0.1 dB, for the whole span at 1400 and 4096 points and two zooms. No new crate: the transform is `iq.js`'s own, 40 lines, so that the two can be compared bin by bin.
- **Who gets them.** SUBSCRIBE to stream 3 with 513 to 4096 points, or 12 bytes for a part of the span. The hub asks the radio for 512 at the most, and for stream 7 once for all askers, beside the page's own; it lets go 2 s after the last. Same wishes share one picture. Own thread; samples it has no time for are dropped (64 messages wait, 0.3 s).
- **A point wider than 47 Hz** holds the strongest of its columns. Narrower ones are one column each, as on the page.
- **The levels**: 0.5 dB a step, a scale that moves only when a value would be cut off or the noise goes 35 dB from it.
- **Without I/Q** (older radio, refused, the radio sends): the radio's own 512 points, one second after the last fine row.
- **Paired devices**: `remote_rule` lets the 12 bytes through at exact length, rate to 30, points 8 to 4096, span 500 to 48000 Hz. `near_rule` is untouched: the page on the cable has the I/Q itself.
- **The connector**: `points` 8 to 4096, `per_second` to 15, `span` with `hz`. Dashboard's wish and the page's are joined into one for the line and cut to each again. An app at home from before this refuses the 12 bytes: asked again with 512.

## After a stall
How old a thing can get at home, read from the code before this change:

| Where it waits | How much | How old |
|---|---|---|
| `Outbox` rows, meters, TX_STATE | 8 frames together | 0.5 s at 15 rows a second, 2 s for meters alone |
| `Outbox` sound | 25 frames | 0.5 s while the radio sends sound; no bound when that stops too |
| `Outbox` words | 256 KB, then the device is dropped | no bound |
| The system's send buffer | 32 KB asked for | 6.5 s at 40 kbit/s: rows filled it, the sound stood behind them |
| The line from away | 8 KB each side of the inner socket, 16 KB in QUIC | 6.5 s at 40 kbit/s |

A write that stands still for 5 s ends the line. Which end stalled on 30 Dec is still not known.

- **Rows never hold up the sound** (`pace.rs`): a WebSocket ping behind each row; one more on its way while echoes are quick, none after a late one until a lone ping is quick again. In made-up time, 40 kbit/s with sound and 15 rows a second asked: see Tests.
- Sound older than 1 s is dropped with its number; rows and meters older than 0.25 s go when a newer one waits; a row never pushes TX_STATE or a meter out. Words are never dropped.
- **`road` says `still`** after 2 s without anything from home, and `there` when it flows. The device pings after 1 s of silence, so a quiet line is not a still one. Before, nothing was said until the line was given up, 15 s (checked: `carry`, `STALLED`).

## What it costs
Measured on the owner's laptop, one processor, with the coordinator's 60 s recording of 28 Dec (`hd-run/band.cf32`; `OPENPMR_IQ=FILE cargo test --release -p openpmr-link --lib what_it_costs -- --ignored --nocapture`), 15 rows a second, other jobs running beside it:

| Points | Time a row | Of one processor | Bytes a second, before TLS | Bits a point at best: as it is / less the row before / less the point before |
|---|---|---|---|---|
| 1400 | 0.84 ms | 1.3 % | 21 276 | 4.98 / 4.95 / 5.10 |
| 2048 | 0.90 ms | 1.3 % | 30 964 | 5.23 / 5.28 / 5.44 |
| 4096 | 2.23 ms | 3.3 % | 61 653 | 5.28 / 5.10 / 5.32 |

**No packing.** The best one built on such differences saves 38 % (4.95 bits of 8), and the difference to the row before saves nothing: the noise is new in every row. It doesn't halve the bytes, so none is used.

## Tests
New ones, by a made-up clock but the thread's and the slow device's: `fine_tests.rs` (11, and the cost), `pace.rs` (1), `remote_line_tests.rs` (3), `road_tests.rs` (1), and `fine_rows` in `connector/tests/run.py`.
- 40 kbit/s, 40 ms each way, sound and 15 rows of 1400 points a second asked, a minute: no gap in the sound, the latest frame 729 ms after it was made (the player waits up to 800), 86 of 910 rows went, the oldest 855 ms. 1 Mbit/s: 303 of 304 rows.
- A first version failed two tests: the bound of 700 ms I had set for that sound (now the player's own 800, `sound::MOST`), and `a_slow_device_loses_spectrum_first...`, as gated rows no longer fill a dead line until a write gives up. A ping without an answer for 15 s ends the line now, and that test passes unchanged but for how it reads a queue entry (`.1`).
- Runs, each on the commit named:
  - bfdc1a2ae's code, before its commit: `openpmr-link` 371 passed, 0 failed, 7 ignored.
  - dcfe7518f: link 368 passed, 3 failed, all in `far/` (lookup, many, quic: real sockets and times, nothing of this change), green in the run before and the run after. `openpmr-connector` 0 failed. End to end: page 317 right, sound 36 right, line 58 right and 1 failed (`run.py` line 278, below).
  - 0a1edea92: link 370 passed, 1 failed: `a_removal_ends_the_session_even_when_the_records_cant_be_saved` said "no radio" for "removed". `pump` looks at the end word, then at the hub; a removal between the two gives the wrong word. The code is older than this branch and is not changed here: looking at `end` once more where the client is gone would mend it. End to end `fine_rows` 9 right, 0 failed.
  - 9ec2e14ea, the last commit with code or tests in it or before it: link 371 passed, 0 failed, 7 ignored; connector 5 passed; `fine_rows` 9 right, 0 failed.
- Broken copies of dcfe7518f, one guard out at a time (`fine.rs`, `hub.rs`, `remote.rs`, `pace.rs`, `road.rs`): 15 of 16 failed as they should. The sixteenth, the strongest of a wide point, passed; its test is made anew in 87ad505bd, against the same row in 512 points, and now fails as it should.

## Made out of date, and left to the coordinator
- `app/connector/tests/run.py` line 278 expects 26 rows at most in 4 s ("thinned to 5 a second"). It asks for 10 a second, which the line now carries: the limit there should be about 44. Not changed by me.
- `docs/reports/remote-link.md` line 48 says 5 rows a second at most.

## What the page must learn (`page-face`)
1. `web/oproto.js`: its decoder and encoder take 1024 bytes; SPECTRUM (0x40) alone may have 4111 (`ROW_MAX`). Raise it before asking for more than 1009 points.
2. Where `iqHub()` is null and the radio is reached over a line: SUBSCRIBE to stream 3 with the picture's width in points (or the 12 bytes for a zoom), rate 15. SUBSCRIBED says what comes; ERROR 15 to the 12 bytes: ask with 4.
3. Read centre, span and count in each row: a row of the radio's own can come between.

## Open
- Fine rows are dB relative to full scale. Whether they stand level with the radio's own rows is not known: a recording of both streams at once would settle it.
- `tools/radio-connector/design.md` calls the levels dBm; the radio's own rows are not calibrated either (docs/protocol.md, 0x40).

## Next
1. A pull request: none is open, as the branch stands on `page-send`.
2. The coordinator: `run.py` line 278, and the race in `pump` named under Tests.
3. `page-face`: the three points above. Until then the page over a line gets its 512 points as today.
4. On the radio: fine rows over the owner's line, and whether they stand level with the radio's own.
