# cat-hop: stock CAT 0x49 (frequency hopping) on ours, and CAT 0x44's reply checked

Brief `docs/briefs/cat-hop.md`, 10 Dec 2026 UTC. Branch `cat-hop`: main ab1c2abc (last code), fork a7a8e3a3. No device. Stock addresses from the V3.7.2 backup (`tools/stock-ana.sh`).

## 0x44: the reply, from its own case `0x0804e0d4` (high)
- Base `0x2401773c` (the literal at `0x0804e102`, by xref) + 0x74 n; n = d0 d1 BE clamped 0-999 (`0x0804d6d2`). `0x0803bb84` writes big-endian. CAT 0x41 (`0x0804e050`) reads the frequencies at base +0x3C, +0x40 = record +0x18, +0x1C, so records start at base +0x24 and 0x44's base +0x70-0x89 is record +0x4C-0x65, the DMR fields 0x43 writes.
- Data: 0-1 n BE; 2-5 bytes +0x4C-0x4F; 6-9 u32 +0x50 BE; 10-13 u32 +0x54 BE; 14-21 bytes +0x58-0x5F; 22-23 u16 +0x60 BE (a word load, bits 15-8 then 7-0); 24-25 bytes +0x64, +0x65. +0x62, +0x63 aren't sent. No frequency, mode or name.
- Ours differed (RX, TX frequency and mode at 6-14). Now n BE, then 24 zeros: ours holds no DMR channel fields (cat-unknown: not mapped). Code 5dcac458; docs 5dcac458 (start-trace § 5 correction bullet, stock-firmware.md's 0x44 line and two record-table notes).

## 0x49: Hop on or off (main d6179918, fork a7a8e3a3, panelsim stub ab1c2abc)
- Dispatcher, new `hop_set` op: d0 nonzero on, zero off, then the echo. d1-d4 ignored: ours' Hop has no hop count (`hop_settings_t`: set, range or memories, step, rate, pattern, time, hold) and no field like the stock's +0x11, +0x12 (not known there either). What the stock's count does isn't traced, so mapping it to the rate or the channel count would be a guess.
- TX: on is refused (ours starts a set only in receive, `Pmr171Hop_Changed` defers it, and key-ups are refused while Hop is on); off works keyed (`stop()` retunes only in receive).
- Fork: `Pmr171Hop_Cat` queues the request; `Pmr171Hop_Poll` (main loop) applies it as the HFSS app's key does (the row, then `Pmr171Hop_Changed`), dropping on while keyed. Queued because the RS232 and BT CAT paths' context wasn't checked. A refused start (no key, a set crossing a filter edge) leaves Hop off with its note, as from the panel; CAT still echoes, as the stock does.
- The stock saves and restores the VFO around FHSS; ours' hop glue already returns to the dial on stop.

## Tests (test_cat, host)
- All pass on the code commits. Mutants, each fails: d0 not normalised (1 CHECK), TX test removed (3), off refused in TX too (2), the call removed (6), a frequency back in 0x44 (2), the mode back (1).

## Checks
- firmware-pmr171 (main ab1c2abc, fork a7a8e3a3): rc 0, 135 s, 36 warnings, 0 errors; flash guard 59/0; layout, legacy, EEPROM, NOR, pins (57) ok, negative tests ok; bank 1 72,656 B free.
- firmware-pmr171-rx (same commits): rc 0, 155 s, 36 warnings, 0 errors; flash guard 59/0; layout, legacy, EEPROM, pins (53) ok (no NOR line in its log); bank 1 146,844 B free.
- The hop and channel host tests: not touched (no hop or chanstore code changed); `make check test` and panelsim are the coordinator's.

## Findings for the coordinator
- `chanimport_src` copies a record from its start (block +0x24) into `chan_record_t`, whose offsets count from the block (rx_hz 0x3C = record +0x18). Whether chanstore shifts by 0x24 wasn't checked: imported channels may be read 0x24 off.
- `cat_dispatch.h`: the `chan_mode` line carries 0x54's region comment at its end (from cat-unknown); left.
- `docs/reports/cat-unknown.md`'s 0x49 row still says "not done"; left (its report).

Next: the coordinator's merge check.
