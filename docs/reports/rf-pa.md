# rf-pa: the HF TX chain and PA, read as an RF engineer would (9 Dec 2026)
Brief `docs/briefs/rf-pa.md`. Read only: no code, build, device or SWD. Sources: the reports named; the coordinator's local notes (`tx-gain`, `tx-norf-2`, `tx-norf-3`) and self-test logs (`txself/`, `txpoll/`); the aramd.net teardown (another unit, Feb 2026) and its bottom-assembly photo (local `online/aramd-bottom_pcb_top_assembly.jpg`, cropped and enlarged); the owner's photos (main board only, no PA shot of this unit); datasheets RD06HHF1 (Mitsubishi, rigpix.com copy, p.1-2), RD15HVF1 (rfparts.com copy, p.2), SN74CBTLV3253 (TI). HMC482ST89, LT5560, GS8554: no datasheet obtained (analog.com reset the connection, the mirrors tried failed), so no figure for them here. Drives are fractions of FULL's; no unit calibration, DAC or TX IF value. "Estimate" marks arithmetic with its assumptions.

## 1. Topology
- Main board (teardown text and diagram): codec line out, GS8554, CBTLV3253 as a 4-phase switching mixer clocked by CLK2 / 4 (74LCX74), the IF crystal filter, LT5560 up-mixer, FM3418 TX source select (superhet, BK4819 FM, DMR), HMC482ST89, the TX filter bank (FM3418 tree), U.FL to the bottom board. The page draws the LT5560's LO from the MS5351M, but its own drawing gives the three outputs other jobs, and RF came only with the BK4819 at dial + TX IF (tx-selftest items 1, 5): the BK4819 is the LO (medium).
- Bottom board, HF (the photo): the HF U.FL feeds a small two-hole transformer beside the RD06HHF1; in the centre a large two-hole output transformer with a screw-mounted package under each end and a mirrored set of parts at each (a 330 Ω power resistor, a capacitor pair). That is the layout of a push-pull pair after a single-ended stage. My reading: **the RD06HHF1 is the driver; the final is a push-pull pair** whose markings are hidden under the transformer. The page's text calls the RD06HHF1 the final; its photo doesn't bear that out. Medium: one photo of another unit, the pair unread.
- After the pair: the HF_ANT U.FL to the relay and toroid bank (low-pass relays on exp 3, the tuner on exp 5/6, HWR); no further active part in the photo. "BK 235" and "UFF 3E" sit in the VHF/UHF section by the page, not in this chain; not resolved.
- So three stages after the mixers set the gain by their bias: the HMC482ST89 (a fixed-bias gain block), the RD06HHF1 and the pair. Which DAC1 channel biases which: not traced (unknowns row 50).

## 2. Gain budget, 40 m, FULL's drive
| Stage | Gain or loss | Source |
|---|---|---|
| DSP I/Q | same rule and factor on both; SSB's constant 2.2 dB above FM's | tx-gain 1-2 |
| WM8731 line out | same writes; no line-out volume register; de-emphasis off on both (register 5 = 0) | tx-gain 3, `codec-bus.md`, `audio-out.md` |
| GS8554 stage | gain and bandwidth set by parts not traced | none |
| CBTLV3253 mixer | switch on-resistance 5-10 Ω typical at 3 V (by input voltage); conversion loss not known | TI datasheet, ron table |
| IF crystal filter | flat within ±3 kHz (measured); insertion loss not known | tx-selftest 5 |
| LT5560, FM3418, HMC482ST89 | not known (no datasheets); the LO's registers the same on both | tx-gain 5 |
| TX filter bank | not known; estimate 2-6 dB (four switch passes at 0.5-1 dB and a filter at 0-2 dB, assumed) | estimate |
| RD06HHF1 driver | at least 16 dB at 30 MHz, 12.5 V, 0.5 A idle; at 7 MHz and this bias not known | datasheet p.1-2 |
| Final pair | parts not known | photo |
| Low-pass, bridge, tuner | estimate under 1 dB with the right low-pass in | estimate |
| Out | ours 31.1 dBm (1.2-1.3 W, the radio's bridge, FM carrier by CAT); stock 43.2 dBm (21 W, the owner's meter, SSB voice by mic) | `full1.log`, tx-selftest 2-3 |

- Ours, the radio's bridge in 0.1 W steps (`full1`, `run-ssb-m5-s15`, `run-row2x`, `run-pa9-*`): drive 1.0 gives 1.2-1.3 W, 0.6 gives 0.3 W (exp 1 at 7), 0.5 gives 0.1 W, 0.25 under 0.05 W. From 0.5 to 1.0 that is 9.0-14.1 dB of output for 6 dB of drive (the meter step taken both ways), 1.5-2.3 dB per dB; from 0.6 to 1.0, 1.2-1.6. A linear chain gives 1.0.
- Gain that rises with drive comes from a MOSFET biased near or under its threshold (class B to C); a gain block, a mixer or an op-amp stays linear or compresses. So the expander is the driver or the pair (engineering view: the physics is firm, which stage is not known).
- At that slope, 12 dB of output is 5-10 dB less drive into the expander, or 12 dB lost after it. The stock expanded too (21 W to 1 W at its "10 W" setting, if that halves f: not known) with the same DAC values: one bias for both, so the bias alone doesn't explain a gap between them.
- The two readings differ in meter (our bridge through UHSDR's curve against the owner's meter), mode (FM against SSB), key source (CAT against mic) and maybe translate (§4, item 4): no like-for-like reading exists yet.

## 3. Control lines at key-up, 40 m (stock keyed `stock-key-1`, 8 Dec; ours `swd-ifs*`, `swd-pa9-*`, `swd-pb9*`)
| Line | Role | Stock against ours |
|---|---|---|
| DAC1 ch1 PA4, ch2 PA5 | gate biases, stage not traced; ch2 the stock's "PRE PA Bias" | DOR equal (tx-selftest 6); ours: pins analog (GPIOA MODER, `swd-pa9-1`), buffer on (fork `basesw/ovi40-h7/Src/dac.c:76-89`); the stock's DAC_MCR not read |
| PB1 | HF TX line (unknowns row 1) | high on both (GPIOB ODR) |
| PA9 | VHF/UHF TX line; the stock's mic press raises it | stock high; ours low, driven high by SWD (MODER output, ODR bit 9 set in 59 keyed reads): no change (tx-selftest 4) |
| **PA8, PA15** | not traced; pin-map: "could be a chip select, a filter relay or a PA enable" | stock **high** keyed and after unkey (`stock-key-8`); ours **never driven**: PA8 analog, PA15 in its reset AF mode, GPIOA ODR 0 in every 40 m keyed read; cut from ours as a UHSDR hazard (`full-pins.md`); never tried in a key-up |
| 12 more untraced outputs | the stock drives them in receive (`device-run-1.md`) | ours analog (the coordinator's `stockpins.tcl` list); never keyed |
| Exp 1 bits 8-10 | source code | stock 7 (mic), ours 1; 7 tested, no 12 dB (tx-selftest 8) |
| Exp 0 bit 2, exp 7 bits 0-15, exp 2, exp 4 | TX-only switch, band-pass tree and codes, side select, LO band | equal (tx-gain 7, tx-norf-3) |
| Exp 3 bits 11-15, exp 5/6 | latching relays: low-pass; tuner and source | caches equal; a latching relay's position can't be read from a cache |
| PB9 | LED (HWR) | stock low, ours high; low tested, no change (`run-pb9low`) |
| FM3418 source select | control line not traced | not known |

## 4. Ranked hypotheses (my ranking: evidence, then cost), each with the test that decides it
1. **A stock output ours leaves undriven gates a TX stage** (PA8, PA15 first). A floating or weakly pulled enable can hold a stage part-on: a fixed loss and gain that rises with drive, both seen. The one GPIO difference never keyed. Test (coordinator): in receive run `stockpins.tcl` (the stock's own levels, peripheral writes only), read GPIOA ODR bits 8 and 15 = 1 with MODER output; key FM by CAT on 7.165 MHz at half of FULL's drive (the `row2x` setting), 2 s, the 5 W stop on; then `stockpins-undo.tcl`. Still 0.1 W: these pins are out. 0.5 W or more: one is the gap; repeat with PA8 and PA15 alone, then halves of the rest. Worst case at half drive if fixed: a linear chain gives a quarter of 21 W, about 5 W (estimate); the stock's own curve gave about 1 W.
2. **Two meters and two modes, not two radios.** SSB's constant gives 2.2 dB more drive, about 3-5 dB of output at this slope; speech after the Hilbert filter can peak above the audio's own peak, which a peak-reading meter shows (amount not known). Our bridge runs UHSDR's curve on this unit's imported trims, never checked against a meter on HF. Test (owner): ours on 40 m at half, then FULL with the owner's OK, the owner's meter and the radio's reading noted at each; the stock keyed with a carrier (CW or FM by CAT) at full on the same meter. The owner's meter near 4x ours: our meter under-reads. The stock's carrier near 5 W: the 21 W was a voice peak.
3. **The I/Q reaching the codec isn't what the formula gives** (Q low, wrong phase, a level step in the SAI). The mixer turns I/Q imbalance into the image, which the crystal filter removes: Q missing costs 6 dB of drive, 7-14 dB of output at these slopes. Never read keyed on either firmware (`swd-iqtest.log`: two unkeyed reads). Test (coordinator): `swdloop_iq.tcl` during a self key-up at half drive. I and Q peaks within 1 dB, I² + Q² steady within a few %, the peak as the formula gives: the DSP and SAI are cleared; else this is the gap. Then the same read on the stock at its sitting.
4. **The TX translate differs.** Ours keys FM on a translated I/Q (tx-norf-2: FM needs `iq_freq_mode` not 0); the stock's offset byte `ts+0x1f8` (0, ±6, ±12 kHz) at its key-up is not known, nor the GS8554 stage's bandwidth: a low-pass built for audio-range I/Q cuts a 12 kHz offset more. Test: read `ts+0x1f8` at the stock sitting in receive; if it differs, a self key-up at half drive with ours set to it by a RAM write in receive.
5. **A latching relay sits wrong** (a low-pass section, exp 3; tuner relays 0-3, exp 5/6). One low-pass section too low on 7 MHz would cost more than 12 dB and load the pair reactively. Lower: SWR 1.45-1.52 at FULL (`full1.log`) argues against it if the bridge is on the PA side, which is not known. Test (owner): a power meter at HF_ANT against the antenna jack at one half-drive key-up.
6. **Gate voltages differ though DOR matches** (the stock's DAC mode). Test: DAC_CR `0x40007400` and DAC_MCR `0x4000743c` read on the stock at its sitting (receive); the owner's meter at PA4 and PA5 keyed settles it.
Ruled out: PA9, PB9, exp 1's code (tx-selftest 4, 8, `run-pb9low`); the IF filter's skirt (5); de-emphasis; the DSP rule, BK4819, Si5351 drive, WM8731 writes, DAC DOR (tx-gain).

## 5. Safety
- RD06HHF1 (datasheet): drain 50 V, gate -5/+10 V, 3 A, input 0.3 W, 27.8 W at a 25 °C case, channel 150 °C, 4.5 °C/W; at least 6 W (10 W typical) at 12.5 V, 30 MHz, 0.15 W in, 0.5 A idle, 55 % minimum efficiency; survives 20:1 at 15.2 V and 6 W. RD15HVF1 (VHF/UHF): 30 V, 4 A, 48 W, 2.6 °C/W, at least 15 W at 175 and 520 MHz.
- One RD06HHF1 can't make 21 W on this battery (13.0-13.3 V keyed, `full1.log`). Estimate, 1 V drain saturation assumed: 2P / (Vdd - 1 V) is about 3.4 A of peak drain current at the fundamental alone, past its 3 A. A pair at about 10.5 W each fits, so the stock's 21 W supports the push-pull reading (or a meter reading high). As the driver it needs about 0.5-1.7 W for 21 W out at 11-16 dB pair gain (assumed): inside its rating. Whether the gain block can exceed its 0.3 W input limit: not known (no HMC482 datasheet).
- Heat, estimate (50-55 % drain efficiency, 13.2 V): 21 W out draws about 2.9-3.2 A and leaves 17-21 W in the pair, 9-10 W per part, continuous on FM and digital. The pair's parts, their heat path and the NTC's place are not known; the stock's 70 °C rule only refuses the next key-up. No settled margin for long key-downs at 21 W.
- My view: keep 21 W as the HF cap (the stock's one reading); raise no drive or bias toward it until the pair is identified and the supply current is read keyed (the owner's supply ammeter); a key-down time or temperature rule at high power is worth a decision. Every protection holds as today.
- Power steps: the chain expands, so watts don't follow f²; each step's watts must be measured per band. If an enable or a bias closes the gap, every step rises (about 12 dB at FULL): re-measure before trusting a step, and keep the 5 W stop in self-tests.
- Expansion also means SSB and digital modes are not linear at today's bias on either firmware (splatter, by the physics). Class AB needs more idle current: only with a current reading.

## Not known, and what settles it
- The pair's parts and bias path, the PA supply, the bridge's place (rows 49-53): a photo under the output transformer; the bottom board's ribbon traced.
- The roles of PA8, PA15, the 12 other outputs and the FM3418 source select: hypothesis 1's test, then a trace. The stock's PA8/PA15 in receive conflict: 0 in `stock-rx-1` (8 Dec 17:11), high in `device-run-1.md` (30 Nov).
- HMC482ST89, LT5560 and GS8554 figures: the datasheets saved by hand.
- The owner's meter type and whether the 21 W was a peak; the stock's I/Q level, factor and translate at that key-up: the stock sitting (tx-selftest test b).
