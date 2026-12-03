# sat-track: satellites from the app, and Doppler tracking on the radio (coverage rows 55 and 56)

Branch `sat-track` here and in the fork. The brief's base (sat-doppler, 52c584f) lacked 32 commits of local master (NOISE_STATE 0xA9 and cap bit 24, which the fork's glue already uses): merged first, cdb3204, no conflicts.

**Messages** (1.3, cap bit 25; `docs/protocol.md` rows 0xAA-0xAE; 0xA3 and bits 21-22 left alone):
- SAT_LIST (0xAA): empty asks; the radio gives u8 n then per slot present, u32 catalogue, u32 epoch (Unix s), u8 name_len, name. 16 slots, a full list (545 bytes) fits one frame.
- SAT_SET (0xAB, control): slot, name (1-24), the two 69-byte lines. Answer SAT_LIST, or ERROR 3 with the core's `sat_err` negated as detail.
- SAT_CLEAR (0xAC, control): slot or 255. SAT_CTL (0xAD, control but a stop): action, slot, downlink and uplink Hz, the app's position (optional), 23 bytes.
- SAT_STATE (0xAE, 41 bytes): state (off, tracking, held while keyed, or why refused), slot, time and position sources, az, el, range rate, receive and transmit corrections, the two frequencies, the next pass's rise, peak, set and peak elevation.

## Next
- Item 2 (the fork's tracking glue), then item 3 (the web section).
