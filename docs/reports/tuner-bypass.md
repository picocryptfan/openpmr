# Tuner bypass: the stock's wanted positions (17 Dec 2026)

Branch `tuner-bypass`, from master 9e77e073. Brief: the coordinator's `tuner-bypass` (Aram's review: our bypass is the inverse of the stock's). No radio, no firmware build (the coordinator queues it).

## The check: the finding holds
- The stock (`docs/hardware-unknowns.md` row 45, hw-static-2, high): `0x0805d260` sets relays 0-3 wanted 1 1 0 1 with the latched copy 0 0 1 0, then relays 4-19 wanted 0 with the latched copy 1, so all 20 pulse. The writer pulses a relay when wanted differs from latched, then copies wanted into latched. The match words store the wanted array (`0x24036790`, setup-trace-5). `docs/hardware-reference.md` 421-428: the four configuration patterns (0 0 1 0, 1 1 1 0, 1 1 1 1, 1 1 0 0) are the latched copy; the wanted positions are their inverse.
- The start-up codes in row 45 (group 0: 1, 11, 8, 15; group 1: 1, 3, 5, 7, 13, 15, 9, 11; group 2: 0, 2, 4, 6, 12, 14, 8, 10) decode, with the table's bases and polarity, to wanted 0x0000b. Ours agrees: `TUN_RLY_START` 0x0000B (`firmware/tuner/tuner.h:257`), `tun_rly_startup` (`tuner.c`, the planner), and the existing test that each start-up position's code is the stock's sequence.
- Our layout was built from the latched copy: bypass 0xFFFF4 (config 0 0 1 0, every bank relay at 1) and sides 0x7, 0x3 (1 1 1 0, 1 1 0 0) at `firmware/tuner/tuner.c:19` on master. Every relay position the engine gives the glue comes from these: init `tuner.c:125`, `go_bypass` `:472`, the stock search's bypass read `:539`, every set through `tun_pattern` `:129` (side pattern plus the bank bits), and `tun_decode` `:137` (bypass by its config bits, sides by theirs). The glue copies them to the planner: `apply()` (`pmr171_tuner_glue.c:211-212`), and `rly.want = tn.lay->bypass` at `:286`, `:339`, `:360`.
- So, after start-up (`tun_rly_startup`, glue `:203`), the first tick (`last_on`/`last_band` differ) runs `tun_bypass` or `tun_recall`, and with no stored match both want 0xFFFF4: all 20 relays move, the config relays to 0 0 1 0 wanted, which is the stock's latched copy, not its bypass. Shown by the new test failing on master's values (below).
- The L and C bit maps (relays 4-11 inductors, 12-19 capacitors, `l_relay`/`c_relay`) are not built from the latched copy and stay. Polarity (bank bit 1 = element in, `invert` 0) stays a guess; it fits the stock's bypass wanting every bank relay at 0 if bypass takes every element out, which is not read.
- The search's own steps use only `tun_pattern` and masks: no other relay constant in `tuner.c` (checked by search).

## The fix (abec8992)
- `firmware/tuner/tuner.c:25`: bypass 0x0000B (wanted 1 1 0 1, banks 0); sides 0x8 and 0xC (wanted 0 0 0 1 and 0 0 1 1, the inverses of 1 1 1 0 and 1 1 0 0; which side each is stays a guess). The third pattern, 1 1 1 1 (wanted 0 0 0 0), stays left out. The table's comment says every value is a wanted position.
- The glue needs no change: it takes bypass from the layout.

## Tests (abec8992)
New block in `firmware/test/test_tuner.c` (705-733), through the real code (`tun_init`, `tun_bypass`, `tun_recall`, `tun_pattern`, `tun_decode`, the planner): init and bypass give `TUN_RLY_START`; the start-up positions decode as bypass; each side is the inverse of the stock's latched pattern; with the tuner off and on (no match), `tun_rly_startup` then the glue's `want = o.relays` makes no pulse in 50 ticks.
- On master's values: 8 checks failed (init ffff4, decode, both sides 7 and 3, bypass ffff4 twice, 20 pulses twice).
- On abec8992: `test_tuner` 942 checks, 0 failed. Only `test_tuner` was run (the one binary built from `tuner.c`); no full suite.

## Findings for the next review (not changed)
- The glue sets `rly.want = tn.lay->bypass` (`:286`, `:339`, `:360`) without `^ invert`, where the engine uses `bypass ^ invert`. Same value while `invert` is 0; wrong for a layout with an invert.
- A saved match stores the side index and masks, not raw relays (`save_record`, glue `:472`): an old record's side 0 now drives 0 0 0 1 instead of 1 1 1 0. Records with matches exist only if a tune ran with the relays on; whether any unit has one is not known.

## What the other pull requests need after this merges
- #26 (`tuner-relay-image`): `tools/swd/run.py` `TRLY_BYPASS = 0xFFFF4` becomes 0x0000B (from the layout); its `at` text then calls the same value both "bypass" and "the start-up positions". Its report and `docs/device-runs.md` steps 2 and 4: after start-up with the tuner off, no relay moves (no clicks); only a tune's start or a forget (`rly_forget`, tuner off) pulses all 20, to 0x0000b. Its report's expected values say 0xffff4 and "all 20 relays from 0x0000b to 0xffff4": both change. `tools/swd/test_run.py` tests on that constant need their values updated.
- #104 (`tuner-relay-safe`): `rly.safe = tn.lay->bypass` picks up 0x0000B with no change; same missing `^ invert` as above. Its tests use their own value (0x00005). Its report's "every relay goes to the bypass" stays true.
- #113 (`relays-on`): no relay value in its diff; rerun its panelsim relay scenes after master is merged in. The scenes read (`rlywaitmove`, `rlyfail`) start a tune, which forgets every position, so they still see moves; any scene that expects writes in the ticks just after start-up would now see none (not found in the scenes read).

## Docs out of date
None on master: the hardware reference and row 45 already say wanted is the inverse. The three branches above, as listed.

## Next
The coordinator queues the build and merge check; the jobs for #26, #104 and #113 take the list above.
