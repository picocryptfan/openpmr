# setup-trace-4: the stock's band edges, the trims' readers, which SWR the trip sees

Brief `docs/briefs/setup-trace-4.md`; docs only, static reading of the SWD backup's app (`tools/stock-ana.sh`, a listing and a table reader outside every repository, deleted). `ts` = `0x2405d3a0`. 29 Nov 2026.

## 1. Band index `ts+0xab` (high)
- Writers: `0x08047196` stores the result of `0x0804591c` (frequency to band: UHSDR's GetBand, cached last band, then a scan of bands 0-16, f in band when start <= f <= start + size; none gives 17); `0x08051162` the band keys' pick, after `0x08045e78(band, ts+0x128)`; `0x0809556c` 0xff on a settings reset.
- Table: pointer `0x240003e4` = region table `0x080e619c`[region `ts+0x5bd`] (5 regions), 17 RAM entries of start, size, name, set from the start-up data copy (values below are those, editable at run time: not read). Edges in MHz, upper edge inclusive:
- ALL: 0 1-3.5, 1 3.5-5.3515, 2 5.3515-7, 3 7-10.1, 4 10.1-14, 5 14-18.068, 6 18.068-21, 7 21-24.89, 8 24.89-28, 9 28-50, 10 50-74, 11 74-118, 12 118-230, 13 400-520, 14 230-330, 15 330-400, 16 0.472-0.479 (each upper edge 1 Hz below the next start, 13 and 16 exact).
- ITU 1: 0 1.81-2.0, 1 3.5-3.8, 2 5.332-5.405, 3 7.0-7.2, 4 10.1-10.15, 5 14.0-14.35, 6 18.068-18.168, 7 21.0-21.45, 8 24.89-24.99, 9 28.0-29.7, 10 50-54, 11 26-28, 12 118-225, 13 300-520, 14 210 only, 15 0.1357-0.1378, 16 as ALL. ITU 2: as ITU 1 but 0 1.8-2.0, 1 3.5-4.0, 3 7.0-7.3, 14 70-74. ITU 3: as ITU 1 but 0 1.8-2.0, 1 3.5-3.9. AIR: not read.
- Not the receive filters' index: those pick an entry by frequency (rf-switch.md), medium.

## 2. Trims' readers (high)
- The SWR routine `0x08046638` reads both by `ts+0xab`: forward u16 at struct `0x24017014` + 4 + 2 x (band + 0x130) = `0x24017278` + 2 x band; SWR at + 4 + 2 x (band + 4) = `+0xc` + 2 x band. So slot k = band index k.
- SWR: 45-55 = index 0-10 (160 m to 6 m), 496 = 11, 497 = 12, 498 = 13. Forward: 499-509 = 0-10, 527-531 = 11-15. Index 14-16 (SWR) and 16 (forward) read past their group, and index 17 (no band) reads past both: words outside these ids. protect-trace-4's band list (45 = no band) is wrong: 45 is index 0.

## 3. Which SWR the trip sees (high for the trip, medium for the meter)
- After the SWR formula and the 14 cap: only when `ts+0x143` is 1 (not read; a flag) and in TX (`ts+0xaf` 1), and only when SWR <= 8 or band index 0-1, trimmed = SWR x trim / 100, stored to `swrm+0x20` only if smaller than the SWR. So the trim lowers the SWR only. Then cap 14, floor 1.
- The trip then compares `swrm+0x20` (the trimmed SWR) with `ts+0x455`, 25 results in a row. The meter's smoothed value reads the same field after it (medium: `0x0804eeb0` not re-read).

## What changes in tx-cal-import
- Item 2: the slot is the stock's band index from the tables above for the region setting (id 34), not UHSDR's bands; index 17 gives x1; SWR index 14-16 and forward 16 give x1. Keyed by model id and board variant as briefed.
- Item 4: trip and meter on the trimmed SWR; the stock trims only downward, above SWR 8 only on index 0-1. Whether ours keeps the `ts+0x143` gate: the coordinator's call (unknown flag).

## 4. Not done (budget): `0x080427d6`, `0x0805ce0e`, `0x080731b8`, the consumer of `0x0807ee40`, the writer of `0x2405d2d0`.

## Commits and checks
- Docs commit: this report, `docs/stock-firmware.md` (trims bullet, new band index bullet), `docs/reports/setup-trace.md` rows 45-55 and 499-509, in place. `make -s -C firmware check test` on `0e40406`: exit 0, txprotect 0 failed; si5351 and flash store skipped (no `uhsdr/`). 15 of 16 calls; item 4 not reached. No device, build or fork.

## Next
- Read what `ts+0x143` is, the AIR table, and the item 4 addresses.
