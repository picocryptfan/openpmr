# Bench sheet: tuning by stages (#471)

Image: commit 6edb62dd0 of branch `tune-wire`, built with `tools/build-uhsdr.sh firmware-pmr171`: `fw-i40h7-pmr171.bin`, 1,265,516 bytes, sha256 `98ce1241a76858204dcfb178e9ee24bfeafb14d9ea175b1776a961b5de2e4c4e`. Check both before the first key-up. Later commits on the branch change only this sheet.

**Changed on 30 Dec 2026 (branch `tune-out-two`):** the carrier for an outside tuner goes up by itself to 7 W, and a match is SWR 2.0. Rows 2, 6, 8 and 9 below are for that. They need an image with it, not the one above.

**The merge waits on rows 1, 2, 5, 6 and 7.** It doesn't wait on 3, 4, 8 and 9. Row 4 is asked for before a release.

Nothing here has been tried on a radio. Each key-up needs the bench's own yes. One key-up a row unless the row says more, with 30 s between them. The rows go from the least power to the most.

**Set:** 12.0 V. The 50 ohm load on the HF port. Hold TUNE on "Outside tuner", the radio's own tuner off, the SWR trip on at 3, the TX timer on. Before row 1, key 7.2 MHz at step 10 into the load once and note the watts.

**Read each time:** watts by step on the analyser, how long the carrier lasts, amps, and the last words on the screen.

**Stop at any of these:**
- over 2.6 W before a match with 1 W set, or over 5.5 W at any time in rows 1 to 8, or over 7.5 W in row 9;
- a carrier over 10.5 s;
- amps 20 % over the same step into 50 ohm, or the supply limiting;
- a drain over 26 V, if it is probed;
- the PA 5 °C warmer in one key-up;
- a trip that wasn't expected, a smell or a sound.

**After each row with a pad:** the load back on, 7.2 MHz at step 10. It should be within 5 % of the first time. Never leave the port itself open or shorted: no row needs it.

| Row | Set | Read | Pass |
|---|---|---|---|
| 1 | 7.1 MHz, the load, Watt protection 1 W, Outside tuner W 1. Let go after 3 s | Time from the hold to RF; watts by step | Never over 1.1 W. RF doesn't end by itself in 0.2 s |
| 2 | Row 1 with Watt protection 10 W and Outside tuner W 7, held to its end | The climb, then 2.5 W | "Tuned", SWR under 1.7 to 2.0, 2 to 3 W, in about 2 s |
| 3 | Row 2 on 1.9, 3.6, 14.2 and 21.2 MHz | As row 2 | As row 2 |
| 4 | Row 2 on 18.1, 24.93 and 29.5 MHz, into the load only (10 m and 6 m TX on for 29.5) | Also the line at half the frequency, at each step | No limit set. The figure is for known issue 4 |
| 5 | Row 2 on 5.355 MHz. On 6 m only if the load is good there and 10 m and 6 m TX is allowed | Watts and meter counts at steps 5 and 6 | About 1 W, or "no power read". Over 2.6 W: stop |
| 6 | A 3 dB pad in the load's place with its far end open, checked for 3:1 at 7.1 MHz. Outside tuner W 1, then 2.5. Then the same on 14.2 and on 1.9 MHz | Both meter counts, watts by stage | With 1 W set, 2.2 W at most unless it reads SWR 3.0 or less. With 2.5 set, 3.4 W at most. Ends by itself in 10 s, "No better" or "No match", never "Tuned" |
| 7 | The load back. The radio's own tuner on, 7.1 MHz: once into the load, once into row 6's pad | Key-ups counted, their length, the gap to the first meter result | Load: "Bypass within limit". Pad: ends in 23 s, never "No forward power" |
| 8 | The radio's own tuner off. A 1 dB pad (SWR about 9) with its far end open. Outside tuner W 1, then 2.5, on 7.1 and then 1.9 MHz | Watts; drain volts if the case is open | About 7 s at most with 2.5 W, 10 s with 1 W; 3.4 W at most |
| 9 | Only if rows 6 and 8 stayed under 26 V, or their amps were in bounds. Outside tuner W 7, 14.2 and then 1.9 MHz: the load, then the 3 dB pad. At 12.0 V, then 13.8 V | As row 8, and the time from the key-up to the most power | The load: as row 2. The pad: 7.0 W at 12.0 V and 5.9 W at 13.8 V, on 1.9 MHz 5.5 and 4.4 W; there within 3 s |
