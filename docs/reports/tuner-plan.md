# tuner-plan: the tuner against the stock, and the jobs to finish it (16 Dec 2026)

Brief `docs/briefs/tuner-plan.md`. Docs only, no radio, no build. Sources: `docs/stock-firmware.md` (SF), `docs/findings.md` (FI), the reports named, and the code where a claim needed it. G = `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c`, T = `firmware/tuner/tuner.c`, TH = `tuner.h`. Brief vs repository: there are no `tuner-4.md`, `tuner-switch-4.md`, `tuner-start-2.md` or `tuner-glue-2.md`; each series rewrote one file (`tuner.md`, `tuner-switch.md` parts 1-4, `tuner-start.md` parts 1-2), which I read. `tune-limits` and `tune-line` are the dial's range and the spectrum's line, not the antenna tuner.

**Ours today, in one line:** the relay writes are held off (G:63-72, `PMR171_TUNER_RELAYS` not defined), so after start-up our firmware moves no tuner relay: long TUNE says "Tune held off: relays untested", short TUNE and recalls change only the state and the T (tuner-switch part 2). Everything below marked "same" is built and host-tested, not run on the radio.

## 1. Parity table

| # | Behaviour or setting | Stock (evidence) | Ours (evidence) | Verdict |
|---|---|---|---|---|
| 1 | On/off | short TUNE toggles a flag; on recalls the band's match outside TX, off bypasses (SF:18, SF:51 medium) | the same through `tun_key`, row 566, off by default (G:221-236; tuner-switch item 1) | same; whether the stock saves its flag: not known |
| 2 | Screen icon | T green when matched (state 1), grey otherwise (SF:51; setup-trace-5, reader `0x08050d00`) | four: off dim grey, on white, matched green, failed grey, kept until a new tune, recall or band change (tuner-switch item 2) | different, as the owner asked on 8 Dec (an on/off icon) |
| 3 | Long TUNE | recalls the band's stored match, else bypasses and tunes (SF:51; setup-trace-5 `0x0805d29c`) | the same, plus a new tune when the match is already in use; held off today (tuner-switch item 3; G:224-225) | different (re-tune is ours); missing on the radio until the hold is lifted |
| 4 | Auto tune | none: no tune starts on its own on a high SWR (SF:51, medium) | row 567, off by default; on, a TX over its SWR starts a tune (G:366-369, T:568-571) | same by default; the row is ours only |
| 5 | VSWR-TUNER (accept limit) | 1.5-8.0 by 0.1, default 3.0 (SF:116); matched at up to 1.05 x the limit (setup-trace-5, medium) | row 568, same range and default; matched at up to the limit itself (T:408) | different: no 5 % margin |
| 6 | The search | each of the 8 inductors alone, keep the lowest; then capacitors from the largest down, kept while they lower the SWR; stops at the first reading under the limit, about 44 readings (SF:51, medium) | coarse grid over 3 configurations, line, ridge and polish searches, stops at 1.20 (TH:43), keeps the best within the limit (T:404-411) | different |
| 7 | Tune carrier | sets CW, saves mode and level, steps FULL down once; HF drive = the band's full drive by the code (swr-power, unmerged branch; SF:51) | the current mode, not CW; forced to the lowest step, overriding row 313 tune power (G:294) | different: ours lower; SSB offset not known (swr-sweep Next) |
| 8 | Tune length | no timer of its own; ends by its search; the scan's unkey waits 200 ms-1 s (SF:51, medium-low) | 20 s (2-40, row 569), 160 readings (20-1000, row 570), the glue's own 3 s backstop (TH:48-53; G:20-22) | different; rows 569-570 ours only |
| 9 | Each reading | 30 ms after the relays move, 20 forward and reflected samples averaged (SF:51, high) | 30 ms settle (TH:54), then the meter results in the dwell averaged (T:497-505) | settle same; averaging differs |
| 10 | Relay set per band | 20 relay bits and a stored flag per band index (`0x24036734`, setup-trace-5) | per band of 12 (160-4 m): configuration, 8 inductor and 8 capacitor bits, SWR (G:458-476, TH:38) | same content; bands keyed differently |
| 11 | Memory of a match | RAM only, lost at power-off (SF:51, medium) | saved in ids 571-618 after the unkey, never during TX (G:458-497) | different (ours keeps them) |
| 12 | Bypass | state 0, relays reset by `0x0805d260`, the first configuration (setup-trace-5; HWR 410-428) | `go_bypass`, the first configuration (T:390-401) | same |
| 13 | Start-up | row 45's sequence at every start, no tuner-off check (tuner-start part 2) | the same sequence, every start (`expander_start_ms`; tuner-start) | same |
| 14 | Band change | not read | recalls the new band's match when on (G:339-349) | not known |
| 15 | SWR trip during a tune | skipped: the scan's keyed flag (SF:51, high for the code) | held while tuning (T:689-692, txprotect glue:141); TOT and other trips still end it (G:18-20) | same, plus TOT |
| 16 | A tune that fails | keeps the best set or bypasses, and writes the band's trim as limit / SWR, so the meter shows the limit (SF:51, medium-low) | bypassed, grey T, no trim written (TH:99-101) | different: ours shows the real SWR |
| 17 | SWR trim gate (`ts+0x143`) | trim, downward only, in TX with the tuner matched; the trip and the meter both see it (setup-trace-5; FI:60) | the meter trimmed only when matched and keyed (T:563-566, meters glue:99-104); the trip untrimmed | meter same; trip different (ours never lowered) |
| 18 | A match's trim | a match under the limit writes a trim of 1.0 (SF:51, medium-low) | no trim written | different; what the stock's write reaches (RAM or a stored id): not known |
| 19 | Remote control | not traced | TUNER_STATE 0xA8 read, rows 566-570 by the settings messages (`docs/protocol.md`:106; `web/settings.js`:46-47); a tuner panel in the apps: not checked | not known |
| 20 | The SWR trip itself | 25 results over VSWR-THRESHOLD, about 1.5 s, PA off, stays keyed (SF:115, FI:51) | lowest 2 as the owner asked, about 1.25 s, PA off (FI:56, FI:61) | TX side: the `tx-plan` job |

## 2. The owner's testing list (radio rows)
Each key-up told to the owner first, with their OK and them there; the lowest power step unless a row says otherwise; 40 m first, into the antenna through the ATU; ham bands only. Rows 1-2 need no key-up.
1. Stock backup, no key-up: SWD reads of the exp 5 and 6 caches and `ts+0x143` after start-up and after short TUNE on and off (hardware-unknowns rows 3, 45).
2. Our relay test image (job 3), no key-up: start-up, short TUNE on and off; SWD reads of exp 5 and 6 against the expected bytes; the owner listens for relay clicks.
3. Already in Waiting on me (15 Dec 06:45 UTC item 6, carried from 10 Dec): one keyed read at the lowest power, USB by CAT and CW by mic (the tuner latch timing and the PTT source bits).
4. Stock, 40 m: one long TUNE with SWD reads of exp 5/6 and `ts+0x143` during and after; the owner's meter watts, its length, the clicks, the T. Needs its own OK: the stock tunes at the band's full drive by the code, not the lowest step (swr-power). Settles row 76, row 77 below and table rows 6-8.
5. Ours, 40 m, after row 2 passes: long TUNE at the lowest step; our SWR, the owner's meter, the clicks, the time, the T, the end text.
6. Ours, 40 m: band change away and back, short TUNE off and on: the match comes back with no carrier; then a 3 s key-up at the lowest step shows about the stored SWR.
7. Ours: power off and on, then row 6's key-up again (saved matches).
8. Ours: rows 5-6 on 20 m, then 80 m.
9. Stock, SWD reads that settle table rows 14, 17 and 18 (added 17 Dec 2026, tuner-rows-swd; `ts` = `0x2405d3a0`, config struct `0x24017014`; every address from `setup-trace-4`, `setup-trace-5`, `tuner-stock-read` and `hardware-unknowns` row 45, read in code, none new). All reads are `mdw`/`mdb` on the stock backup's firmware, no halt. Keys: none in (a) and (b), both read during or after row 4's key-up. (c) is its own row (the next row after this one), with its own key-up and its own OK.
   - (a) Row 14, band change. Read the band index (byte `ts+0xab` = `0x2405d44b`), the state (byte `ts+0x143` = `0x2405d4e3`) and the band's match word (`0x24036734` + 4 x index; a u32 per band, bit 20 = stored, bits 0-19 the relays) once on 40 m after a long TUNE stored a match (row 4), then once after each of (20 m must have no stored match: read its word first, bit 20 clear. After row 4 the state is already 1, so with a match on 20 m too, state 1 could not tell a recall from no recall; the alternative, adding the relay positions to each read, needs an address for the live relays that is not given here): the band key to 20 m, the band key back to 40 m, no TUNE press. Then press short TUNE and read again. Meaning: if the state and the 40 m word are unchanged by the band keys, the stock does not recall on a band change (the static reading, `tuner-stock-read` (2), high for direct calls); the first read after the short TUNE shows the recall (state 1 with the word's bit 20 set). If state becomes 1 at the band key with no TUNE press, the stock does recall on a change and table row 14 flips to "same as ours". Stride 4 for the words is taken from the reports' "words"; the first read shows it (two bands with different relays). Not known: the index's value for each band key (the region setting decides it, `setup-trace-4` §1), so read `+0x5bd` (`0x2405d95d`) in the same call.
   - (b) Row 18, a match's trim. Read the trim halfword for the band, `0x24017014 + 0x0c + 2 x index` = `0x24017020 + 2 x index` (stock x 100), before the long TUNE of row 4, and again after it, for 40 m and one band that was not tuned. Meaning: after a match under the limit the static reading says 100 (`0x0805d69a`); after a failed tune, VSWR-TUNER x 100 / SWR (`0x0805d764`, `0x0805d790`, `0x0805d7c8`). A word that stays at its old value means those writes reach somewhere else, or the exit `0x0805d7d6` (not read) is the one taken. Also read the float `0x24036730` and its copy `0x2403672c` once after the tune (what they are: not known). Whether the trims are in the saved settings: not known; the same halfword read after a power-off and on would show it (a changed value is not saved, an unchanged one is saved or never changed).
10. Stock, SWD reads for table row 17, the trim gate (added 17 Dec 2026, tuner-rows-swd; its own row and its own OK: it keys the radio on its own, after a failed tune). The trim halfword is the one in row 9 (b), `0x24017020 + 2 x index`; the TX flag is `ts+0xaf` = `0x2405d44f`, the state `ts+0x143` = `0x2405d4e3`.
   - How the trim gets under 100: a match under the limit writes a trim of 100 (`0x0805d69a`), so a trim under 100 needs a failed tune first: a long TUNE into a load whose SWR is above VSWR-TUNER, which writes VSWR-TUNER x 100 / SWR (`0x0805d764`, `0x0805d790`, `0x0805d7c8`). Read the halfword after it, to confirm it is under 100. In a tune the state is 2, so "state 1 and TX 1" needs a normal key-up afterward: read the state first (what the state is after a failed tune: not known), then a normal short key-up at the lowest step with the owner at the radio, reading `ts+0x143`, the TX flag and the trim at the start, mid-carrier and after the unkey, with the owner's meter watts.
   - Meaning: state 1 and TX 1 with the trim under 100: the stock's meter (and the SWR the trip sees) should read the real SWR x trim / 100; state 0 or 2 with the same trim: untrimmed. The direct read is the trimmed SWR in the meter struct: `swrm` is at `0x24016fc0` with the SWR at +0x20 (`docs/reports/adc-meters.md`), so `0x24016fe0`, read at the same three moments. The trip being untrimmed in the stock (table row 17) needs a trip, which no row here causes: not settled by a read.

## 3. Jobs agents can run now without the radio, best first
1. `tuner-stock-read` (Opus high, about 30 calls, docs only): the stock's tune step (`0x0805d7f0`, `0x0805d81e`) against the collaborator's command 0x21 (row 76); readers of the per-band matches on a band change; whether the on/off flag is saved; where a failed tune's trim goes. Files: `docs/stock-firmware.md` tuner bullet, `docs/hardware-unknowns.md`.
2. `tuner-relay-image` (Opus high, about 30 calls): a separate build target with `PMR171_TUNER_RELAYS` on and the tune still refused, a `tools/run.py` row that reads exp 5 and 6 and the tuner state, and the expected bytes for row 2. Files: fork CFLAGS, `docs/device-runs.md`, `tools/`. No flash write beyond what the stock backup undoes.
3. `tuner-stock-search` (Opus high, about 40 calls), if the owner says so (question 1): the stock's search and its 5 % margin as the default in `firmware/tuner/`, ours as a choice; `test_tuner` cases from SF:51's rule.
4. `tuner-cw-carrier` (Opus high, about 25 calls): the tune keys in CW and puts the mode back after, as the stock (table row 7); `firmware/tuner`, G, `test_tuner`.
5. `tuner-app` (Opus high, about 35 calls): the apps' tuner panel from 0xA8: the T, on/off, tune, VSWR-TUNER, the end reason; `web/`, `app/`; with a check that the protocol has a tune request.
6. `tuner-hidden` (Sonnet, about 10 calls): rows 567, 569, 570 into `development/hidden-settings.md`, or hidden, by the owner's answer to question 4.
7. `tuner-sim-check` (Sonnet, about 10 calls): the panelsim T scenes on master; tuner-switch part 4 never saw tunfail's grey T pass.

## 4. Hardware unknowns to add (`docs/hardware-unknowns.md` rows 77-82, added in this PR)
77. Where the SWR coupler sits against the tuner (radio side or antenna side).
78. The relay part: operate time, contact rating while switching under RF (hot switching).
79. The coil driver parts between expanders 5/6 and the relays (decides enable or edge, row 3).
80. Whether the tuner is in the receive path.
81. Exp 5 bit 10: the group 1/2 strobe and the DMR-on write of row 59 on the same bit.
82. The TBR-119 and Q900 tuners: relay count, code table and values (ours keys the layout by model, the code table is shared; tuner-start part 2).

## Questions for the owner (recommendation; if nothing is said)
1. The search: the stock's (short, stops at the first reading under VSWR-TUNER) or ours (longer, aims at 1.20)? Recommendation: the stock's as the default, by your rule. If nothing is said, ours stays and job 3 waits.
2. Matches kept across power-off (ours) or lost (stock)? Recommendation: keep them. If nothing is said, they stay kept.
3. Tune power: the stock's full drive or our lowest step? Recommendation: the lowest until the TX meter reads right (`tx-plan`). If nothing is said, the lowest.
4. Rows 567, 569, 570 (auto, time, readings) have no stock row: keep or hide? Recommendation: hide auto, keep time. If nothing is said, they stay.
   - Changed 16 Dec 2026 about 04:45 UTC: @picocryptfan, "Yes auto tune setting to trigger tuner for swr of 2-3-4 etc.": row 567 (Auto tune at SWR) stays in Settings; `tuner-hidden` (#31) closed unmerged.
5. A failed tune's trim that makes the meter show the limit: copy it? Recommendation: no. If nothing is said, not copied.
6. Rows 4-8: the external ATU (its meter, hardware-unknowns row 49) left in as set, or bypassed? Left matched, the radio's tuner has little to find. Recommendation: left in until row 5 passes. If nothing is said, left in.

## Commits and checks
- Brief 36f2769c, report 9b527db7, hardware-unknowns rows 8b799ddc; master merged in (already level, no conflicts); draft PR #16. No code changed, so no build or host test was run. 31 of 70 calls.

## Next
- The owner's answers to the questions above, then jobs 1 and 2; radio rows 1-2 once job 2's image exists.
