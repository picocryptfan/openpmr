# web-app: the first web app, on Web Serial, with a demo radio

Brief: `docs/briefs/web-app.md`. Branch `web-app`, base 0b51d40. Host only: no firmware or fork changes.

## Commits
- (codec) `web/oproto.js` and `web/test/oproto.test.js`

## Items
1. Codec: `web/oproto.js`, a classic script that also loads in Node. Tests (`node --test web/test/`): CRC check value, all 30 good vectors both ways (frame bytes and fields), the 4 bad ones refused (CRC and length counters), resync byte by byte, idle drop, error codes, the reducer and the link clamp, the keep-alive's repeats, release and drop. 7 tests pass.

## Next
Item 2: the link (`web/link.js`) and the demo radio (`web/demo.js`), with a session test.
