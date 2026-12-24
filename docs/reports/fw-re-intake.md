# fw-re-intake: a collaborating project's TX findings, checked against ours (15 Dec 2026)

Source: a TX hand-off written for us on 15 Dec 2026 by Aram (aramder), author of the PMR-171 teardown credited in README.md, shared privately, read the same day. Their unit, their V3.7.2 image; ours runs V3.7.2 (`docs/tx-power-plan.md:40`) (corrected 23 Dec 2026: the backup is V3.7.2). Labels are theirs: M measured, D disassembly, T teardown, I inference. Ours as file:line at 23936cf4; HWR `docs/hardware-reference.md`, HUR `docs/hardware-unknowns.md`.

| # | Their point (label) | Ours | Verdict |
|---|---|---|---|
| 1 | Their V3.7.2 addresses match our V3.7.2 column (D) | HWR:521,530 use 0x0806d1a0, 0x0806d174; 0x24000b20 the caches | agree for those three; the rest not checked here |
| 2 | SWD faults at key-up from RF on the debug link: 4 MHz lost 101 of 128 samples, 1 MHz none (M, VHF FM about 1 W, antenna) | tx-power-plan:12,18 SWD lost at key-up; :76 isolator and ferrites | new; untried at 20 W HF; `--swd-khz` added (28dd230c) |
| 3 | A failed read must not log as 0; halting PC sampling stopped key-ups (M) | ours: not checked in this job | not known for our rows |
| 4 | All three Mitsubishi parts (RD06HHF1, two RD15HVF1) on HF, from the photo's coordinates; drive order and pair wiring not known (T) | HWR:744-745, pa-study:29-31, HUR 49: the page's text, RD15HVF1 on V/UHF | disagree (their own correction of our source); would answer the 21 W; unchecked on ours. Since: settled by the photos we have (HUR 49, closed for HF 21 Dec 2026) |
| 5 | V/UHF board: HMC482ST89, two "KB 235", two "UFF 3E", unresolved (T) | HWR:746, HUR 64 | agree, still open |
| 6 | Stock keyed on 2 m FM: PA9 high, PB1 0 in 171 samples; PTT and PA9 in one sample (M) | HWR:521 PA9 on V/UHF (static); tx-power-plan:40 never keyed here | agree with ours; measured is new |
| 7 | Supply 0.49 A RX idle; FM 1 W 2.13-2.16 A, DMR 2.96-3.37 A at 9 V (M, read by hand) | none | new, their unit |
| 8 | Stock meter 29-30 of 34 on 147 MHz NFM; 4 on USB with silence (M, CAT) | tx-power-plan:56 row 9 | answers row 9 for their unit only |
| 9 | DAC1 DOR1/DOR2 and BK4819 0x36 not read keyed (their gap) | tx-power-plan:65 row 18 | agree, open |
| 10 | Exp 0 bit 3 is an RX/TX front-end relay: it clicks, and I/Q fell from 1200-2100 to about 13 rms cleared (M); cleared at an HF key-up, held in CW (M) | HWR:463 speaker amp (guess); HUR 17 key lighting (guess); stock-377-7:5 cleared keyed but CW, DIGI (static) | timing agree; role disagree; their squelch write conflicts with a relay too |
| 11 | Exp 0 bit 2 SDR/FM mode; bits 8-15 SDR RF switches (D, M) | HWR:462 not traced; :465 RX options (guess) | new; fits our guess |
| 12 | Exp 1 bits 2, 7, 3 select the three SN74CBT3251s, 7 at boot, never changed (M) | HWR:466 not traced; HUR 2: key-up doesn't touch them | new; consistent |
| 13 | Exp 2 bits 3/4 alternate about 94 times in a receive sweep: filter A/B (M) | HWR:468 VHF/UHF TX-side select, set keyed, cleared on unkey (static) | disagree on role; both may hold |
| 14 | Exp 2 bit 6 filter-bank enable in every mode; bit 5 never written (M) | HWR:469 bits 5, 6 with the PC13 power hold (static) | disagree, not known |
| 15 | Exp 3 HF/SDR preselector (D) | HWR:471-473 low-pass relays | agree in kind |
| 16 | Exp 4 bits 9-12 BK4819 band; 7 preamp, 8 attenuator, 15 antenna relay, 1 = TX (D) | HWR:474 band codes; 7, 8, 15 by setting A/B | band agree; 7, 8, 15 roles new |
| 17 | Exp 5 a diversity filter, exp 6 a tuner parallel bus (D) | HWR:475-476 source codes and latches; :427 20 tuner relays | disagree, both static |
| 18 | TUNE: the main MCU sends 0x21 to the tuner and waits 2 s; no SWR search in its image (D) | none found by search | new, not known |
| 19 | PB12 0, 1, 0 across a key-up (M); not shown to switch RF | HWR:523,530 high keyed, low unkeyed | levels agree; role not known |
| 20 | PB9 a software-PWM LED, six steps, low in TX (M) | HWR:523 low keyed; :774 ours a green LED | agree |
| 21 | CW tune field: RX 14,049,250, TX 64,000,750; TX I/Q at -750 Hz (M); so RX 750 Hz below the dial, TX above (I, dial not logged) | txc-cw-tone:22 model dial - 600 for CW-U | new; not known which |
| 22 | TX IF 49,950,000 Hz on their unit, from the tune field (M) | txif-import: from the store; ours not read here | new, their unit |
| 23 | `ts+0x131` 2 (USB I/Q): CAT key-up with no stream gives zeros and 0 on the meter; 0 (mic) gives a steady carrier (M) | stock-377-7:22 2 skips the gain call | agree on the map; behaviour new |
| 24 | CAT 0x07 PTT latches, a dead host left it keyed; RTS keys on the edge, so a held RTS hides the next key (M) | stock-firmware:204 0x07 keys and unkeys; RTS: none found | new; bound key-ups by the clock |
Radio rows on our unit (`docs/device-runs.md` rules):
1. Receive only: stock, `watch` of the exp caches over a receive sweep, HF to 70 cm, counting exp 2 bit 3/4 changes (#13, #14).
2. Receive only: ours, I/Q level and an ear for a click with exp 0 bit 3 set, then cleared (#10).
3. Receive only: stock `ts+0x131` and the exp 1 cache at boot and in receive (#12, #23).
4. Owner's key-up: a keyed `watch --swd-khz 1000` on the stock, HF at the lowest power, then 2 m (#2, #9).
5. Owner's key-up: CW at the lowest power, exp 0 bit 3 left set as the stock does, then cleared; carrier on a second receiver (#10, #21).
6. Owner's key-up: stock 2 m and 70 cm NFM at range 1 (#8, row 9).
Docs (29fb8eea): HWR teardown rows and expander table, HUR rows 17, 49, 63, 66 and new 73-76, pa-study §3 and §5, stock-firmware §2 (CW, `ts+0x131`, PTT).
Checks: `test_swd_khz_sets_adapter_speed` failed before 28dd230c (no such option); with nearby tests, 6 passed on 28dd230c. Full `test_run.py`: not run.
