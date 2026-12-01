# js8-web: report

Brief `docs/briefs/js8-web.md`. Branch `js8-web` from `js8-link` (3db0e04). Main repository only: `web/`, `tools/web-smoke.js`, docs.

1. **Codec** (1dc1221): `web/oproto.js` has JS8_LIST 0x9A, JS8_MSG 0x9B, JS8_TABLE 0x9C, JS8_CTL 0x9D and `Cap.JS8` (1 << 17). JS8_LIST shares FT8_LIST's code (`sub` 0-3, `bits`, text up to 12); JS8_MSG and JS8_TABLE have their own; JS8_CTL is a layout (`Bh`). JS8_CTL in `CONTROL_TYPES`, JS8_LIST and JS8_MSG in `RADIO_TYPES`, JS8_TABLE both ways and listen-only. Refusals follow `firmware/oproto/oproto.c`: lengths first (BAD_LENGTH), then submode, table, mode, offset and field sizes (BAD_VALUE). Failing before: "every good vector both ways" and "every bad channel payload is refused". Their vector counts went 72 to 77 and 43 to 54 to match the shared file's new vectors (5 good, 11 bad JS8); no assertion was dropped.
2. **Panel** (75456c7): `web/js8.js` (Frames, Messages, Tables, `setMode`, `askTable`, slot times by submode 15/10/6/30 s) and `web/js8-ui.js`: Decode and Clock offset with Set (JS8_CTL, needs control), Messages to you (to the FT8 STATION callsign), Messages, Heard (activity, heartbeats, inbox), Frames. `link.js` emits `js8list`, `js8msg`, `js8table`, `js8ctl`. Receive only.
3. **Demo** (75456c7): cap bit 17; JS8_CTL answered as held, then FT8_STATE (mode 3-6); FT8_CTL turns JS8 off; one made-up message a slot (heartbeat, CQ or directed, X1DEMO to X6FAKE, one in four to the saved station) as frames and JS8_MSG; JS8_TABLE answered in two parts when it has more than one row.
4. **Docs** (9f1bfea): `web/README.md` JS8 section.

Defaults chosen: the panel asks for the activity table on connect (needs no control, changes nothing, starts the pushes for a listen-only link); JS8 commands show as "[command N value]", since the command names live in the fork's tables and were not copied; caps of 40 slots, 300 frame lines, 200 messages.

Checks on 9f1bfea: `node --test web/test/` 72 tests, 72 pass (3 new in `js8.test.js`). `tools/web-smoke.js` on 75456c7: first run 1 failed, "no errors in the console" (`drawImage` with a 0-size canvas, `web/app.js:281`, the waterfall), JS8 steps ok; rerun all passed. Cause not found; the waterfall code was not changed here.

Found: the FT8 panel's mode select gets FT8_STATE mode 3-6 while JS8 runs and has no such option, so it shows blank (left alone by the brief).

Next: merge; a send job adds JS8 send controls (JS8_SEND or similar, not in the protocol yet); a device run checks real frames and tables; command names from the fork's table if wanted.
