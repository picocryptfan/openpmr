# settings-trace-2: SPLIT long, A-CALL, the VSWR scan, HAM_AERA and settings-trace's leftovers

Static reading of the SWD backup's app (`0x08020000`), no device, no build, no fork change. Confidence: high (read in the code), medium (one anchor or a guess at an API), low (guess). Defaults are the code's; no values from this unit.

## Commits

- (running) this report.

## 1. SPLIT long: the FM_SET dialog (high unless marked)

Dialog array `0x080ecea4` (9 widgets, all text), created at `0x08093244` with callback `0x08090ad0`, handle in `0x24060030`; widget handles at `0x24060010`. Open while `ts+0x60` bit 10 is set; the step handler `0x0804e4f8` reads the encoder deltas at `0x24034014`: the first moves the row (`ts+0x5c4`, 0-3), the second steps the row's value, one unit per detent. Refresh: `0x0804c88c(row, highlight)`.

| Row | Field | Range, step | Default | Shown | Saved (id, def, min, max) | UHSDR match |
|---|---|---|---|---|---|---|
| T-CTSS | `ts+0x22c` = UHSDR's `fm_subaudible_tone_gen_select` | 0-56, 1, clamps at the ends | 0 (off) | `<%d.%01dHz>` from the tone table, `< OFF >` at 0 | 302, 0, 0-56 | same field, id, table (`NUM_SUBAUDIBLE_TONES` 56) |
| R-CTSS | `ts+0x23c` = `fm_subaudible_tone_det_select` | 0-56, 1, clamps | 0 | as T-CTSS | 307, 0, 0-56 | same |
| L-Voice | `ts+0x230` = `fm_tone_burst_mode` | 0-2, 1, wraps | 0 | `<%lu Hz>` from {0, 1750, 2135}, `< OFF >` at 0 | 303, 0, 0-2 | same field, id, table |
| L-Time | `ts+0x238` (u16, the stock's own; UHSDR has `fm_sql_threshold` u8 there) | 50-300, 1, wraps | 100 | `< %d ms>` | 483, 100, 50-200 | none: UHSDR's fixed `FM_TONE_BURST_DURATION` (100) |

- T-CTSS and R-CTSS call the stock's copies of UHSDR's tone set-up (`0x08034b44`, `0x08034b64`); the shown value is the computed frequency in `ads.fm_conf` (`0x240051a0+0x28`, `+0x40`). Index 56 reads one past the 56-entry table (a 0.0 entry), so the top step shows 0.0 Hz (medium).
- L-Time is the burst's length: on a burst, `0x08051b02` sets `fm_tone_burst_timing` (`ts+0x234`) = `ts.sysclock` + L-Time, where UHSDR adds its constant 100. `sysclock` counts 10 ms (settings-trace's AUTO-SLEEP: 1000 ticks per 10 s), so the label "ms" is wrong by ten: the default 100 is 1 s, as UHSDR's (medium; a device run would confirm).
- The menu allows up to 300 but the saved entry clamps at 200: a value over 200 does not survive a restart as set (medium: the load's handling of an out-of-range value not read).
- The four values are also copied into a per-VFO or channel record (`0x08050f48`: +0x58, +0x5c, +0x60, +0x62) and into an outside packet's bytes 0x17-0x1a (`0x0804a968`, L-Time cut to one byte) (medium).
- Fork change: T-CTSS, R-CTSS and L-Voice are UHSDR's own; add L-Time as a new id (not 483 unless it is free upstream) and use it in place of `FM_TONE_BURST_DURATION`, in 10 ms units, with a correct label.

## Next

A-CALL (dialog `0x08092154`, widget ids 0x8b2-0x8bd), then the VSWR scan (`0x08090480`, callback near `0x080900f4`), HAM_AERA, leftovers.
