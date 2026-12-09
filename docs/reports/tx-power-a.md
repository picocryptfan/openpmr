# tx-power-a: avenue 1, the raw readings of both firmwares on 40 m (9 Dec 2026)

Static decode of local logs (`$CLAUDE_JOB_DIR/tmp/txself/`, `.../sit/logs/`), no device. Raw = the forward or reflected detector's ADC counts, mean over keyed samples, receive in brackets. Drive = the I/Q factor as a fraction of ours' FULL (0.193; the stock's own full factor is not known). Counts only; no calibration values. Ours' 7.165 MHz FM by CAT except FULL (7.240 MHz); the stock NFM by CAT, 7.165 MHz.

| Key-up (log) | Drive | Raw fwd (rx) | Raw refl (rx) | Supply, first to min | Radio's W |
|---|---|---|---|---|---|
| ours, quarter (`swd-pa9-0`, `run-pa9-0`, 11:59 UTC) | 0.25 | 66.3, sd 6.4, 46 samples (61.3, sd 5.8) | 61.0 (61.0) | 13230 to 13230 mV | under 0.05 |
| ours, half (`swd-ssb-m5-s12`, `run-ssb-m5-s12`, 19:57 UTC; 4 stale samples dropped) | 0.48 | 405, 13 samples, 333 to 421 (61.7) | 106 (60.9) | 13280 to 13170 mV | 0.1, SWR 2.2-2.3 |
| ours, half, two earlier logs (`swd-row2x`, `swd-ifs0`) | 0.50 | 62 and 48: stale, nothing fresh in 4-5 samples | not usable | 13280 to 13120 mV | 0.1 |
| ours, 0.6 (`swd-ssb-m5-s15`, 12:29 UTC) | 0.60 | 62: stale (same value 4 times) | not usable | 13280 to 13280 mV | 0.3 |
| ours, FULL (`full1.log`, 11:13 UTC) | 1.00 | not known: SWD failed at the key-up, no keyed sample | not known | 13230 to 13020 mV | 1.2-1.3, SWR 1.45-1.52 |
| stock, setting 1 (`sit-key-...194024Z`) | 0.05 | median 64 (63), 36 polls; spread large (outliers on both channels) | 63 (65) | not in the stock's log | 0.01 (floor) |
| stock, setting 5 (`...194113Z`) | 0.25 | median 70, mean 66.7, sd 11.6, 36 polls (65, mean 60.9) | 63 (63) | not in the log | 0.01 (floor) |
| stock, setting 10, try 1 (`...194223Z`) | 0.50 | first poll 387 (sum 1935 over 5); 186 in the next (repeated, stale); rx 62-73 | 100, then 69 | not in the log | 0.12, SWR 2.29 |
| stock, setting 10, try 2 (`...194315Z`) | 0.50 | one keyed poll, count field 66: no usable average | not usable | not in the log | 0.16, SWR 0 (not valid) |

Method notes. Stock sums divided by their count field (1 to 5; a 5-count sum /5 matches the 3-count ones, so counts of 5 are sums). Ours' keyed samples whose value repeats unchanged for the first 4-5 samples after the key flag are the meter structure not yet refreshed; dropped. Receive supply was not logged in these runs: the first TX-path line (at PTT down, fwd 0.0) stands for it, so drops are lower bounds. The ADC steps in 50 mV.

## Answer
- At the same drive the two firmwares' raw forward readings agree. Quarter: ours +5 over receive (inside its noise, sd 6), the stock's median +5. Half: ours' +343 (fwd) and +45 (refl) against the stock's first poll +325 and +35, with the stock's factor 1.05 x ours (self 11) and both at SWR 2.2-2.3 (ours 2.28, the stock 2.29). The radio's own watts agree too: ours 0.1 W, the stock 0.12-0.16 W. So on 40 m FM by CAT, the stock's half-drive curve is not above ours (one stock poll, so within about 20 %, inference).
- The plan's other half: the stock's 1 W (8 Dec) and 21 W are not on this curve. At half the stock's own meter read 0.12-0.16 W here, not 1 W. The 1 W was SSB by mic with the owner's meter. So the gap is not in the two firmwares' detectors at half; it lies in mode, key source or the owner's meter (inference; avenue 8 settles it), or in a stock drive that FM by CAT doesn't reach.
- Ours' raw at FULL: not known. Its only FULL figure is the radio's 1.3 W. The stock was never keyed above setting 10 on 9 Dec: no raw at 21 W.

## What the logs can't settle
- Ours' raw at 0.6 and FULL, the stock's at settings above 10, and any raw at the stock's SSB-by-mic key-up.
- The stock's setting 10: one valid poll (try 1's first); try 2 has none. The 1.5-2.3 dB per dB slope can't be checked on the stock's side.
- Supply drop from receive, and any stock supply reading.
- Whether either detector's trim (40 m forward) differs: avenue 2.
Next: avenue 8 (an outside meter, both firmwares, same mode) or avenue 7 with a faster poll that survives the key-up.
