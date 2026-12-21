# pa-study: the stock's PA bias and drive by band, and the PA's limits (8 Dec 2026)
Brief `docs/briefs/pa-study.md`. Static only: the SWD dump's app through `tools/stock-ana.sh` (listing outside the repository, deleted), the fork at `ef91c982`, the manual (local, not quoted), the aramd.net teardown (another unit). No device, no build, no code. `ts` = `0x2405d3a0`. No value from this unit. Brief against the file: row 25 of `docs/hardware-unknowns.md` is the Bluetooth module, not a PA row; only row 8 was used.

## 1. The stock's logic, per band
- New here, the stock's own labels. Menu descriptors (16 bytes: parent, kind, number, id, label; label pointers at `0x080e522c`, `0x080e525c`, `0x080e526c`): 132 "CW PA Bias (If >0 )", 133 "PA Bias", 134 "PRE PA Bias". The menu switch `0x08040280` (cases 0-253) sends 133 to `0x08042780`: edits `ts+0x22` (`0x2405d3c2`) 0-70, marks it under 20, re-runs the channel 1 routine `0x08045590` on a change. 134 goes to `0x080427e4`: edits `ts+0x23` (`0x2405d3c3`) 0-50, marks it under 20, re-runs the HF channel 2 routine `0x08045f54`. Both are editable only keyed or tuning (`ts+0xaf` = 1 or `ts+0x5a`), as UHSDR's PA bias item (fork `ui_menu.c:2277`, max 115, mark under 20). High for the code; that the descriptor number is the case number: medium (UHSDR's design, and case 133 matches UHSDR's PA bias item).
- So HF DAC1 channel 2 (PA5) follows the byte the stock names "PRE PA Bias". The name is the stock's; whether PA5 reaches a gate is not known.
- "PA Bias" `ts+0x22`: the decoded channel 1 rule reads no `ts+0x22` (no `ldrb #0x22` in `0x08045000`-`0x08047800`; `0x08045590` reads `ts+0x27` only). Its reader and its loader: not traced. UHSDR loads its PA bias from id 7.

| Input | Where, from | Range |
|---|---|---|
| `ts+0x23` PRE PA Bias | start-up `0x08054912`-`0x08054926`: `ts+0x25` (id 479) on range 0, `ts+0x24` (id 478) on range 1; serial EEPROM; menu 134 | 0-50 / 0-30 |
| T[i] | range 0 `ts+0x16d+i` = ids 131, 115-130, UHSDR's "Full" power adjust (fork `ui_configuration.h:289-305`); range 1 `ts+0x17f+i` = ids 113, 97-112, UHSDR's "5W" (`:270-286`); the image holds "<band> Full PWR Adjust" and "5W PWR Adjust" labels (`0x080d45a8`-`0x080d4890`); serial EEPROM | 0-220 |
| L[i] TX level | `0x24017014+0x2b9+i`, ids 547-562, serial EEPROM (setup-trace) | 0-100, default 70 |
| `ts+0x27` | id 59, serial EEPROM | 33-38, default 35 |
| Range `ts+0x128` | id 12; picks S0 (0-20) or S1 (0-10) and the table: range 0 the Full table, range 1 the 5W table (tx-hfpower, ids above) | 0-1 |
| g | float `0x24017014+0x30`, 100 at every key-up (tx-cal) | constant |
| +25 | both bytes of `0x2405e1ec`; byte 1 only ever 0 (tx-cal): never | none |
| f, HF I/Q | `ts+0x44` = min(f, 0.55) (`0x08045978`); f from table B (EEPROM 0x1000) or a u16 row, by variant A (tx-hfpower) | 0-0.55 |

- The rules (tx-power, HWR § TX DAC values): HF ch2 = cap 250 of (2 x `ts+0x23` + 5) x T[i]/100 x g/100 (+25), doubled on index 0-3, 200 at most on index 4 and up with range 1. HF ch1 = min(2 x L[i], 250). VHF/UHF ch1 = 4 x (`ts+0x27` (less 4 on index 12) + (int8)(T[i] - 100)), 0 to 250. VHF/UHF ch2 = 2 x L[i], 200 with range 1, cap 250.
- Index 0-3 are 160, 80, 60 and 40 m (stock band order, cat-trace; edges in `eepromcal.c` `stock_plans`): below 10.1 MHz channel 2 gets twice the value. The code gives no reason.
- HF watts are set by f, not by the DACs: the keyed HF reads at two power settings moved neither channel (tx-power).

## 2. Why it differs by band and by radio
- Code: per radio, every input but g and the +25 comes from that radio's serial EEPROM, so each radio has its own DAC values. Per band: T[i] per band and range, L[i] per band, the doubling below 10.1 MHz, the less-4 on index 12, and B per band and step for f. The image holds no reason for any of them.
- Datasheets (fetched by the coordinator after this job, to scratch only, not committed; figures in our words): RD06HHF1 (Mitsubishi, Jul 2018, https://www.rigpix.com/components/rd06hhf1.pdf p.1-2) and RD15HVF1 (Oct 2011, rfparts.com copy, p.1-2). Gate threshold spread, 1 mA at 12 V drain: RD06HHF1 1.9 to 4.9 V; RD15HVF1 1.5 to 2.5 V. A gate voltage that gives the datasheets' 0.5 A standing current on one part can give much less or more on another, so a per-radio bias value is what the datasheets lead to expect (the datasheets' reason, not the stock's stated intent). Gain against frequency: not read (graphs only). HMC482ST89: not fetched.

## 3. The PA's limits
- Parts (teardown page, another unit, as its author corrected it on 15 Dec 2026, which agrees with the 16 Dec reading below): one RD06HHF1 on the bottom board (the page calls it the "HF PA driver stage", "30 MHz / 6 W"), two RD15HVF1 (the page's "HF PA output pair", "15 W each", a push-pull stage around the output transformer), an HMC482ST89 ahead of each chain, and two transistors marked "KB 235" and "UFF 3E" not identified. Its own diagram shows one HMC482ST89 on the main board before the ~13-filter TX bank (FM3418 switches), so that bank is before the PA. These are the HF PA parts as known from the photos we have (the owner, 21 Dec 2026: no more PA photos).
- 21 W from one 6 W-labelled part doesn't add up, and on the collaborator's unit it need not: the RD06HHF1 is the driver and a push-pull RD15HVF1 pair the final (16 Dec reading below). Still open: the forward power read by the radio and the ATU at one key-up.
- Teardown against the 21 W (9 Dec 2026; the page's text as read then, which its author corrected on 15 Dec 2026; `docs/hardware-reference.md` "Third-party teardown"): as the page now reads, one RD06HHF1 on HF (the page writes "30 MHz / 6 W") driving two RD15HVF1 as a push-pull pair, each chain behind an HMC482ST89 (its text says one per chain, its diagram one on the main board: they differ). The stock gave 21 W at full on 40 m (the owner's meter, 8 Dec; `tx-selftest-9dec.md` item 3), and our default HF watt limit is 21 W (`docs/settings-app.md`, store 673). The photos we have show the HF final as that pair (the 16 Dec reading below); whether 21 W lies within what that final and its supply give needs the forward power at one key-up: not known.
- A collaborator's later reading (15 Dec 2026, teardown, their unit; `docs/reports/fw-re-intake.md` #4): mapping the labelled photo by its coordinates puts the RD06HHF1 and both RD15HVF1 in the HF section; the page's text had the RD15HVF1s on the VHF/UHF board by mistake. So the HF chain is an HMC482ST89, an RD06HHF1 and two RD15HVF1, and 21 W needs no 6 W part past its rating.
- The same collaborator's microscope photos of their unit (16 Dec 2026, about 15:42-15:49 UTC; the photos stay with them): the HF PA is a push-pull pair of RD15HVF1 driven by one RD06HHF1. That settles, for their unit, which part drives which and that the pair is push-pull, not parallel. What it changes in the reading of the 21-24 W read at step 25: the RD06HHF1 is not the part making those watts, so its 3 A and 27.8 W limits (arithmetic below, pa-safety §2, thermal-review §3) bound the driver, not the output; the output is shared by the pair, 10.5 to 12 W each at 21 to 24 W, under the 15 W each the datasheet gives at 175 and 520 MHz (HF figures: not in the datasheet pages read). Not known: the RD06HHF1's drive into the pair and its own dissipation at these watts, the pair's HF efficiency, whether every board variant is built the same, and the VHF/UHF finals (whether the daughterboard holds other parts, or the same pair serves every band).
- Datasheet limits (if this unit has these parts, still not known): RD06HHF1 drain 50 V max, gate -5/+10 V, drain current 3 A, dissipation 27.8 W at a 25 °C case, channel 150 °C, 4.5 °C/W junction to case; rated more than 6 W (typical 10 W) at 12.5 V, 30 MHz, 0.15 W in, efficiency 55 % min; survives a 20:1 load at 15.2 V and 6 W. RD15HVF1 (each): drain 30 V max, gate +/-20 V, 4 A, 48 W at a 25 °C case, 150 °C, 2.6 °C/W; more than 15 W at 12.5 V at 175 and 520 MHz, efficiency 60 % and 55 % typical; survives 20:1 at 15.2 V and 15 W.
- Arithmetic from those figures, not a measurement: one RD06HHF1 giving 21 W at 13.8 V and 55 % would draw about 2.8 A (3 A max) and dissipate about 17 W; at 150 °C channel and 4.5 °C/W the case must stay under about 74 °C for that. The efficiency at 21 W and the case temperature are not known, so this is no margin to count on. Two RD15HVF1 at their 15 W rating each are far above a 6 W VHF/UHF limit, if the parts are confirmed and if they serve VHF/UHF at all (on the collaborator's unit they are the HF pair: the VHF/UHF finals are not known). With the pair as HF final, the one-part sums above apply to the driver's limits, not to the output; for the pair sharing 24 W at the datasheet's 55 %, 13.8 V: about 3.2 A in total, 19.6 W lost, 9.8 W each, and at 2.6 °C/W the case under about 124 °C (arithmetic, not a measurement; 55 % is the datasheet's VHF/UHF figure, not an HF one).
- Supply: the manual asks 9-18 V in, and 6 A at 13.8-15 V for full power (13.8 V advised); its charger is 16.8 V at most (stock-firmware.md Connectors row). The stock refuses a key-up above 18.0 V on HF or 17.5 V on VHF/UHF, and at or under 5.50 V (stock-firmware.md TX protection row, medium). Whether the finals' drains run from the input or a regulated rail: not known.
- Current: the stock reads six ADC inputs (battery PA6, PA temperature PB0, forward PC3_C, reflected PF9, mic keys PF8 and PC0) and no current (adc-meters, high for the code). A current sensor on the board not wired to the MCU: not known.
- Heat: a 10 kohm NTC (B 3435) on PB0 (adc-meters). Over 70 °C (until 64 °C) the stock refuses the next key-up, never cuts one under way (stock-firmware.md, medium). The fan comes on at FAN-EN-TEMP (30-70, default 45) and off 1 °C below; FAN-AUTO gives four levels. The NTC's place, the heatsink and the airflow: not known.
- Filters and relays after the PA (the relays and toroids the teardown shows): ratings not known.

## 4. More power safely
- Not known. Nothing settled backs more than the stock gives: the parts on this unit, their ratings, the drain supply and the NTC's place are all open, and there is no current reading.
- f above 0.55: the stock caps it (`0x08045978`) as UHSDR does (`uhsdr_board.h:119`, whose comment states the limit, not its reason). What lies past it (codec headroom, clipping, splatter) is not known; a two-tone read of the TX I/Q would show it.
- The bias channels: raising a gate bias raises the standing current and heat even with no RF; how much is in the datasheets' curves, not read here. HF ch2 already tops out at 250 below 10.1 MHz on large T[i]. VHF/UHF ch1 is the power-scaled one.
- Measurements for the calibration system (heat against watts), each key-up with your OK, into the antenna through the ATU. First the drain voltage (meter, receive only). Then one band at a time (one HF band, 2 m, 70 cm), the stock's DACs, f up in steps to the stock's own value. Record forward and reflected watts, PA temperature, battery voltage and its sag (not a current), and the supply's own ammeter if it has one. Key down a fixed time, then wait until the temperature is back. Stop on: the SWR trip, 70 °C, forward power past the watt limit (21 W HF, 6 W VHF/UHF), the battery bounds, any reading unknown, watts that stop rising with drive, or your word.

## 5. Known, not known, what settles it
| Item | State | Settles it |
|---|---|---|
| DAC formula and inputs | known, static (high) | a keyed VHF/UHF read (tx-cal-2) |
| HF ch2 follows "PRE PA Bias" | known for the code; mapping medium | none needed for the code |
| Role of each DAC channel at the PA | not known | forward watts at two values |
| `ts+0x22` "PA Bias" reader, loader | not known | static trace (one job) |
| PA parts | HF: an RD06HHF1 driving a push-pull RD15HVF1 pair, known from the photos we have (a collaborator's unit, 16 Dec 2026; the corrected teardown); VHF/UHF finals not known | done for HF (the owner, 21 Dec 2026: no more PA photos) |
| Datasheet figures | not known | the PDFs saved by hand |
| PA supply | not known | meter at the drain feed, receive only |
| Current sensor | none the stock reads; board not known | photo of the supply input (shunt or sense chip) |
| NTC place, heatsink | not known | a heat run (`docs/hardware-unknowns.md` row 52) |
| 21 W from a 6 W part | answered by the photos we have: the HF PA is a push-pull RD15HVF1 pair driven by the RD06HHF1 (a collaborator's unit, 16 Dec 2026, §3), so no 6 W part makes the watts | one forward power read |
| 0.55 cap's reason | not in either code | two-tone read past 0.55 |
| Filter and relay ratings | not known | photos of relays and toroids; datasheets |

## 6. Recommendation: the user PA bias settings' bounds
Start from the radio's own EEPROM values and keep the stock's ranges: PRE PA Bias 0-50 on range 0 and 0-30 on range 1; T[i] 0-220; L[i] 0-100; `ts+0x27` 33-38; the DAC caps 250 (200 on range 1); f at most 0.55. Leave "PA Bias" (`ts+0x22`) read-only until its reader is traced. Nothing past the stock's ranges until §5's photos and datasheets settle the parts. The watt limit and every protection hold in every case.

## Next
The datasheet PDFs saved by hand, then a static job for `ts+0x22` (row 54).
