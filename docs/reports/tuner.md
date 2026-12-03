# tuner: report (roadmap 25)

Branch `tuner` from master 42fa23e. Static trace only: no device, no fork change. Docs b35a318, core 4b8f13c.

## Trace (item 1, b35a318: `docs/hardware-reference.md` Tuner relays, `docs/stock-firmware.md` tuner bullet)
- Relays: 20 latching relays on expanders 5 and 6 (AT_U8, AT_U3), two coil codes each on exp 6's three 4-bit groups; only changed relays are pulsed, 10 ms per pulse (high). 4-11 one bank (160-4000), 12-19 the other (15-1200): inductors in nH and capacitors in pF is a guess. 0-3 configuration, four patterns, bypass the first (high); which side each in-pattern puts the capacitors on: guess.
- Stock search: each inductor alone, keep the best, then capacitors added one by one, kept when better; stops at the first reading under VSWR-TUNER; about 44 readings at most (medium). Reading: 30 ms settle, 20 samples averaged (high).
- No match: keeps the best or bypasses, and writes the band trim as limit/SWR, so the meter shows the limit, not the real SWR (medium-low). Ours doesn't.
- Matches: RAM only, lost at power-off; not in the serial EEPROM (medium). Auto trigger: none on SWR; VSWR-TUNER is only the accept limit (medium). A tuner on/off flag recalls the band's match (medium). Carrier during a tune (power, mode, key, time limit): not read (low).

## Core (tuner 4b8f13c, tuner-2 d50517d): `firmware/tuner/`, `test_tuner`
- Layout keyed by model id and variant (PMR-171 row; no row, no tuner). Search: coarse 5x5 grid per side (none, then geometric); when its best is above the accept limit, golden-section line searches (about 12 readings each): the inductors with no capacitor (the series resonance), each side's capacitors one inductor value above it, marching up while that helps (3 at most), then the inductors at the best and at the grid's best capacitor. Then a pattern search in 8 directions over the value-sorted combinations (from step 4 after useful lines, else 32 down to 1), single relay flips, a second start from the other side's coarse best, then ridge lines; compares reflected/forward, stops at 1.20.
- Defaults: accept 3.0 (VSWR-TUNER 1.5-8.0), auto off, 160 readings, 20 s (2-40 s, under TOT), settle 30 ms, dwell 20 ms.
- Keying: policy check at start and again just before the key-up; lowest power held, key only at the lowest; relays move while keyed at the lowest step. Ends: any txprotect trip or key-up refusal (SWR included), PTT, stop, power up, unkey, step or time limit, TOT; bypass unless the best is within the accept limit at a limit.
- State byte 0/1/2 and `tun_trim_applies` (matched, in TX). Match record `tun_match_t`: 8 bytes per band, 12 bands (160-4 m).

## tuner-2
- Item 1, the four misses (d50517d): the line searches above. 1-800j at 21.2, 28.5, 50.2 MHz and 600+300j at 28.5 now match (1-800j needs the inductor within one value of resonance plus a few ohms; the grid steps over it). `test_tuner` 520 checks, 0 failed (was 8). Loads: 68 matchable, readings avg 95, max 160 (was 82 and 160 with 4 missed); 58 of 62 that can reach 1.5 did (was 54).
- Item 2, the stock's order simulated (4ededfa, in `test_tuner`, and a check that ours reaches at least as many): each inductor alone, keep the best, capacitors added one by one kept when better, stop at the first reading under the limit, both sides in turn (which sides the stock tries: not traced, an assumption). Of the 68 matchable loads: Ours: 58 within 1.5, 68 within 3.0, readings avg 95, max 160. Stock's order: 10 within 1.5 (limit 1.5: avg 28, max 32); 44 within 3.0 (limit 3.0: avg 15, max 32).
  Ours kept: it matches all 68 and gets 58 under 1.5; the stock's order is quicker but reaches 44 within 3.0 and 10 within 1.5 (its single-inductor first pass can't reach a resonance between inductor values).
- Item 3, the stock's tune carrier and trip (static, partial): the SWR trip is skipped only when VSWR-THRESHOLD is OFF or the scan byte `ts+0x142` is set (protect-trace); the tuner's state is `ts+0x143`, a different byte, and the tune step's listing showed no write to `ts+0x142`, so the trip probably still acts while tuning (low). The TUNE handler (`0x0805d29c`) calls only the relays, the icon and the match code: it does not key; what keys the carrier, its power, mode and time limit: not found (low). Recommendation: keep ours as built (the SWR trip ends a tune, bypassed) until the owner decides; a tuner flag in txprotect held only at the lowest step under a hard cap (say 10:1) stays the option.
- Item 4, TUNER_STATE: not done (budget).
- Checks: test_tuner 521 checks, 0 failed on 4ededfa (520/0 on d50517d). `make check test` not run: the merge-check lock was held by another job for the whole budget (the run was stopped while still waiting). test_txpolicy, test_txprotect, test_oproto: not rerun (this job changed only `firmware/tuner/` and `test_tuner.c`).

## Next
- Run `make -s -C firmware check test` after the merge-check lock on this branch's head.
- Item 3: find what keys the tune carrier: the readers of `ts+0x143` not yet read (`0x08051942`, `0x08051d3e`, `0x08052fb8`, `0x08056d80`, which loads it at its start), and the tune step's caller (start of the function holding `0x0805d81e`); check them for a key call, a power or mode write, a timer, and a write to `ts+0x142`.
- Item 4: TUNER_STATE in `firmware/oproto/`, id 0xA8, capability bit 23, a push like HOP_STATE (state, band, last SWR x100, readings, end reason), encode/decode test, `docs/protocol.md`.
- Fork glue (relay writes through exp 5/6 coil codes, menu rows, the tune key, the trim gate); store record in the config store, never the serial EEPROM; device: relay polarity and sides by SWD before any key-up, each key-up with the owner there.
