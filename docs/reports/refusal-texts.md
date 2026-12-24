# refusal-texts: the web app's text for every TX refusal code (22 Dec 2026)

Finding L2 of the first combined TX review: `web/oproto.js` had no text for refusal codes 57-60 and 62-64, so a
refused key-up showed only "check N". This job gives every code a text and tests it. No firmware, no radio.

## The codes (PTT_STATE's third byte)

| Code | Meaning | Source | Text before | Text now |
|---|---|---|---|---|
| 1-15 | the TX policy's (`txp_result_t`) | master `docs/protocol.md`, `firmware/txrefuse` | yes | unchanged |
| 16 | no calibration loaded | master | yes | unchanged |
| 17 | "none named" | master protocol | none, on purpose | unchanged (see below) |
| 33-47 | the TX protection's (32 + reason) | master | yes | unchanged |
| 48-56 | broadcast FM open, can't be tuned, TX disabled, busy, Hop on, Crypt, switching step failed, unkey write failed, TX IF not known | master | yes | unchanged |
| 57 | VHF/UHF drive values not confirmed yet | master protocol, `txrefuse.h` | no | new |
| 58 | FM with a BK4819 value for this path not known | master protocol, `txrefuse.h` | no | new |
| 59 | the band's own reflected-power factor not read from the unit's calibration chip or outside 50-150, or at or above 60 MHz | master protocol, `txrefuse.h` | no | new |
| 60 | CW practice on | master protocol, `txrefuse.h` | no | new |
| 61 | band filter not set for the TX frequency | master | yes | unchanged |
| 62 | tuner relay still moving or settling, or the match not yet in, past the key-up's wait | master protocol, `txrefuse.h` | no | new |
| 63 | tuner relays' state not known | #255 (`relay-rest`) protocol and `txrefuse.h`; also on #283 and #299 | no | new |
| 64 | the channel in use has TX set off | #251 (`chan-txoff`) protocol and `txrefuse.h` | no | new |
| 65 | the relay rows keep reading back wrong | #283 (`relay-follow`) `txrefuse.h` comment only | no | new |
| 66 | duty budget spent, PA cooling | #299 (`pa-derate`) protocol and `txrefuse.h` | no | new |

## What changed

- `web/oproto.js`: texts for 57-60, 62-66, and `txCheckText(code)`, which gives the policy's or the other text and
  falls back to "check N" with the number. `web/app.js` uses it for the "Not transmitting" line.
- `web/test/refusal-texts.test.js`: reads the code table out of `docs/protocol.md` and fails for any code with no text
  (before: "codes with no text: 57, 58, 59, 60, 62"; after: passes); the texts for 63-66; the fallback shows the number.
- Web tests, `node --test web/test/`: 351 pass, 0 fail, on this branch.

## Found, not changed

- Code numbers on the open branches collide: `chan-txoff`, `pa-derate` and `relay-check-debug` each name 64 in their own
  `txrefuse.h`. STATUS has the order: #251 64, #283 65, #299 66. The texts here follow that order; each of those pull
  requests must send the number STATUS gives it. A wrong number would show the wrong text.
- 65 (#283) is in no protocol table yet: its meaning is the `TXR_TUNER_PINS` comment ("as 63, and the relay rows keep
  reading back wrong"). Its protocol line needs adding with #283.
- 17: master's protocol says "none named" and an existing test (`oproto.test.js`) asserts no text for it. `fix-store-v3`
  (#6) and `layout-11` (#300) send 17 as `TXR_STORE` (TX lock not known, no settings loaded) while their protocol table
  still says "none named". Not touched here; when one of them merges, 17 needs a text and that test changes.
- `txrefuse.h` says code 58 is FM "from 28 MHz"; master's protocol says "from 17 MHz". The text names no number.

## Review fixes (review-314, commit 1890b1f08)

- M1: the test's table parser split only at ", " and "; ", so a row after a full stop was skipped and nothing failed
  (pa-derate's protocol.md has "every relay is known. 64 the duty budget spent"). It now splits at ", ", "; " and ". ",
  and a test of the parser itself reads ranges, nested parentheses and a row after a full stop ("known. 66 the duty"
  gives 66). The old split fails that test.
- M2: the line pinning `txCheckText(17)` to "check 17" is gone (200 still tests the fallback). A code is skipped only
  while its table row says "none named", so 17 is checked once #6 or #300 gives its row a meaning. `oproto.test.js`
  on master still asserts no text for 17: that line changes with #6 or #300, not here.
- L1-L3: 58 "FM drive value for this frequency not known yet", 62 "tuner still switching: try again", 63 "tuner relay
  positions not known".
- M3, no code change: this pull request merges only after the #283 and #299 heads send 65 and 66 (the renumbering on
  `carry-tx-a`). Merged before that, #299's duty refusal, sent as 64 today, would read "TX is set off for this channel".
- Web tests, `node --test web/test/` on 1890b1f08: 352 pass, 0 fail (351 before, plus the parser test).

## Next

Draft pull request, merged after #283 and #299 send 65 and 66. When #255, #251, #283 and #299 merge, check their
numbers against the table above.
