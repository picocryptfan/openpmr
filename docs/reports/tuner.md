# tuner: report (roadmap 25)

Branch `tuner` from master 42fa23e. Static trace only: no device, no fork change. Docs b35a318, core 4b8f13c.

## Trace (item 1, b35a318: `docs/hardware-reference.md` Tuner relays, `docs/stock-firmware.md` tuner bullet)
- Relays: 20 latching relays on expanders 5 and 6 (AT_U8, AT_U3), two coil codes each on exp 6's three 4-bit groups; only changed relays are pulsed, 10 ms per pulse (high). 4-11 one bank (160-4000), 12-19 the other (15-1200): inductors in nH and capacitors in pF is a guess. 0-3 configuration, four patterns, bypass the first (high); which side each in-pattern puts the capacitors on: guess.
- Stock search: each inductor alone, keep the best, then capacitors added one by one, kept when better; stops at the first reading under VSWR-TUNER; about 44 readings at most (medium). Reading: 30 ms settle, 20 samples averaged (high).
- No match: keeps the best or bypasses, and writes the band trim as limit/SWR, so the meter shows the limit, not the real SWR (medium-low). Ours doesn't.
- Matches: RAM only, lost at power-off; not in the serial EEPROM (medium). Auto trigger: none on SWR; VSWR-TUNER is only the accept limit (medium). A tuner on/off flag recalls the band's match (medium). Carrier during a tune (power, mode, key, time limit): not read (low).

## Core (items 2-3, 4b8f13c): `firmware/tuner/`, `test_tuner`
- Layout keyed by model id and variant (PMR-171 row; no row, no tuner). Search: coarse 5x5 grid per side (none, then geometric), pattern search in 8 directions over the value-sorted combinations (steps 32 to 1), then single relay flips; compares reflected/forward, stops at 1.20. Chosen over the stock's order because it reaches lower SWR (stock's not simulated: Next).
- Simulated loads (7 bands x 12 loads, L network both sides, ground truth by brute force): 68 matchable, avg 82 and max 160 readings; 54 of 62 that can reach 1.5 did. 15 unmatchable bypass cleanly.
- FAILS, a finding: 4 matchable loads missed (1-800j at 21.2, 28.5, 50.2 MHz, narrow resonances; 600+300j at 28.5 MHz). `test_tuner` 520 checks, 8 failed (these 4, two checks each). Not weakened: the search needs a second start (fine from each side's coarse best) or more coarse levels.
- Defaults: accept 3.0 (VSWR-TUNER 1.5-8.0), auto off (trace found none), 160 readings, 20 s (2-40 s, under TOT), settle 30 ms, dwell 20 ms.
- Keying: policy check at start and again just before the key-up (refusal: nothing moves, no key); lowest power held, key only at the lowest; relays move while keyed at the lowest step (as the stock appears to). Ends: any txprotect trip or key-up refusal (SWR included, no scan flag), PTT, stop, power up, unkey, step or time limit, TOT; bypass unless the best is within the accept limit at a limit.
- State byte 0/1/2 and `tun_trim_applies` (matched, in TX). Match record `tun_match_t`: stored, side, L mask, C mask, SWR x100, 2 reserved: 8 bytes per band, 12 bands (160-4 m).

- Checks on 4b8f13c: `make -k check test` (after the merge-check lock): check clean; test_crypt 108/0, test_hop 77/0, test_tuner 520/8 failed; the main test list did not run (its recipe waits on run-tuner). By name: test_txpolicy, test_txprotect, test_oproto pass.

## Next
- tuner-2 (running): item 1 d50517d (test_tuner 520/0, avg 95, max 160); item 2: stock order 10/68 within 1.5, 44/68 within 3.0 (max 32 readings), ours 58 and 68: ours kept. Next: item 3.
- Fix the 4 misses (above), then simulate the stock's order for a step-count comparison.
- SWR trip at the lowest step: a load worse than VSWR-THRESHOLD trips at the first reading and the tune ends bypassed. Stock: not read. Ours should: let txprotect take a tuner flag like the sweep's scan flag, held only at the lowest step and under a hard cap (say 10:1), owner's call.
- TUNER_STATE (oproto 0xA8, capability bit 23): not done (budget). Fork glue: relay writes through exp 5/6 coil codes, settle counted after the pulses; menu rows VSWR-TUNER and the auto trigger; the tune key; the trim gate in the meter.
- Store record: 12 x `tun_match_t` in the config store, never the serial EEPROM. Device: confirm relay polarity and sides by SWD before any key-up; each tune's key-up with the owner there.
