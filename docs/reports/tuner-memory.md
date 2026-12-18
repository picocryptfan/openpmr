# tuner-memory: a tuner match for each part of a band, and how the storage is used (16 Dec 2026)

Brief `docs/briefs/tuner-memory.md`. Design and review, docs only: no build, no radio. G = `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c`, T = `firmware/tuner/tuner.c`, TH = `tuner.h`, H = the fork's `drivers/ui/ui_configuration.h`. Read, not merged: `tuner-stock-search` (#38, id 877), `pa-temp-limit` (878), `pwr-table` (#53, 880-963), `tuner-app`.

## 1. Today
- One match per band, 12 bands 160-4 m (T:23-26): side, 8 inductor bits, 8 capacitor bits and the SWR when stored (TH `tun_match_t`). Saved in ids 571-618, 4 per band, after the unkey, only the ids that changed (G `save_record`); loaded at start (G `Pmr171Tuner_LoadMatches`). The stock keeps its matches in RAM only (tuner-plan row 11).
- A band change, or the tuner switched on, recalls the band's match wherever the dial is on the band. The auto trigger fires once per band (T:573). The stored SWR is written (T:417) and saved; nothing else in `tuner.c` reads it.

## 2. Design
### Part size
- How far a match holds as the frequency moves is not known: it depends on the antenna and on the relay steps. The layout's relay values are a guess (T:17-18, the `tun_layout_t` comment) and not binary-weighted, so the step between their 256 sums is not known.
- So a match is recalled within a reach of ±0.5 % of the frequency it was stored at: a part 1 % wide. That is my default, not a derived figure; radio row 1 below sets it. Too wide costs a key-up at a higher SWR (the SWR trip and the auto trigger still act); too narrow costs extra tunes and room.
- The reach is a table keyed by the model id and band, as the receive filters are, so the TBR-119 and Q900 can differ.

| Band (m) | 160 | 80 | 60 | 40 | 30 | 20 | 17 | 15 | 12 | 10 | 6 | 4 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Reach, ±kHz | 10 | 19 | 27 | 36 | 51 | 71 | 91 | 106 | 125 | 144 | 260 | 354 |
| Parts to cover the band | 11 | 14 | 4 | 5 | 1 | 3 | 1 | 3 | 1 | 6 | 8 | 3 |
| Position unit, kHz | 0.25 | 0.5 | 0.25 | 0.5 | 0.25 | 0.5 | 0.25 | 0.5 | 0.25 | 2 | 4 | 2 |

Covering every band would take 60 parts. The memory is a pool, not a grid: only the parts you tune take room.

### Storage form
- 24 matches, 2 ids each, in the 48 ids 571-618 the band matches use now. Id A: bits 15-12 the band index + 1 (0 empty), 11-10 the side, 9-0 the position above the band's low edge in the band's unit (1023: "anywhere on the band", a carried-over match). Id B: inductor bits in 7-0, capacitor bits in 15-8.
- The SWR at the store is dropped (nothing reads it, § 1); the app keeps showing TUNER_STATE's SWR from the last key-up.
- One new id, a mark (`EEPROM_PMR171_TUNER_MEM`, 879 suggested): 1 once ids 571-618 hold the new form, as the power-steps and handset marks do (H:736, `dead-settings.md`).
- Writes: after a tune stores a match, never during TX, only the ids that changed (as G now): 2 slots a match. A recall writes nothing. RAM: 24 entries of 8 bytes replace 12 of 8 bytes, 96 bytes more.

### Recall, a miss and a store
1. On a band change, a dial move, or the tuner switched on, outside TX: the nearest stored match on the band within reach is switched in. The relays move only when the chosen match changes: while the dial stays in the current match's reach, nothing moves.
2. A miss (none within reach): the nearest match on the band is switched in anyway, as the band's match is today; a carried-over one counts. None on the band: bypassed, as today.
3. A tune after a miss (long TUNE or the auto trigger): first one reading with the switched-in match. Under the accept limit (with the stock search's 5 % margin, `tun_accept_x100` on #38): it is stored for this frequency, no search. Else the selected search: the stock's from its own start (its order is fixed), ours (long) from the neighbour's setting through `begin_at` (T:152).
4. Long TUNE on a match in reach and in use: a new tune, as now (tuner-plan row 3). The auto trigger fires once per part, not once per band (T:573 keys it by band now).
5. Storing: a match within reach of a stored one on the same band replaces it; else an empty slot; else, when full, one of the two closest matches on one band (in reaches) gives way. No age is kept, so a recall never writes. 24 slots over 12 bands always hold such a pair when full.

### Carrying today's matches over
- First start with the new form, mark absent: band b's match (ids 571+4b to 574+4b) becomes a carried-over entry in slot 2b (ids 571+4b, 572+4b, position 1023), slot 2b+1 empty; the mark goes last. A carried-over entry is the band's fallback (rule 2) until a tune on that band stores a part.
- A power cut half-way: an old record never has 1023 in its low 10 bits (its low byte is 0 or 1), so the next start sees which bands are done and goes on.
- Going back to an older build: its loader takes a record only when `(v0 >> 8) < 3` (G); the band field makes every new entry 0x10 or more there, so it sees no matches and tunes again. Its own saves write band records with 0 in bits 15-12, which the new form reads as empty.

### The app and the radio
- A link message pair: the list (band, kHz, side, inductor and capacitor bits, carried-over flag) and a clear of one or all, refused during TX and during a tune. The protocol id and frame are for the job. `tuner-app` adds no tune request and this adds none.
- On the radio: a "Clear tuner memory" row in the tuner's group. Whether the settings table takes an action row: not checked.

### Radio row (with you there, each key-up OK'd, ham bands only)
1. Reach, 80 m and 20 m: tune at one frequency, then 3 s key-ups at the lowest step at 0.25, 0.5, 1 and 2 % above and below with no tune, reading the SWR each time. Waits for the relay writes (`PMR171_TUNER_RELAYS`, tuner-relay-image).

## 3. Storage review
- **What an id costs** (`store-grow.md`; fork `uhsdr_flash.c`): settings live in sectors 10-11, 128 KB each, one active. A record is one 32-byte flash word for one 16-bit value: 2 of its 32 bytes carry data. A sector has 4096 slots; a transfer copies only ids that hold a value (`uhsdr_flash.c:1070-1074`) and erases the other sector. An id never written costs no flash and 2 bytes of RAM (`config_ramcache`, `MAX_VAR_ADDR` = FIRST_UNUSED - 1, H:756); a written id costs a slot per write and per transfer. With all 1023 ids written, about 3070 writes fit between erases. The limits are the id count (`NB_OF_VAR` 0x3ff, `misc/config_storage.h:20`) and erases, not bytes.
- **Ids:** with #38, pa-temp-limit and #53, FIRST_UNUSED is 964: 964-1022 free (59). Gaps no `#define` names (a script over #53's H; bare numbers in code not searched): 500-504, 508-512, 533-539, 637-647 and 879, 29 ids. 88 free in all. Dead: 553 (`MODE_KEYS`, "reserved, never reused"): keep it so, since an older store may hold a value there. Defined twice with the same value: 164 and 165 (UHSDR's notch ids); whether in exclusive `#if` branches: not checked. UHSDR's own ids under 432 the PMR-171 doesn't use: not counted here; freeing them frees numbers, not bytes.
- **Sectors** (`docs/flash-design.md` § 1): 0 bootloader, 1-7 code, 8-9 tables, 10-11 settings, 12-13 channels, 14-15 the stock's user store, only read. No free sector; never 0, 14, 15 or the serial EEPROM (unreachable on the PMR-171: store-grow). flash-design option A (one combined store, CHS2, in 12-13) is planned, not built (no `CHS2` in `firmware/` or the fork's pmr171 drivers); its base packs the settings as 1023 u16 values.
- **Channel store:** STATUS Queue's "extension refused after 55" is fixed by `chan-capacity` (merged; 663a32d4, fork 34fb1a50): layout 3 keeps power, level and DCS inline, so 1000 channels each with one fit. Left: an extension of 5 bytes or more still takes a word from the 40-word reserve. 1000 channels use 4001 of 4096 words: no room for the tuner memory.
- **NOR flash:** not usable now. The stock's run-time read never reaches the chip (`nor-flash.md`); `nor-flash.md` records no ID read back from our read-only probe (its probes found the bus busy, line 39), so whether a chip answers, and its size, are not known. There is no write path, and adding one needs your OK.

| # | Saving | Freed | Risk |
|---|---|---|---|
| 1 | Use the 29 gap ids before new ones at 964 | 29 ids | low, once code is searched for the bare numbers |
| 2 | Tuner memory in the band matches' 48 ids, SWR dropped | 24 matches for 1 id (3 ids a match would need 72) | low-medium: the carry-over, host-tested |
| 3 | `NB_OF_VAR` past 1023, as store-grow did from 511 | ids; fewer writes between erases once all are written, a longer transfer | medium: an older build drops ids above its limit |
| 4 | CHS2 (flash-design A) | 32 bytes a setting down to 2 in its base; sectors 10-11 for the image | high: a migration; planned already |
| 5 | NOR | up to 16 MB addressable (3-byte addresses) | high: no chip seen, no write path |

- **Needs:** the tuner memory takes its 48 ids and one mark, no sector and no NOR. `pwr-table` has its 84 ids (#53); a full save writes at most 84 slots, under 3 % of the writes between erases. Neither needs a saving above.

## Questions for the owner
1. Save a tuner match for each part of a band, 24 in all, in the room today's 12 band matches use, keeping today's matches as each band's fallback until you tune there? Yes: a job builds it with host tests. If nothing is said: one match per band stays.
2. Drop the SWR saved with each match (nothing reads it), so 24 fit instead of 16? Yes. If nothing is said: 16 matches, 3 ids each.
3. When you tune away from a saved match, try that match first and keep it if the SWR is under your accept limit, skipping the search? Yes. If nothing is said: every tune runs the full search, as now.
4. The app lists the saved matches and clears one or all, and the radio gets a "Clear tuner memory" row? Yes. If nothing is said: the app only shows them.
5. Use the 29 free ids in gaps (500-504, 508-512, 533-539, 637-647, 879) before new ids at 964 and up? Yes. If nothing is said: new ids go on from 964.
6. Add radio row 1 (how far a match holds, 80 m and 20 m, key-ups at the lowest step with you there) to the testing list, for once the relays are allowed? Yes. If nothing is said: ±0.5 % stays untested.

## Commits and checks
- 9ab55189 this report (docs only, no build or test run, as the brief says). `origin/master` at 07:10 UTC: 0 commits ahead of this branch, nothing to merge.

## Docs made out of date
- STATUS.md Queue, the channel store capacity line: fixed by `chan-capacity`. `docs/reports/tuner-plan.md` row 11 and `docs/settings-app.md`'s tuner rows, once the memory is built.

## Next
- Your answers, then a `tuner-memory-build` job (Opus high): core pool and rules in `firmware/tuner/`, the carry-over and mark in G, host tests for the carry-over, a cut half-way and the downgrade.
