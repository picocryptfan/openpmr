# settings-proto: every menu setting and every key over the open protocol

Written 30 Nov 2026 by settings-proto (running record). Brief: `docs/briefs/settings-proto.md`. Host only, no fork changes.

## Done
- Codec, three sides (C `firmware/oproto`, `pmr171/pmr171/oproto.py`, `web/oproto.js`): MENU_READ 0x80, MENU_ITEM 0x81, MENU_END 0x82, SET_GET 0x83, SETTING 0x84, SET_STEP 0x85, SET_VALUE 0x86, KEY 0x32, KEY_DONE 0x33, TEXT_STATE 0x52, TEXT_STATE_GET 0x53; SPECTRUM's trailing scale byte; TEXT_SEND flags bit 1. Capability bits 10 settings, 11 keys, 12 text queue. Vectors 51 good, 21 bad (14 and 9 new).

## Next
- protocol.md 1.1 section, then the web app (Settings and Panel views, demo menu, backup), CW pacing, roadmap and coverage notes.
