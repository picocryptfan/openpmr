# web-app: the first web app, on Web Serial, with a demo radio

Brief: `docs/briefs/web-app.md`. Branch `web-app`, base 0b51d40. Host only: no firmware or fork changes.

## Commits
- ce2307b codec `web/oproto.js` and `web/test/oproto.test.js`
- 9f799c8 link `web/link.js`, demo radio `web/demo.js`, `web/test/session.test.js`

## Items
1. Codec: `web/oproto.js`, a classic script that also loads in Node. Tests (`node --test web/test/`): CRC check value, all 30 good vectors both ways (frame bytes and fields), the 4 bad ones refused (CRC and length counters), resync byte by byte, idle drop, error codes, the reducer and the link clamp, the keep-alive's repeats, release and drop. 7 tests pass.
2. Link and demo radio: `Session` over any transport (HELLO and the major check, one request at a time with a 1 s wait, ERROR matched to its request, frame-gap count, PTT keep-alive, BYE on close, link loss); `SerialTransport` opens, sets DTR high and RTS low at once (RTS rule), never raises RTS, drops both and closes; `DemoRadio` answers per the spec (hello first, wrong side, listen-only, operator accept, refuse and take back, clamps, PTT first-on and changes only, 1000 ms keep-alive, made-up TX ranges, streams of state, meters and spectrum at any point count). Tests: a whole session (HELLO, state get, set refused then done, spectrum at 512 and 100 points with no gaps, PTT refused listen-only, accepted after the accept, repeats unanswered, dropped by the keep-alive with reason 3, released with reason 0, BYE), and TX refused outside the demo's ranges, a pulled cable unkeying, hello first and wrong side. 9 tests pass.

## Next
Item 3: `web/index.html` and `web/app.js`.
