# aprs-fix: APRS receive finished: no stuck queue, Mic-E, a station list

Brief `docs/briefs/aprs-fix.md`; Opus high, budget 40 calls. Receive only: nothing here keys TX. Running record.

## Items
1. No stuck queue: `oproto_link_offer` (firmware/oproto) tells sent, not sent and too big; a message the client's max payload can't hold is counted in `too_big` on its `struct oproto_link` (where the link's other counters live, readable over SWD; no message reads it yet) and the caller moves on. `oproto_link_send` keeps its meaning. Fork glue: `Pmr171Oproto_PushDecode` has its own loop: a full link still waits, a too-big record counts as taken for that client. Test `test_oproto` `t_too_big`: a 64-byte client, a 200-byte PACKET then a 20-byte one: 2 passes, the short one on the wire, `too_big` 1; a refused message isn't counted; a 1024-byte client gets the big one. `docs/protocol.md` §5 says so.

## Next
- Mic-E in `web/decoders.js`, then the station list.
