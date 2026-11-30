# js8-host: JS8 on the radio alone, host-tested

Brief `docs/briefs/js8-host.md`, branch `js8-host` from master d879a81 (ft8-host in). Host only: no fork, no device, no `tools/build-uhsdr.sh`.
Commits: 136efae submodule; 3defb1f `firmware/js8/`, `tools/js8/gen_tables.py`, test_js8, Makefile (`js8-table`, `js8-size`); dd1de0e defaults comment; bbc89df roadmap 59 and coverage; report 73850ca and this one.
Brief vs code: `firmware/ft8`'s slot engine is bound to ft8_lib's FT8/FT4 waterfall and search, so JS8 has its own slot clock on the same model (UTC = local + `offset_ms`, a slot whose audio starts over a tenth of the period late isn't decoded); `firmware/ft8` is unchanged.

## Submodule

`firmware/third_party/js8call` from `https://github.com/js8call/js8call.git`, tag `v2.3.1` (fd721e8b, 27 Jun 2025), the newest (the old bitbucket one stops at v2.2.0-ga). Licence GPLv3 (`COPYING`). Unchanged; nothing copied: `gen_tables.py` writes `build/js8_tables.c` (generator, parity checks, Costas, alphabets, commands, Huffman code, group calls, CQ/HB texts, JSC dictionary).

## The air format (in JS8Call v2.3.1)

- Submodes (`commons.h` JS8A-I, `JS8Submode.cpp` Data): samples a symbol at 12 kHz, slot, start: Normal 1920 (6.25 baud), 15 s, 0.5 s; Fast 1200 (10), 10 s, 0.2 s; Turbo 600 (20), 6 s, 0.1 s; Slow 3840 (3.125), 30 s, 0.5 s; Ultra 384 (31.25), 4 s, 0.1 s (known, unused there). Tone spacing equals the baud rate.
- Costas (`JS8.hpp` Costas::array), at symbols 0, 36, 72: Normal 4253130 three times; the others 0623541, 1502364, 2506413.
- Frame (`JS8.cpp` encode, checkCRC12, extractmessage174): 12 characters of a 64-character alphabet (72 bits), 3 flag bits, CRC-12 (augmented, polynomial 0xc06, then xor 42): 87 bits; LDPC (174,87) (generator rows `parity`, checks `Mn`/`Nm`); 79 symbols: Costas, 29 parity, Costas, 29 message. Against ft8_lib: (174,91) with 77 bits and CRC-14, Gray tones, message before parity, one Costas array; JS8 has plain binary tones, parity first, and no GFSK (`Modulator.cpp`: phase-continuous sine).
- Frame kinds (`varicode.h/.cpp`): 000 heartbeat, 001 compound, 010 compound directed: [3][call 50, packAlphaNumeric50][grid 15 or command, 16][CQ/HB number 3]; 011 directed [3][from 28][to 28][command 5][/P 1][/P 1][number 6] (packDirectedMessage, packCallsign, packCmd); 10 data in Huffman (packHuffMessage), 11 data in JSC; the flags: 1 first, 2 last, 4 data, which in Fast, Turbo, Slow and Ultra makes the whole 72 bits JSC (packFastDataMessage). Pad: a 0 then 1s. 54 group calls above the 28-bit range (basecalls).
- Commands (`directed_cmds`): 39 keys on 32 values; autoreply_cmds, buffered_cmds, snr_cmds as flags.
- Free text: Normal picks whichever of Huffman (44 characters) or JSC carries more (packDataMessage); JSC (`jsc.cpp`, `jsc_map.cpp`): 262 144 words, 1.91 MB of text, 4-bit groups, base 7 and 9.

## Items and tests (`test_js8`, 155 checks)

1. Source check: above.
2. Modem, `js8.h`, `js8_modem.c`: our CRC, encoder and sum-product decoder on the generated tables, kiss_fftr from ft8_lib, all in the arena (`ARENA_JS8`). Tests: 200 codewords satisfy every check, a flipped bit fails 3, the Costas arrays, slot math, 4 signals at -10 dB decoded in each submode with none false, a late slot skipped, a second open refused.
3. Messages, `js8_msg.h/.c`: every frame kind both ways, calls (portable, 3DA0, groups), grids, compound calls both ways, all 31 directed commands through build and join, Huffman and JSC round trips, the alphabet check, a long message joined and with one frame lost (marked lost, "..." at the gap), a message over the modem at -12 dB joined. Our JSC encoder takes the longest word: JS8Call's choice may give other bits for the same text, which decode the same.
4. Station, `js8_station.h/.c`: activity 40 (call, grid, SNR, offset, last heard; full: the stalest goes), heartbeats 20, inbox 16 (full: the oldest kept, `inbox_refused` counts). Settings, ours all off: heartbeat (every 30 min when on), auto replies SNR, GRID, INFO, STATUS, HEARING, ACK, QUERY. JS8Call: AutoreplyOnAtStartup true, AutoreplyConfirmation true, HeartbeatQSOPause true, HeartbeatAckSNR false (`Configuration.cpp`); its HB start state and interval not checked. Tests: nothing sent while off, one setting doesn't open another, the tables full. Relay and store and forward not built: they need a held-message store (the inbox's, with a checksum: `checksum_cmds`), MSG TO: and QUERY MSGS handling, and a relay path naming the next hop.
5. Roadmap 59 and the coverage row point here.

No cross-check against JS8Call's own encoder: it needs Qt, boost and fftw. A laptop test with JS8Call would confirm the CRC's xor, the generator's bit order (the parity-check test only proves it matches `Mn`/`Nm`), our frames decoding there and its frames here.

## Decode table (`make -C firmware js8-table` on 3defb1f: 10 slots of 4 signals a cell, white noise, 300-2200 Hz, dt -0.1 to +0.2 s; -28 to -24 dB: 0 everywhere)

| SNR dB | Normal | Fast | Turbo | Slow | Ultra |
|---|---|---|---|---|---|
| -20 | 5/40 | 0/40 | 0/40 | 15/40 | 0/40 |
| -18 | 34/40 | 3/40 | 0/40 | 32/40 | 0/40 |
| -16 | 40/40 | 33/40 | 0/40 | 37/40 | 0/40 |
| -14 | 40/40 | 40/40 | 14/40 | 37/40 | 1/40 |
| -12 | 40/40 | 40/40 | 40/40 | 36/40 | 19/40 |
| -10, -8 | 40/40 each | 40/40 each | 40/40 each | 37, 36/40 | 40/40 each |

No false decodes. Half at about -19 (Normal), -17 (Fast), -13.5 (Turbo), -12 (Ultra) against JS8Call's thresholds -24, -22, -20, -18. Slow tops out near 92 %: a guess, its one bin a tone (two would need 335 KiB).

## Sizes (`make -C firmware js8-size`, M7 -Os)

Code 11 054 B (modem 4 341, messages 5 646, station 1 067); deepest frame js8_decode 432 B. Tables 4.0 MB: the JSC dictionary (1.91 MB of words plus two 1 MB indexes); the rest is about 3 KiB. It doesn't fit the 2 MB flash: the glue needs a capped dictionary (`--words N`) or a packed index, and Normal can send Huffman only. Arena high-water (host): Normal 246 736 B, Fast 165 472, Turbo 99 712, Slow 245 240, Ultra 69 896, all inside 256 KiB; the spectrogram is most of it.

## What the fork glue needs

12 kHz USB audio into `js8_feed` with local time (no RX feed while sending); `js8_poll`/`js8_decode` from the main loop; the clock offset by `js8_set_offset`; at `JS8_EV_SLOT`, `js8_tx_prepare` (lead = the submode's start) and `js8_tx_fill` into the TX path, keyed only through the TX check, one frame a slot. The screen: the activity list and inbox from `js8_station`; T9 entry filtered by `js8_text_check`; a reply or heartbeat goes to `js8_build`. The JSC dictionary in flash (above).

## What the protocol needs for the web app's chat

A decode message per slot (submode, slot, per frame SNR, dt, Hz, 12 characters, flags); joined messages (from, to, command, text, lost); the activity, heartbeat and inbox tables; commands: send a text, submode, TX offset, the settings above, the clock offset.

## Checks

On dd1de0e: `make -C firmware check test` exit 0, every suite passing, js8 155 of 155 (fork suites skipped, no `uhsdr/`). On bbc89df (code as dd1de0e but one comment): `make hamlib` 33 of 33, pytest 32 passed, `node --test web/test/` 30 of 30; a fresh clone with `git submodule update --init` (ft8_lib 2.0, js8call v2.3.1) passed `make -C firmware test`; the clone is deleted.

Next: the coordinator merges `js8-host`; the dictionary's form on the radio (owner's choice: cap or pack); the glue after the FT8 glue; a laptop test against JS8Call; Slow's sensitivity.
