# tidy-1: WEFAX_STATE at HELLO, one FM discriminator, the CW menu ids at the enum's end

Branch tidy-1 in both repositories (main from ce98838, fork from 4119e9c0).

1. **WEFAX_STATE at HELLO** (fork 5d58745d): the dec glue watches each port's session bit (Pmr171Oproto_LinkState, as the crypt glue does); a new session sets a flag, and the next pass sends WEFAX_STATE to every session with PushAll, kept while one has no room. Only while the WeFax decoder is open (the push runs only then). No host test: no harness compiles pmr171_dec_glue.c (the glue tests are chan, txp, vox, aprs, send, cwtext), so nothing seen failing first. Same limit as CRYPT_STATE: a port that closes and says HELLO again inside one pass is missed.
2. **One FM discriminator (reverted by the coordinator, main and fork, 3 Dec 13:24 UTC: 12 bytes saved against SSTV about 40% slower a sample)** (main 85eed9b, fork 7a2bd401): firmware/fmdisc/ (fmdisc_init, fmdisc_step), struct fmdisc inside sstv_rx and wefax_rx, each receiver's taps (63), mix (1700, 1900 Hz) and rate kept. The renormalisation is a parameter: 1024 (SSTV, exact 1/sqrt) or 1 (WeFax, first-order each sample); the WeFax conjugate mix is the same oscillator with the sine negated, exact in IEEE. test_fmdisc: memcmp against both old loops over 300k samples, and a 2000 Hz tone reading 300 Hz within 0.1 Hz with either renormalisation.
   - Outputs bit-identical: test_fmdisc's memcmp, and a 60 s swept-tone bench hashes SSTV rows and ring 8d845818 and WeFax rows 4b95f515 before and after.
   - Bytes (arm-none-eabi-gcc, Cortex-M7, -O2, objects): sstv_rx + wefax_rx 11004 B text before, with fmdisc 10992 B after: 12 B saved. Image totals not compared with master.
   - Host time a sample (whole feed, best of 3, three interleaved runs): SSTV 502-517 ns before, 691-735 ns after (about 40% slower, not investigated: a call a sample with two out-pointers; the M7 not measured); WeFax 713-798 before, 725-802 after (same within noise).
3. **Finding 7** (fork e49f5b9a): nothing needs the seven ids in order: ui_menu.c uses them as switch cases, the ui_menu_structure.c rows name them, no comparison or range test on menu ids in ui/menu or pmr171, the link sends each row's number as it is, and web/ keeps items by label (localStorage holds theme, CW and schedule data, no ids). Moved after the last #endif, before MAX_RADIO_CONFIG_ITEM, unconditional. Every id after the old spot is back to its number before the CW rows; the seven get new numbers.

Rules held: nothing new in the RX-only image beyond receive code (fmdisc is receive); fmdisc has no const tables, so nothing in .bank2_ro.

## Checks (main 85eed9b, fork e49f5b9a)
- Host: test_fmdisc, test_sstv, test_wefax all passed; test_menuwalk ok; test_send_glue 55/0, _rx 7/0; test_cwtext_glue 192/0, _rx 1/0. `make -s -C firmware check` exit 0 after; not run before (no count to compare).
- firmware-pmr171: exit 0, 0 warning lines in the log (master's 37 per the brief; my count greps "warning:" and may differ from the script's count). layout ok: 4 sections in 0x08020000-0x0813ffff, reset 0x080202f9, store 0x08140000-0x0817ffff, guard 0x08140000-0x081bffff
- firmware-pmr171-rx: rx exit 0, 0 warning lines.

## Docs made out of date
- docs/protocol.md line 114 (WEFAX_STATE "pushed on each change of state and each 16 lines"): now also after HELLO. Not changed (protocol left alone).

## Next
- protocol.md line 114 as above; the SSTV host slowdown (try fmdisc_step static inline, measure on the M7); a dec glue host harness for the HELLO push.
