# tuner: report (roadmap 25)

Branch `tuner` from master 42fa23e. Static trace only: no device, no fork change. Docs b35a318, core 4b8f13c.

## Trace (item 1, b35a318: `docs/hardware-reference.md` Tuner relays, `docs/stock-firmware.md` tuner bullet)
- Relays: 20 latching relays on expanders 5 and 6 (AT_U8, AT_U3), two coil codes each on exp 6's three 4-bit groups; only changed relays are pulsed, 10 ms per pulse (high). 4-11 one bank (160-4000), 12-19 the other (15-1200): inductors in nH and capacitors in pF is a guess. 0-3 configuration, four patterns, bypass the first (high); which side each in-pattern puts the capacitors on: guess.
- Stock search: each inductor alone, keep the best, then capacitors added one by one, kept when better; stops at the first reading under VSWR-TUNER; about 44 readings at most (medium). Reading: 30 ms settle, 20 samples averaged (high).
- No match: keeps the best or bypasses, and writes the band trim as limit/SWR, so the meter shows the limit, not the real SWR (medium-low). Ours doesn't.
- Matches: RAM only, lost at power-off; not in the serial EEPROM (medium). Auto trigger: none on SWR; VSWR-TUNER is only the accept limit (medium). A tuner on/off flag recalls the band's match (medium). Carrier during a tune: see tuner-3.

## Core (tuner 4b8f13c, tuner-2 d50517d): `firmware/tuner/`, `test_tuner`
- Layout keyed by model id and variant (PMR-171 row; no row, no tuner). Search: coarse 5x5 grid per side (none, then geometric); when its best is above the accept limit, golden-section line searches (about 12 readings each): the inductors with no capacitor (the series resonance), each side's capacitors one inductor value above it, marching up while that helps (3 at most), then the inductors at the best and at the grid's best capacitor. Then a pattern search in 8 directions over the value-sorted combinations (from step 4 after useful lines, else 32 down to 1), single relay flips, a second start from the other side's coarse best, then ridge lines; compares reflected/forward, stops at 1.20.
- Defaults: accept 3.0 (VSWR-TUNER 1.5-8.0), auto off, 160 readings, 20 s (2-40 s, under TOT), settle 30 ms, dwell 20 ms.
- Keying: policy check at start and again just before the key-up; lowest power held, key only at the lowest; relays move while keyed at the lowest step. Ends: any txprotect trip or key-up refusal (SWR included), PTT, stop, power up, unkey, step or time limit, TOT; bypass unless the best is within the accept limit at a limit.
- State byte 0/1/2 and `tun_trim_applies` (matched, in TX). Match record `tun_match_t`: 8 bytes per band, 12 bands (160-4 m).

## tuner-2 (d50517d, 4ededfa)
- Line searches fixed the four misses (`test_tuner` 521 checks, 0 failed). Ours: 68 of 68 matchable loads within 3.0, 58 within 1.5, readings avg 95, max 160. The stock's order, simulated: 44 within 3.0, 10 within 1.5, quicker (avg 15-28 readings). Ours kept.

## tuner-3 (branch `tuner-3` from master a733699)
- Item 1, the stock's tune carrier (e71e257, `docs/stock-firmware.md` tuner bullet; static, no device). The tune step's caller (`0x08050d6c`) is the VSWR scan's keyer: it sets `ts+0x142`, keys through `0x08047784` (power range `ts+0x128` swapped for `ts+0x255` unless that is 2, then the PTT handler `0x080473e8(1,1)`), runs the tune step (`0x0805d7f0`) when its argument is set and the band's PA is HF (`0x0804ee70`), then clears `ts+0x142` and unkeys. The key handler `0x08057618` (no app open) sets `ts+0x5b0` and calls the scan helper `0x08057234`: saves mode and level, sets CW (mode 2), steps the level down once from FULL, keys. Refused in mode 4 and while `ts+0x1e1` is set. High for the code; medium that `0x08057618` is long TUNE's handler.
- Time limit: none in the keyer or the tune step (recall at once, else until under the limit or the search ends); waits of 200 ms to 1 s that unkey sit in a periodic routine (`0x08057650`): medium-low.
- SWR trip: `ts+0x142` is the flag that skips it, set for the whole tune, so the stock's SWR trip does not act during a tune (high for the code path, medium that every tune takes it). Owner's question (STATUS Waiting on me 23): ours still ends a tune on the SWR trip, as built; the stock's behaviour is now known, the choice stays the owner's. The option: a tuner flag in txprotect, held only at the lowest step under a hard cap (say 10:1).
- Item 2, TUNER_STATE (d669d50 code and tests, e235962 `docs/protocol.md`): id 0xA8, cap bit 23, radio to client, 7 bytes: u8 state (0/1/2), u8 band (0-11, 255 none), u16 last SWR x100, u16 readings, u8 end reason (`tun_result_t`, 0-17 accepted). Decode refuses state above 2, band 12-254, end above 17; a short payload is a length error; a longer one is accepted.
- Tests: `test_oproto` `t_tuner_state` (11 checks: bytes, round trip, short, longer, bad state, bad band, no band, bad end, no room, cap bit): 0 failed, vectors 80 good, 62 bad. `node --test web/test/` 93 tests, 93 passed (new: "TUNER_STATE decodes ..."), both on d669d50. `make check test` and `test_tuner` not run (lock held; `firmware/tuner/` untouched).

## Next
- Run `make -s -C firmware check test` on this branch's head (merge check).
- Fork glue: relay writes through exp 5/6 coil codes, menu rows, the tune key, the trim gate, sending TUNER_STATE (on change, after HELLO, on taking control) and setting cap bit 23; then the store record (config store, never the serial EEPROM).
- Device: relay polarity and sides by SWD before any key-up; each key-up with the owner there and their OK.
- Stock, if wanted: confirm `0x08057618` is long TUNE's handler (the key table), and what mode 4 and `ts+0x1e1` are.
