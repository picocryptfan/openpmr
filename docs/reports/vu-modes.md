# vu-modes: sideband and CW on 2 m behind the experimental V/UHF switch

30 Dec 2026, branch `vu-modes`, cut from `vu-try` at 052b73243. No radio, no probe, no firmware build. Nothing in this branch turns the switch on: the setting is `vu-try`'s job, so both bands stay shut until the two are joined.

## 1. What is built
- **The image's sum is 11** (`PMR171_VU_OPEN`): the first half's narrow FM, and bit 2. Bit 2 is now LSB and USB from the microphone, and CW, on 2 m, by the IF path. TUNE keys in all three.
- **CW has no bit of its own.** It is one tone, as the stray signals were read, and it stands on the same numbers.
- **With the switch off** these modes say 87, "TX off: Settings, V/UHF transmit". Sideband from the computer, the voice keyer or the radio's own tones says 80 once it is on. AM and data say 70, or 76 with the switch off.
- **CW on 70 cm** was refused at every sum (70) until 31 Dec 2026: it opens with sideband there now.

## 2. The numbers
- **On trust, not read** (`VU_TRUST`): `VU2M_REV_LINE`, reflected's 51 counts a watt, taken as forward's (row 14), with the least for a steady carrier worked out from it, 1.36 W; and `VU2M_SB_WEAK_DBM`, the stray signal at 0.32 W.
- **The brief had three more as not read. The bench has them:** 3 W at the band's ends (row 44, +3.4 and +1.1 dBm), two tones (row 43, and row G at 144.200).
- **Allowed over the stock's +4.8 dBm** (`VU2M_SB_OVER_DB`, 1.8 dB): 144.010 at 1.33 W, +6.6; and two tones at 144.200, +6.3. **The second is my choice:** the owner's yes was about the bottom of the band, and 144.200 is there, but the figure came with row G. A figure 0.1 dB worse stops the build, and so does any other stray signal over the stock's.
- A stray signal on trust stops the build once somebody types a figure in and leaves the word.

## 3. CW: how a dot is judged
- **The first drive** is the held modes' (`txc_vuf_first`, `held` 1): from the last steady carrier or the bench's curve, never over the factor where a radio 3 dB stronger stays under 6 W. On the radio read it is 2.0 W. **Nothing raises it during a key-up.** A reading can only lower it.
- **Which reads count** (`meters_cw_read`): only those with the key down since the read before, so a result of five reads adds up over as many dots as it needs. Before, a result with a gap in it read too few watts and could lose the reflected power.
- **In the gaps** the protection gets a result that says nothing, so its watchdog runs on and no count is cleared. A carrier that is out in a gap for two reads is judged all the same.
- **Forward reads high for 250 ms after a start,** longer than a dot. So the SWR trip takes 1.5 off forward in that time (`meters_vu_young_swr`), and the drive rule takes the same off. Since 1 Jan 2027 the watt stops take the same off in every dot after the first settle time (`meters_vu_young_x`): without it CW at the top step on a full pack, 21 W, reads 32 and ends.
- **The price:** if forward doesn't read high on a dot, the trip comes early in CW. With the trip at 3 it can come from a true SWR of 2.4, with the trip at 2 from 1.75.
- **Read on a bench on 1 Jan 2027** ([the readings](vu-rows-1jan.md)): forward reads high only at the start of a key-up; later dots read low, 0.71 to 0.90 of a held key's. The firmware takes 1.5 off every dot, so in later dots the stops act at very roughly 50 W on 2 m and 30 W on 70 cm in place of 25 and 14, and a limit the user sets at about twice its watts. Worked out, not read at that power. To mend before a release that isn't a test build.

## 4. A made-up radio and antenna (`test_vu_modes`; worked out, not measured)
Trip at 3, 146.520 MHz, 20 words a minute. The time is from key-down to the end. First figure: forward true. Second: 1.5 times high for 250 ms after each start.

| | most watts | dots, SWR 3.2 | dots, SWR 10 | dashes, SWR 3.2 | voice, SWR 3.2 | voice, SWR 10 |
|---|---|---|---|---|---|---|
| the radio read | 2.0 | 2.2, 3.0 s | 0.7, 0.7 s | 0.8, 1.5 s | 1.9, 2.3 s | 0.2, 0.35 s |
| 3 dB hotter | 4.1 | 2.3, 1.1 s | 0.7, 1.1 s | 0.8, 0.8 s | 1.1, 1.35 s | 0.2, 0.35 s |
| 6 dB hotter | 8.1 | 1.1, 1.1 s | 1.1, 1.1 s | 0.8, 0.8 s | 1.0, 1.25 s | 0.2, 0.35 s |
| 3 dB colder | 1.0 | 2.3, 3.0 s | 0.7, 0.7 s | 0.8, 1.5 s | **goes on** | 0.55, 0.55 s |
| 6 dB colder | 0.5 | 2.3, 3.0 s | 0.7, 0.7 s | 0.8, 1.5 s | **goes on** | **goes on** |

- SWR 2 with the trip at 3 goes on, as it should. With the trip at 2, SWR 2.2 ends a run of dots.
- **A 6 dB hotter radio sends 8 W dots until the 6 W stop ends it,** at about 1 s, into a good antenna too. So does a 3 dB hotter one (4.1 W) if forward reads high on dots. The screen then says "too little power here" (79), as the drive rule cuts the drive to 0 first: the words are wrong for it, and they were so before this branch.
- **In voice nothing ends it:** 7.9 W peaks go on, since the stop reads averages. It is the first review's B4, still open.
- **A colder radio in voice** sends 0.5 to 1 W, too little for the detector to show a bad antenna.
- 48 words a minute is judged like 20. At 100, SWR 10 ends at 4.8 s and SWR 3.2 goes on.
- **A dot that is a key-up of its own** (a pause longer than the break-in time) mostly gives no whole result, so nothing judges it. HF has the same gap.

## 5. 70 cm sideband and CW, what they still take
**In since 31 Dec 2026** ([vu-open.md](vu-open.md)): the stock's figure is read, 1 below; 2 and 3 are on trust by name in `vu_open.h`.
1. The stock's own sideband stray signals there (row C). Ours are +8.4 to +12.7 dBm.
2. Reflected's counts a watt by the IF path (row 39), and the least watts from it.
3. More of the drive curve and the settle time (rows 36, 37, 40 and 41). Two tones are read (row G: third order 26.6 and 28.3 dB, strays to +8.4 dBm).
4. Then bit 4 as it stands. For CW, `TXP_MODE_CW` in `TXSW_VU_70_OPEN`, as on 2 m.

## 6. Tests
- On 0d6374c90, each run by itself, all passed: `test_vu_modes`; `test_vu_open` and `test_vu_ways` at sums 0 to 11, 15 and the file's own, each with the switch on and off as the test has it.
- On the same commit, 31 more programs passed, among them `test_txcarrier`, `test_txc_glue`, `test_txprotect`, `test_meters_glue`, `test_txrxswitch` with `_open`, `test_unknown_board`, `test_spur`, `test_vu2m`, `test_vu70` and `test_ambench`.
- `test_vu_waits` passed (19 numbers, 19 stray signals, 38 wrong numbers) before 48ec9d12a was committed; no file it reads has changed since.
- **Broken copies:** 13 of 13 caught, each in a copy of its own and to a file name of its own: eight on the CW reads and the trip, five on the modes and the refusals.
- **Changed because bit 2 changes the image's answers:** the words in `test_txrefuse`, `test_txpolicy` and `test_tuneoff`; the reason in `test_spur`; `test_vu_open`, `test_vu_ways`, `test_vu_waits` and `test_meters`. `test_meters_glue` held 2 m as not measured.
- **ARM syntax** on 48ec9d12a, plain and `dev`: 59 files each, 0 errors. No firmware source has changed since. `newstatics.py`: every new static has its line.
- **Not run:** the full suite, panelsim, a firmware build.
- **No test holds** the glue's own CW lines (`Pmr171Meters_UpdatePowerAndVSWR`, `Pmr171TxCarrier_CwYoung`): the test programs build them, but `test_vu_modes` has its own copy of that order.

## 7. For vu-try's words (not edited here)
- Warning page: "2 m: FM, LSB, USB and CW. 70 cm: narrow FM only."
- Manual, V/UHF: sideband only from the microphone; about 2 W; CW may stop at a lower SWR than voice does.
- 76's text no longer names 2 m, and AM on 2 m with the switch off still says 76.

## Next
1. A test of the glue's own CW lines in `test_meters_glue`: `cw_gap` is there already; its `CwSignal` and `CwYoung` stand-ins need a value each.
2. Join with `vu-try`, then panelsim, the build queue (`fw`) and a transmit review.
3. Done on a bench, 1 Jan 2027 ([the readings](vu-rows-1jan.md)). Left: a new word after a pause, and whether the reflected reading dips in dots too.
