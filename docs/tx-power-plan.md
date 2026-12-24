# TX power: the plan to find why it falls short, ours and the stock's, HF and VHF/UHF (9 Dec 2026)

For the owner. Brief `docs/briefs/tx-power-plan.md`. Static only: no device, build or SWD in this job. Each fact names its source; "inference" marks my reasoning; "not known" says what is missing. Drives are fractions of FULL's; no unit calibration, DAC, EEPROM or TX IF value. Local logs are under `$CLAUDE_JOB_DIR/tmp/` (not in the repository). Abbreviations: HUR = `docs/hardware-unknowns.md` row, rf-pa = `git show rf-pa:docs/reports/rf-pa.md`, sit = `git show stock-sit:docs/stock-sitting.md`, self = `docs/reports/tx-selftest-9dec.md`.

## 1. What's known

### The readings so far (40 m)
| Drive | The stock | Ours |
|---|---|---|
| 1/20 | setting 1: under 0.05 W, the radio's meter, NFM by CAT (self 11) | not keyed |
| 1/4 | setting 5 ("5 W"): under 0.05 W; raw forward 4-8 counts over receive (my decode of `tmp/sit/logs/sit-key-20261209T194113Z.log`) | "5W" level: under 0.05 W; raw 4-9 counts over receive (self 3) |
| 1/2 | 8 Dec: 1 W, the owner's meter, SSB by mic (self 3, rf-pa §2). 9 Dec NFM: SWD lost at key-up both tries; the one keyed read each try was about 120 and 20 counts over receive (my decode of `tmp/sit/logs/sit-key-20261209T194223Z.log` and `...194315Z.log`; each may fall on the rise); one poll 0.16 W (self 11) | 0.1 W FM; USB with a 1 kHz tone 0.2 W (self 3, 9) |
| 0.6 | not keyed | 0.3 W, SWR 1.4 (self 8) |
| 1 | 8 Dec: 21 W, the owner's meter, SSB by mic, average or peak not recorded (self, "Still not known") | 1.2-1.3 W FM by CAT, SWR 1.45-1.52, battery 13.23 to 13.02 V (`tmp/txself/full1.log`) |

- No like-for-like reading exists: the two sides differ in meter, mode and key source (rf-pa §2). Arithmetic, not a measurement: taking SSB's 3-5 dB of extra output off (rf-pa §4 item 2), the stock's 21 W would be about 7-10 W as an FM carrier, still 7-9 dB over ours, if both meters are right.
- Both chains expand: 1.5-2.3 dB of output per dB of drive (rf-pa §2). At a quarter of FULL's drive the two firmwares give the same raw detector reading within the noise (table); at the detector's floor that is weak evidence (inference).
- SWD failed at ours' FULL key-up too (`tmp/txself/swd-full1.log` line 239, at its last sample, 11:13:32 UTC; the key-up began 11:13:32.5 by `full1.log`), as at the stock's setting 10. Ours was at 1.2-1.3 W on its meter, the stock at a setting the owner's meter read as 1 W on SSB: that doesn't tell the meters apart (inference).

### HF chain, I/Q to antenna
| Stage | Both firmwares | State |
|---|---|---|
| DSP I/Q factor | f = row x 0.55 x S/top, capped 0.55 (hf-power.md); the stock's factor at setting 10 is 1.05 x ours at step 12 | measured equal (self 11) |
| After the factor: TX gain words, float-to-integer scale, SAI slot format, DMA level | never read keyed on either; the stock's addresses not found (rf-pa §4 item 3; sit §3 "Not settled statically") | **not known** |
| WM8731 line out | same writes, de-emphasis off (rf-pa §2) | measured equal |
| GS8554 audio stage, CBTLV3253 switching mixer at the TX IF (CLK2 / 4 by a 74LCX74) | Si5351 the same; RF only at the unit's stored TX IF (self 1) | gain not known (`docs/hardware-reference.md`, Third-party teardown) |
| IF crystal filter | flat within 3 kHz (self 5) | loss not known |
| LT5560 up-mixer; its LO the BK4819 at dial + IF (inference, rf-pa §1; the teardown names the MS5351M: HUR 9) | BK4819 the same (rf-pa §2) | gain not known |
| FM3418 path select, HMC482ST89 gain block, TX filter bank (exp 7 bits 0-9) | expander caches equal (rf-pa §3); the gain block's supply and enable not traced (HUR 62) | losses not known |
| RD06HHF1 driver and a push-pull RD15HVF1 final pair (inference from a photo of another unit, rf-pa §1; seen on a collaborator's unit, 16 Dec 2026) | DAC1 DOR equal keyed (self 6); DAC_CR and MCR of the stock not read; which stage each channel biases not traced (HUR 50) | HF parts known from the photos we have (HUR 49) |
| Low-pass relays (exp 3, latching), tuner relays (exp 5/6), bridge | caches equal, but a latching relay's position can't be read from a cache (rf-pa §3); the bridge's place, PA side or antenna side, not known | not known |
| Control lines | PB1 equal; PA9, PB9, exp 1's code tested, no change; PA8, PA15 and 12 more set to the stock's levels before a key-up, no change, never read during one (self 4, 8, 10) | ruled out as tested |
| The radio's meter | both: UHSDR's mcHF bridge curve on ADC3 input 1, times the band's forward trim (`docs/reports/adc-meters.md`; sit §2; stock default 40, `docs/stock-firmware.md` "Per-band SWR trims"); raw counts come before trim and curve | never checked against an outside meter on HF; whether ours had this unit's 40 m trim or x1 on 9 Dec: not known (`docs/reports/import-boot.md` fixed a start that ran every calibration at its default) |

### VHF/UHF chain
- The stock, FM from 17 MHz: no Si5351; the BK4819 at the dial with its own PA word (register 0x36, from per-band store bytes); FM3418 code 7; PA9 (`docs/reports/tx-carrier.md`; HUR 1, 3). DAC1 ch1 = 4 x (`ts+0x27` + (T[i] - 100)), 0 below 0; ch2 = 2 x L[i] (`docs/reports/tx-power.md`). Then two RD15HVF1 and the unread "KB 235" and "UFF 3E" on another unit (HUR 49, 64).
- Inference from that formula: with `ts+0x27` at 33-38, ch1 is 0 whenever T[i] is about 62-71 or under, so a low table entry keys with no V/UHF bias. This unit's T values: not read here.
- Whether V/UHF output passes the forward bridge, and its coupling factor: not known (HUR 47). If it doesn't, the radio's meter reads nothing on 2 m and 70 cm with RF present (inference).
- CAT 0x28 sets no power on 2 m and 70 cm (sit §1).
- This unit's stock (V3.7.2, `docs/dmr-design.md` line 3) has never been keyed on V/UHF. The users' reports: their version, and whether "not transmitting" meant no RF or no meter reading, not known.
- Ours refuses V/UHF: reason 57, "V/UHF drive not known" (`docs/reports/tx-vu.md`), until keyed DAC reads fill it (`docs/reports/tx-drive.md`, the fill table).

## 2. Every avenue, cheapest decisive test first
Needs: **S** static work; **L** an SWD read with the ST-Link on, key-ups at 0.3 W or less (`docs/device-runs.md`, ST-Link rule); **O** the owner at the radio with the ST-Link unplugged; **C** the case open; **T** a tool (§3). Every key-up inside a ham band, into the antenna through the ATU, every protection on.

| # | Hypothesis | Test that settles it | Needs, cost | What each outcome means |
|---|---|---|---|---|
| 1 | The gap is in the readings, not the RF | Decode ours' raw forward counts and battery sag at half and FULL from the 9 Dec poll logs against the stock's (table above) | S; part of job A | Ours' raw at half well under the stock's 20-120: real RF gap, no trim involved. Close: look at meters and modes first (2, 8) |
| 2 | Our meter's maths: trim, sensor null | Read ours' 40 m forward trim and sensor null in RAM in receive; compare our meter code with the stock's (`0x08046638`) | S + L, receive only; minutes in sitting 1 | Equal: the radio's meters agree across firmwares. Different: every reading of ours scales by the ratio. A stock default of 40 hints the mcHF curve reads high on this bridge, which would make ours at x1 read high, not low (inference) |
| 3 | Ours' I/Q reaches the codec lower: a gain word, the integer scale or a slot shift. One bit is 6 dB of drive, 9-14 dB of output at the measured slope: the whole gap (inference) | Static: the stock's path from `ts+0x44` to the SAI DMA buffer and ours' (fork `tx_processor.c`, the audio driver); then both SAI blocks' registers and DMA stream addresses in receive; then the buffer's peak keyed at a quarter on both (both under 0.05 W) | S then L; job B + sitting 1 | Ours X dB under: X is the gap's start, fixed in code. Equal: the digital side is cleared, the loss is analog |
| 4 | The TX translate differs (rf-pa §4 item 4) | `ts+0x1f8` on the stock in receive; if it differs, ours at half with the stock's translate set by SWD in receive | L; sitting 1 | Same: out. Ours rises: a fix in the translate rule |
| 5 | The gate voltages differ though DOR matches (rf-pa §4 item 6) | DAC_CR and MCR on both, in receive and keyed at a quarter | L; sitting 1 | Equal: out. Different (buffer, mode): fix DAC1's set-up |
| 6 | A line ours leaves undriven during the key-up holds a stage part-on: PA8, PA15, the gain block's enable (HUR 62) | All GPIO ports and expander caches read during a stock key-up at a quarter, against ours; any difference set by SWD in a key-up of ours at half | L; sitting 1 | No difference keyed: out. One differs and ours rises: that line is the gap |
| 7 | Where the curves part | Both firmwares from a quarter up in steps of 1/20, raw rise, battery sag and DMA peak at each, stopping at 0.3 W or the first SWD error; ours at half on 80, 40, 20, 15 and 10 m | L; sitting 1 | A constant ratio: a fixed loss or the digital scale (3). A gap opening above some drive: a bias or enable (5, 6, 13). Only on one band: a wrong low-pass relay |
| 8 | Two meters, two modes, not two radios (rf-pa §4 item 2) | One outside meter for both: ours, then the stock (swapped by the USB stick, as on 4 Dec, `docs/device-runs.md`), 40 m, FM carrier at half and FULL, then USB with a steady whistle; the meter's average and peak, and each radio's own reading | O; sitting 2 | Under 3 dB apart: no fault; the 21 W was SSB or peak, and the work turns to more power (13, 15). About 12 dB: the gap is real; 3-7 decide where |
| 9 | The stock gives no V/UHF RF, or gives RF its meter can't see | This unit's stock on 2 m and 70 cm NFM at range 1, its lowest setting, 2 s each, a receiver nearby (tool 1, or a handheld if you have one), the radio's meter noted | O (output not known, so not under the 0.3 W rule); sitting 2 | RF and no meter reading: HUR 47, users may be reading the meter. No RF: broken here too, then 16, 17. RF and a reading: works here; the users' version differs (17) |
| 10 | Power lost between the final and the jack | The outside meter at the HF_ANT U.FL against the antenna jack, one key-up at half | O + C + a U.FL adapter; sitting 3 | Same: the loss is before the final. Higher at the U.FL: relays, filter or bridge |
| 11 | The bias reaching the gates differs | A multimeter on PA4, PA5 and the drain feed, keyed at half, each firmware | O + C; sitting 3 | Differs: the DAC side (5) or a rail. Equal: out |
| 12 | The parts aren't what we think | The parts are known from the photos we have (HUR 49); a static job names the bias path | O + C, then S; job C | Sets the gain budget, the limits and the heat rule |
| 13 | The steep curve: power goes as the setting squared in a linear chain (setting 5 is 1/16 of FULL's power), and a near-class-C bias takes it lower on both firmwares (inference, rf-pa §2) | The ladder (7) and sitting 2 give the curve; then the HF bias raised in small steps at a quarter with the supply current read | L + T (current meter) + your OK and a key-down heat rule (rf-pa §5); job D | Straightens: per-band bias toward class AB, steps set by measured watts. Doesn't: the expander is elsewhere (6) |
| 14 | The stock's "PA Bias" `ts+0x22` is never applied (HUR 54) | Static trace of its reader | S; part of job B | Reaches a gate unloaded: the stock's own HF bias left low, which ours copies |
| 15 | Open-loop power can't give labelled watts on every unit | Design: power steps closed on the forward bridge (an ALC), once 2, 7 and 8 have checked the meter | S; job E | A fix whatever 1-14 find; not an explanation |
| 16 | The stock's V/UHF values on this unit give no drive: ch1 0 or a PA word of 0 | Read T[i] for bands 12-13 on both ranges, `ts+0x27`, L[i], the 0x36 bytes and the region list in receive (sit §3, R5-R6); compute both channels and the word | L, receive; sitting 1 + job B | A zero: the stock keys with no V/UHF drive by its own values. Non-zero: look at 9 and 17 |
| 17 | A newer stock broke V/UHF | The latest stock image against V3.7.2 on the V/UHF key path (`0x08045590`, `0x0804ee70`, the region lists) | S, after you download it (kept under `vendor/`, never committed); job F | A changed rule: users' cause found; ours copies V3.7.2's |
| 18 | Ours can't key V/UHF until its drive is known (reason 57) | DOR1/DOR2 keyed on 2 m and 70 cm at two settings on the stock, or computed from 16 and confirmed by one keyed read | L if the output stays under 0.3 W, else O; sitting 1 or 2 | Fills the V/UHF row; then ours keys V/UHF |

Ruled out already: PA9, PB9, exp 1's code, the IF filter's skirt, the 14 stock-driven outputs set before a key-up, de-emphasis, the DSP rule, BK4819 and Si5351 settings, WM8731 writes, DAC DOR (self 4-10, rf-pa §4).

## 3. Tools that let the work go on with nobody at the radio
Prices: not known for any of them (not checked; a store page I fetched gave no price). Each is the owner's purchase.

| Tool | What it settles | My judgement |
|---|---|---|
| 1. A receiver near the radio read by this PC (an RTL-SDR-class SDR covering HF and 2 m to 70 cm, a short wire, placed so it doesn't overload) | Relative output between firmwares in dB at the same setting (3, 7); V/UHF RF present (9); the sideband and carrier offset (HUR 9 (e)); harmonics and splatter from the expansion; a stop that doesn't need SWD (the PC sees the carrier, unkeys by CAT) | Buy first: it covers the most avenues |
| 2. A DC current meter the PC reads, in the radio's supply | PA current keyed on either firmware: standing current (the bias class), efficiency, heat; the gate before any bias change (13; rf-pa §5) | Buy before any bias work. Needs the radio on DC in or a meter in the battery line; whether it runs from DC in alone is not known |
| 3. A full-speed USB isolator (ADuM3160 class) for the ST-Link and the CAT cable, clamp-on ferrites on both cables and the SWD leads | Whether SWD and CAT survive key-ups above 1 W, so keyed reads at real power (3, 5, 6 at FULL) can run alone. Both links are full speed: the ST-Link reads 12 Mb/s on this PC, the radio's USB uses the internal full-speed PHY (`docs/pin-map.md` line 61) | Buy with tool 1. The disturbance's cause isn't checked (self 11), so it is a test too |
| 4. A USB hub whose ports the PC can switch off and on | Recovers a hung ST-Link or CAT port after a key-up | Low priority: no safety, no reading |
| 5. A camera on your meter (and the radio's screen) | Your meter's reading at any key-up with nobody there (8 without you, at powers you OK) | Your call: framed on the meter only, stills kept local and deleted after reading |
| 6. A PC-read inline RF wattmeter, HF to 70 cm, rated for 25 W | Absolute forward power on both firmwares, every band, unattended | The best single tool if one exists at that range; models not checked |
| 7. The HMC482ST89, LT5560 and GS8554 datasheets saved by hand (the site reset our connection, rf-pa) | The gain budget's empty rows | Free |
Not useful now: a relay cutting DC in, since the radio runs on its own battery (`CLAUDE.md`). No dummy load, ever.

## 4. How to run it
- **Phase 0, now, no device, in parallel.** Job A (Sonnet): avenue 1 from the local logs. Job B (Opus xhigh): avenues 3 and 14 static, ours and the stock's, and the V/UHF half of 16 and 17's path; its output is the read list for sitting 1. Job F (Opus xhigh) once you've downloaded the latest stock image. Tools ordered at once.
- **Phase 1, sitting 1, the coordinator alone** (after job B; your OK for the SWD swaps between stock and ours; ST-Link on; key-ups at 0.3 W or less, telling you first): avenues 2, 3, 4, 5, 6, 7, 16, a scripted runner (Sonnet) per row, evidence per row in its own file.
- **Phase 2, sitting 2, you at the radio, ST-Link unplugged**: avenues 8 and 9 (and 18 if the V/UHF output is over 0.3 W). It can come before phase 1 if you're there first.
- **Phase 3, sitting 3, case open**: 10, 11, 12, if phases 1 and 2 leave the gap after the final or in the bias. Job C names the parts.
- **Phase 4, fixes**: one job per cause (Opus high for code, Opus xhigh review), host tests first. A fix that closes 12 dB raises every step (rf-pa §5), so its first key-up is at a quarter with the 0.3 W stop, then the ladder, then FULL only in a sitting with you. Then 13 and 15 (job D, job E: Opus xhigh design) for the steep curve and labelled watts.
- **Effort**: xhigh for B, F and the designs; max if xhigh fails, or now for job B if you say so (GUIDE §2). One build at a time; static jobs run side by side.

## 5. What you must do or decide (shortest first)
1. Tell me your meter: make and model, average or peak, where it sits, and how it read the 8 Dec 21 W if you remember. If you say nothing: sitting 2 reads both ways.
2. OK sitting 1: SWD swaps between the stock and ours, key-ups at 0.3 W or less with the ST-Link on, me telling you before each set. My recommendation: yes; it decides 2-7 and 16 with nobody needed. If you say nothing: it waits.
3. Buy tools 1 and 3 (my recommendation), and tool 2 before any bias change. If you say nothing: avenues needing them wait.
4. Book sitting 2 at the radio with the ST-Link unplugged and the USB stick ready. My recommendation: soon; it's the one like-for-like reading. If you say nothing: I remind you.
5. Download the latest stock image and tell me the version users report, and where they reported it. Recommendation: yes, for 17. If you say nothing: V3.7.6 only.
6. Effort: xhigh first, max on failure (my recommendation), or max for job B now. "Ultracode": I don't know what it names; tell me if it's a setting you want used.
7. Later, if the gap sits after the final or in the bias: sitting 3 with the case open (a multimeter, a U.FL adapter).
