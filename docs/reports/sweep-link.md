# sweep-link: the SWR sweep in the web app, on stand-in data

Branch `sweep-link` from `origin/master` 4ba3bc82. Roadmap item 26. No radio, no firmware touched, no build. Written 19 Dec 2026.

## Done
1. `web/sweep.js` (no DOM): a sweep's points as the firmware keeps them (SWR x100; `null` not read, never filled in; `Infinity` reflected at or above forward); SWR from forward and reflected watts (`sws_swr_x100`, in single precision); return loss; the lowest point and the 2:1 and 1.5:1 bands with `firmware/sweepcalc`'s rules (#160, read from `origin/sweep-calc` e8d4841d); the curve as runs with gaps at unread points; CSV out and in; saved sweeps in a Storage; a made-up stand-in.
2. `web/sweep-ui.js`, a view Radio › SWR sweep (`nav.js`, `index.html`): SWR or return loss curve, the 2:1 band shaded, the lowest point marked, dotted lines at 1.5 and 2.0; a summary (lowest SWR, return loss there, both bands, points not read); save with a name; saved sweeps ticked to draw dashed over it; CSV download of the shown or any saved sweep; open a CSV. The page says reading from the radio comes later and that it sends nothing to the radio.
3. `web/test/sweep.test.js`, 12 tests: every value of #160's `test_sweepcalc.c` (return loss, both edges, open edge, unread run, no known point, no band, all infinite, infinite neighbour, on the limit, tie and point rounding), the SWR formula, an empty, one-point, falling and too-long sweep, CSV out and back, CSV in (MHz, kHz, semicolons, power columns, seven errors), save, load, delete, the limit, storage off, full or broken, the stand-in, and a check that `sweep.js` and `sweep-ui.js` hold no session, request, send or TX code.
4. `web/README.md`: the two files and a short SWR sweep section.
5. `web/test/sweep-ui.test.js`, 1 test: the view in a stand-in page (no browser): the stand-in's figures, return loss, save, compare, CSV download, a CSV file in, a bad file, delete.

Commits: f78666b1 (items 1 to 4), 5eaa8904 (item 5); this report in docs-only commits.

## Tests
On 5eaa8904: `node --test --test-reporter=tap web/test/` (how the web tests run, per `web/README.md`): 315 tests, 315 pass, 0 fail; of them `sweep.test.js` 12, `sweep-ui.test.js` 1, `nav.test.js` 4. The first run failed one test of my own: the no-TX check matched the colour name `--tx`; the test now skips colour names. No full suite.

## Where the web results differ from #160, and why
- Return loss is worked in double precision, the firmware's in float (`log10f`): every #160 value agrees within its own 0.01 dB tolerance.
- Points: 2 to 4096 here, 2 to 256 in the firmware: a CSV from another tool may hold more. The radio's own sweeps stay within 256.
- Each point carries its frequency. A radio sweep (`fromRadio`) gets the firmware's point frequencies exactly (rounded down); a file's frequencies must rise point by point, or the file is refused with the row named. The firmware's "hi not above lo" case is that check here.
- A file's SWR under 1.00 is refused with its row; the firmware never stores one.
- Band and edge results, the tie rule and the rounding of interpolated edges are the same on every #160 test value.

## Defaults chosen
- View under Radio, after GPS, not hidden by any capability (it needs no radio).
- Up to 50 saved sweeps, in `localStorage` key `swr-sweeps`, kept as the radio keeps them (0 not read, 65535 no match).
- Plot ranges: SWR 1 to 5, return loss 0 to 40 dB, values past them drawn on the edge.
- CSV columns `frequency_hz,swr,return_loss_db`; a point not read has empty cells; no match is `inf`. CSV in needs a frequency column whose name gives Hz, kHz or MHz.
- Stand-in: 59 points (the firmware's default count) over 7.000 to 7.300 MHz, one point not read, labelled "Stand-in (made up)".

## Proposed link message (not in docs/protocol.md or firmware/oproto: waits for #115 and #133)
- Capability bit: a new one, given when those merge. Type numbers likewise.
- `SWEEP_GET` (C): u16 from. Asks for the last whole pass from point `from`; read-only, any access level.
- `SWEEP_DATA` (R, reply and push when a pass finishes): u8 state (0 none yet, 1 finished pass, 2 live, a whole pass), u16 pass count (`sws_t.sweeps`, mod 65536), u32 lo_hz, u32 hi_hz, u16 points (2 to 256), u16 from, then u16 SWR x100 per point from `from`, as many as fit the client's longest payload. 15 bytes before the points: a 64-byte payload carries 24 points, so 256 points take 11 replies; a client taking 527 bytes gets them in one. The client asks again from where the points stopped, as with SET_DESC_R, and drops a page whose pass count changed.
- Unread points go as 0 and no match as 0xFFFF, the engine's own values: the client never fills a gap. Point frequencies are not sent: the client works them out with the firmware's rounding (`pointHz`).
- The radio answers with the copy `swc_from_sweep` would accept (a whole pass), never a pass stopped part-way.
- No message starts or stops a sweep: the sweep keys the radio, so starting one from the app needs the owner's decision first.

## Docs made out of date
None. `web/README.md` names `test_sweepcalc.c`, which arrives with #160.

## Next
Draft PR open; the coordinator's review and merge. When #115 and #133 merge: add the message (protocol doc, `firmware/oproto`, `web/oproto.js`), a demo-radio sweep, and a "Read from the radio" button that feeds `Sweep.fromRadio`.
