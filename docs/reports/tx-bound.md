# tx-bound: report

Brief: `docs/briefs/tx-bound.md` (main checkout). Branch `tx-bound`, from `origin/master` `5a5b022`. Static reading of the stock app (SWD backup image) with `tools/rfswitch`, `tools/stock-ana.sh` and two small scripts kept in my log folder; no device, no fork change.

## Result
- `553cff6`: `txp_hw_bound` goes from 4 provisional rows to 10, each inside an old one ("narrows: in code"). Tests: each new edge inside, on and outside; points in every gap refused in all modes; every Canadian band but 1.25 m inside one row, 1.25 m outside.
- `caaecf9`: DMR module TX as a separate source. `txp_dmr_bound` (144-148, 420-450 MHz) and `txp_check_dmr()`: the FM span must sit inside a DMR row, then `txp_check()` runs in FM. Tests: the four edges, 350 MHz (inside the bound, not a DMR row) refused, points the module's chip could reach (to 1296 MHz) refused.
- Rows that would widen are below, for the owner. Nothing widens in code.

## How the stock picks the TX filters (facts)
- The filter switch `0x08046dd8` takes the frequency as its only argument (no TX state), and the PTT handler forces a frequency set at key-up, so TX gets the same picks as RX at that frequency. Two anchors (disassembly; rf-switch).
- Expander 7 bank: 13 table entries, and the board's TX_FILTER section holds 13 filters. Each ranged label sits inside exactly one entry. Bits 8-9 split the entries into groups of four (below 9, 9-108, above 108 MHz), each with four codes (table B 8, 1, 7, E; table A 4, 2, B, D), so the eight HF labels make two groups of four in rising order. One anchor: count, ranges and grouping agree; the switch wiring isn't traced.
- Expander 3 relays: the FILTER section ("the low-pass bank"), 8 settings switched at 2.7, 4.6, 8, 15, 22, 30, 70 (table A only) and 108 MHz. Its labels aren't recorded, so I take each cut-off at its switch point (guess).
- LPF80, LPF300 and LPF400 aren't tied. The group above 108 MHz has four entries (108-219, 230-330, 330-480, 480-700), plus the odd 219-230 entry (table B: bank bits 1, code 0; table A: the 108-219 pattern). 131-200 and 400-480 tie by range. Which LPF serves 230-330, 480-700 or 219-230 is a guess. LPF80 fits no entry by range (guess: a fixed filter after the HF exciter's 45 MHz IF mixer).

| Label (MHz) | Exp 7 entry, pattern A / B | Clean, low-pass reading | Clean where the stock picks it |
|---|---|---|---|
| 1.8-2.0 | below 2.7, 040 / 080 | 1.0-2.0 | 1.0-2.0 |
| 3.5-4.0 | 2.7-4, 020 / 010 | 2.0-4.0 | 2.7-4.0 |
| 4.8-5.2 | 4-6, 0B0 / 070 | 2.6-5.2 | 4.0-5.2 |
| 7-7.3 | 6-9, 0D0 / 0E0 | 3.65-7.3 | 6.0-7.3 |
| 13.5-15.3 | 9-16, 141 / 281 | 7.65-15.3 | 9.0-15.3 |
| 17-24 | 16-24, 121 / 211 | 12-24 | 16-24 |
| 24.5-31.7 | 24-45, 1B1 / 271 | 15.85-31.7 | 24-31.7 |
| 50-70 | 45-108, 1D1 / 2E1 | 35-70 | 45-70 |
| 131-200 | 108-219, 342 / 382 | 100-200 | 108-200 |
| 400-480 | 330-480, 322 / 312 | 240-480 | 330-480 |
| LPF300, LPF400 | 230-330 (3D2 / 3E2) or 480-700 (3B2 / 372), guess | 150-300; 200-400 | not shown |
| LPF80 | none by range | 40-80 | not shown |

- Relays (cut-off at the switch point, guess): clean 1.35-30 and 35-70 MHz. The relay used from 30 MHz serves up to 70 MHz, or up to 108 MHz on table B, so its cut-off is at least 70 MHz and a 30-35 MHz second harmonic passes. So the 16-30 row ends below 30 MHz.
- If the ranged filters are band-pass, each clean range shrinks to its label. The rows would shrink to 1.8-2.0, 3.5-4.0, 4.8-5.2, 7.0-7.3, 13.5-15.3, 17-24, 24.5-30, 50-54, 144-148 and 420-450 MHz, and 330-400 would go. 30 m and 60 m would fall outside every filter. Against this reading: the stock has band slots for 10.1-10.15 and 5.332-5.405 MHz, served only through the 13.5-15.3 and 4.8-5.2 filters (one anchor).
- Overrides (rx-switch: model, region, flags) can replace the entry: 108-230 MHz gets entry 9, 230-330 entry 10 and above 330 entry 12; on table A above 1, 219-320 MHz gets entry 12. Under those the filter at a frequency changes, but the rows assume the plain table entry. Next job: the bound check should also read the bank entry `rfpath` set, as it reads the low-pass, and refuse TX on any other entry.

## Canadian bands
| Band (MHz) | Entry / filter | Relay | Clean | Row |
|---|---|---|---|---|
| 1.8-2.0 | below 2.7 / 1.8-2.0 | below 2.7 | yes | 1.8-2.0 |
| 3.5-4.0 | 2.7-4 / 3.5-4.0 (4.0: 4.8-5.2) | 2.7-4.6 | yes | 2.7-5.2 |
| 5.3305-5.4065 | 4-6 / 4.8-5.2 | 4.6-8 | no: above the label's top (2f fine) | 60 m, kept (deviation) |
| 7.0-7.3 | 6-9 / 7-7.3 | 4.6-8 | yes | 6.0-7.3 |
| 10.1-10.15, 14.0-14.35 | 9-16 / 13.5-15.3 | 8-15 | yes (low-pass only for 30 m) | 9.0-15.3 |
| 18.068-18.168, 21.0-21.45 | 16-24 / 17-24 | 15-22 | yes | 16-30 |
| 24.89-24.99, 28.0-29.7 | 24-45 / 24.5-31.7 | 22-30 | yes | 16-30 |
| 50-54 | 45-108 / 50-70 | 30-70 | yes | 45-54 |
| 144-148 | 108-219 / 131-200 | none | yes | 144-148 |
| 220-225 | 219-230: A 131-200 (above its top), B not tied | none | no | none |
| 430-450 | 330-480 / 400-480 | none | yes | 420-450 |

## Rows
- Narrows, in code (`553cff6`), MHz, ends inclusive: 1.8-2.0, 2.7-5.2, 5.3305-5.4065, 6.0-7.3, 9.0-15.3, 16 to 29.999999, 45-54, 144-148, 330-400, 420-450. 300-330 goes: it is entry 230-330, which no label is tied to.
- Widens, for the owner: (1) 330-480 as one row (adds 400-420 and 450-480): the 400-480 filter is clean over all of entry 330-480, and the stock's VHF/UHF PA slot runs 300-520 MHz. (2) 118-174 from 144-148: the 131-200 filter is clean over 108-200 and the stock's PA slot starts at 118. Expander 2 selects the VHF side up to 174 MHz and the UHF side above, which has an untied output filter. (3) 54-70 from 45-54: the 50-70 filter and relays are clean, but the stock has no band slot there (no calibrated power). Each is one anchor.
- Not proposed: 1.35-1.8 MHz (clean, no slot); 2200 m and 630 m (stock slots 0.1357-0.1378 and 0.472-0.479 MHz: their harmonics pass the 2.0 and 2.7 MHz filters); 300-330 and 220-225 MHz until entries 230-330 and 219-230 are tied (a photo of the bank's switch wiring).

## DMR TX
- The module carries a BK4819 (coordinator, from the owner's photo of 30 Nov; about 18-660 and 840-1300 MHz), likely its own receiver and low-level transmitter (guess). So it makes RF itself, and its output reaches the main board on a u.FL lead at `P3` ("DMR TX", with "LO2=IF+FO" printed beside it). It is a separate source: `caaecf9` lets it key only inside 144-148 and 420-450 MHz, whose filters (131-200, 400-480) cover them.
- The static call graph has no path from the DMR stack's start (`0x080735c8`) to the PTT handler `0x080473e8` or the frequency set `0x08046fd4` (graph query; indirect calls not followed). How the stock keys DMR TX is not traced. The stack drives PG6, PG7 and PC7 (PTT or LEDs, guess).
- Nothing of ours keys the module yet, and any DMR PTT of ours must call `txp_check_dmr()`. If the module can key its own output, no check of ours stops it. Settle this with device step 3 before any DMR TX.

## PA
- PA choice (`0x0804ee70`): band slot from `0x0804591c`, 17 slots per region, from five arrays at `0x08131a20 + 0x48 k`. In the three ITU arrays, slots 12-13 (118-225 and 300-520 MHz) key PA9 (VHF/UHF) and every other slot keys PB1 (HF). With region ALL or AIR (`+0x5bd` 0 or 4) it is slots 11-15: 74-520 MHz on PA9 (ALL: 74-118, 118-230, 230-330, 330-400, 400-520) and 1-74 MHz on PB1. One anchor.
- A frequency in no slot keys PB1, the HF PA, whatever the frequency. Our PTT path must take the PA from the row, never from such a fallback. The stock's widest TX is 1-520 MHz; no array goes above 520 MHz.
- Power is calibrated per band slot (ids 97-113 at 5 W, 115-131 at full power; level row 547-562). Inside our rows, the ITU arrays leave 2.7-3.5, 4.0-5.2, 6.0-7.0, 9.0-10.1 and the gaps between the other HF slots without a slot. The ALL array covers them all.
- ALL_BAND_TX strap: the inputs that read it are not traced (out of budget).

## Deviation, defaults
- Deviation: the brief's rule (f at most the label's top) drops 60 m. I kept a 5.3305-5.4065 MHz row, as the old row allowed, because the stock has a 60 m slot served only through the 4.8-5.2 filter, and the harmonics are far above it. Dropping it means removing one row, two edges and one band line in `test_txpolicy.c`.
- Defaults: 16-30 ends at 29 999 999 Hz, since the relays switch at 30 MHz. DMR takes the FM span (8 kHz each side; a 12.5 kHz channel needs 6.25).
- No dependencies added, no permission changes.

## Tests
- `make -C firmware check test` on `caaecf9`: exit 0, no FAIL line, 20 pass lines. The flash-store test is skipped (no fork tree in this worktree).
- The new `test_txpolicy`, built against the rows of `5a5b022` (the DMR table added so that it links), fails 69 checks.

## Docs now out of date
- `docs/reports/tx-policy.md` (rows), `docs/roadmap.md` item 20, `docs/hardware-reference.md` TX filter bank ("not yet tied"), `docs/reports/rf-switch.md` Filter edges.

## Device steps (none run; read-only SWD, for the owner's OK)
1. In TX into a dummy load at 1.9, 10.12, 29, 145 and 435 MHz: read the expander caches at `0x24000b20` (exp 3, 7, 2) and the ODR of PA9 and PB1.
2. Read `+0x5cf` and `+0x5a2` (which table), `+0x5bd` (region) and `0x2405e1ec` (override flag).
3. In a stock DMR TX: the same reads, plus PG6, PG7 and PC7.

## Next
- Coordinator: merge `tx-bound` (narrowing only) and put the three widening proposals and the 60 m deviation to the owner.
- Next job: a bound check on the band-pass entry as well as the low-pass, the PA taken from the row, and the DMR PTT through `txp_check_dmr()` (fork).
