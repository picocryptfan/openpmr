# web-app: the first web app, on Web Serial, with a demo radio

Brief: `docs/briefs/web-app.md`. Branch `web-app`, base 0b51d40. Host only: no firmware or fork changes.

## Commits
- ce2307b codec `web/oproto.js` and `web/test/oproto.test.js`
- 9f799c8 link `web/link.js`, demo radio `web/demo.js`, `web/test/session.test.js`
- d520fba page `web/index.html`, `web/app.js`, `web/README.md`, smoke test `tools/web-smoke.js`

## Items
1. Codec: `web/oproto.js`, a classic script that also loads in Node. Tests (`node --test web/test/`): CRC check value, all 30 good vectors both ways (frame bytes and fields), the 4 bad ones refused (CRC and length counters), resync byte by byte, idle drop, error codes, the reducer and the link clamp, the keep-alive's repeats, release and drop. 7 tests pass.
2. Link and demo radio: `Session` over any transport (HELLO and the major check, one request at a time with a 1 s wait, ERROR matched to its request, frame-gap count, PTT keep-alive, BYE on close, link loss); `SerialTransport` opens, sets DTR high and RTS low at once (RTS rule), never raises RTS, drops both and closes; `DemoRadio` answers per the spec (hello first, wrong side, listen-only, operator accept, refuse and take back, clamps, PTT first-on and changes only, 1000 ms keep-alive, made-up TX ranges, streams of state, meters and spectrum at any point count). Tests: a whole session (HELLO, state get, set refused then done, spectrum at 512 and 100 points with no gaps, PTT refused listen-only, accepted after the accept, repeats unanswered, dropped by the keep-alive with reason 3, released with reason 0, BYE), and TX refused outside the demo's ranges, a pulled cable unkeying, hello first and wrong side. 9 tests pass.
3. Page: `web/index.html` (styles inline) and `web/app.js`, no build step, no outside requests (a CSP blocks fetches, fonts and frames). Frequency (type MHz or kHz, or tune by step), mode, filter, power, meters, spectrum with the passband and a waterfall on canvas, listen-only, waiting and control shown in words, the demo radio's own screen (allow, refuse, take back) shown only in the demo. PTT held by pointer (captured) or Space; lets go on release, pointer cancel, window blur, hidden tab, page hide, loss of control, a refusal and disconnect; the keep-alive ticks from a blob worker every 50 ms (main-thread timer if workers fail). Light, dark and a theme switch; one column that works at 390 px. Without Web Serial it says so and offers the demo. Look: warm paper and ink, one accent from an old dial lamp's amber, which the waterfall also glows through; red only for transmit; system sans and monospace, no web fonts. Size: 63 267 bytes for the five files, unminified.
   Test: `tools/web-smoke.js` in headless Chromium from `file://`: 18 checks (connect, listen-only, PTT disabled, waiting, operator prompt, accept, arrow tuning, mouse hold past 1 s, forward power, release, Space hold and release, blur stops, disconnect, no console errors), all pass; screenshots at 1100 and 390 px, light and dark, looked at.
4. `web/README.md`: open from disk, the demo step by step, keys, what needs `oproto-usb`, where Web Serial is missing, the safety rules, the tests. `docs/link-plan.md` § The `file://` test points to it.

## Next
The checks on the final commit, then hand back.
