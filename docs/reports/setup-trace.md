# setup-trace: the stock's setup screen and the calibration ids we don't import yet

Brief: `docs/briefs/setup-trace.md`. Static reading of the SWD backup's app (linked at `0x08020000`) with `tools/stock-ana.sh`; no device, no build. Times UTC. Budget ran out before the readers were traced in full: what is open is marked "unknown" and listed in Next.

## Commits
- `setup-trace`: `01e423f` this report, `5de26ec` `docs/stock-firmware.md` § 6 and gap 8; docs only.

## The setup screen (confidence per fact)
- Way in: open the icon screen, focus SET (icon 10 of the 12: DMR ... RADIO, SET, ABOUT) and press MENU short (key code 10). The handler is the short-press entry for code 10 in the key table at `0x080e8974` (`0x0805929c`); it acts only when no other mode is up, and for SET it sets bit `0x10` of the mode word (store struct `+0x64`) and shows "Password". High for the table entry and the bit, medium for "the icon screen" (the guard is a flag bit, `+0x60` bit 7, taken as "icon screen open").
- Code entry: digit codes 19-28 (0-9; this settles keys.md's guess) from the on-screen pad (`0x08055a60`, in the touch dispatcher `0x08057038`). Six digits are compared (`0x0804ff30`) against three six-digit codes held in RAM (store struct `+0x67`, `+0x73`, `+0x7f`); a match gives level 1 agent, 2 factory, 3 user, and a flag each (`+0x5b`, `+0x5a`, `+0x5c`) with the title "agent setup", "factory setup" or "user setup". A seventh digit or a miss: "Password ERROR" and the entry is cleared. High. Where the three codes are set (constant, per unit or from the store) is not traced; no code values here.
- A second pad (`0x08056378`, a dialog reached from the main loop through `0x080566ec`) takes the same check but accepts only agent and factory, and shows "Password Correct". Medium-high.
- Update, 10 Dec 2026 (stock-377-3 § 1): V3.7.7's boot routine also calls this pad (`0x08056844`, called at `0x08056adc`), and its dialog shows only while setting id 40 is 0.
- Leaving: MENU long (`0x08059554`) clears bit `0x10`; `0x08056c60` clears the three level flags when the mode ends. High for the calls, medium for "leaving".
- What each level shows: one traced screen, the per-band row (`0x08047ab0`, one row per band slot 0-17). Factory draws every column; user and agent draw a short line with the header "TF - S - V - RF" (`0x08047f04`). With factory set, touches go to an editor (`0x0805d570`). The full list of items per level is not traced. Medium.

## The ids (descriptor: default, range; the table is 372 records of 24 bytes at `0x080e6464`, 184 flagged)
| Ids | Descriptor | Where it lives | Reader | Calibrates | Choice | Conf. |
|---|---|---|---|---|---|---|
| 45-55, 496-498 | 100, 0-200, 14 u16 | struct `0x24017014` `+0x0c` | SWR routine `0x08046638`, index band `ts+0xab` + 4 (setup-trace-4) | SWR x value/100, only lowering, before the trip | carry as stock-only, slot k = band index k | high for the band Applied only while the tuner is switched in with a stored match for the band, in TX (setup-trace-5). |
| 499-509, 527-531 | 40, 0-200, 16 u16 | `+0x264`, one per band slot | per-band row, first column; SWR routine `0x08046638`, index band `ts+0xab` + 0x130 (setup-trace-4) | forward W, per band | carry as stock-only, slot k = band index k | high for the band |
| 510-520, 524-526 | 50 (510-519) or 100, 0-250, 14 u16 | `+0x286`, slot k at `+0x286+2k`: 510-519 slots 0-9, 520 10, 524 11, 525 14, 526 15 (high, descriptors) | setup-trace-2: per-band row and editor only (they show slots 14 and 15); no other reader by offset, index or literal search | unknown | leave out | low |
| 521-523, 532-544 | 7, 0-7, 16 u8 | `+0x2a8`, slot k at `+0x2a8+k`: 521-523 slots 0-2, 532-544 slots 3-15 (high) | setup-trace-2: per-band row and editor only; no other reader found | unknown, a 0-7 step per band | leave out | low |
| 547-562 | 70, 0-100, 16 u8 | `+0x2b9`, slot k at `+0x2b9+k`, chosen by `ts+0xab` | `0x08045590` (6 call sites) and `0x08045f54` (11), one pair at key-up (`0x0804773e`), others in the setup screen code (setup-trace-3) | twice the value, a fixed per-band DAC1 level that never scales with power: channel 2 (PA5) on the VHF/UHF band group, channel 1 (PA4, ramped in 3 steps) on HF; the other channel carries the power-scaled level | carry as stock-only | high for the formulas, low-medium for bias versus drive |
| 563-578 | 7, 0-7, 16 u8 | `+0x2ca` | row, and `0x0807ee40` (called from the setup screen code and two functions near `0x0807f054`): value of the frequency's band times `+0x2e0` / 100, clamped to 0-7 by `0x0804d6d2` | a 3-bit level, consumer not read | leave out | low |
| 56-58, 545, 582, 586-588 | 85, 1-250, u8 | `0x24016fee`-`0x24016ffb` | per-band row reads a byte per band at `0x24016fec`+band | the reflected coupling factor by band index: 56 17 m, 57 30 m, 58 60 m, the rest above 6 m (`stock-cpl.md`) | not imported; 56-58 read from the chip at every start | high (static) |
| 59 | 35, 33-38 | store struct `+0x27` | not traced | unknown | leave out (band memory in UHSDR) | low |
| 478, 479 | 20, 0-30 and 20, 0-50 | `+0x24`, `+0x25` | not traced | unknown | leave out | low |
| 387 | 60, 0-254 | `+0x1d0` | not traced (offset too common to search) | unknown | leave out | low |
| 546 | 0, -1499..1499, s16 | `+0x5dc` | setup screen only (`0x08047b32`, `0x08048e9c`, editor `0x08049182`) | a second frequency calibration, which oscillator unknown | leave out until a reader is found; then a new config id | low |
| 392-403 | 32-bit, defaults an affine touch matrix | `0x2400df78`-`0x2400df8c` | not traced | touch-screen calibration | leave out (no touch screen in our image) | medium (meaning); "unused on this board" not confirmed |

Not calibration-flagged and out of scope: 579-581, 583-585.

TX-side (setup-trace-2): 547-562 is, written to the DAC's second channel at key-up; 499-531 are the forward trims (protect-trace-3). 510-526 and 521-544 have no reader outside the setup screen: unknown.

## Import entries the next fork job adds
- None. No id here has a known meaning and a known reader, so none is carried or mapped yet. The 73 imported ids stay as they are.

## What a device run would confirm (owner's OK needed; read only)
1. The three level flags and the mode bit (`0x2405d3a0` `+0x5a`-`+0x5c`, `+0x64`) while each setup level is open, to match items to levels.
2. Watch the per-band arrays (`0x24017014` `+0x264`, `+0x2b9`, `+0x2ca`) and `0x08045590`'s result while changing band and power, to tell RX from TX use.

## Checks
- `make -C firmware check test` on `5de26ec` (docs only after it): exit 0, 0 failures in every suite that ran; si5351 and flash store skipped (the worktree has no `uhsdr/`). No dependencies, permissions or device steps.

## Out of date
- `docs/reports/keys.md` (digit codes 19-28 marked "guess": now confirmed), `docs/reports/calib-format.md` (setup screen: key path now traced).

## Next
- Trace the readers left "not found": loads through `0x24017014` with a band index for `+0x0c`, `+0x264`, `+0x286`, `+0x2a8`; the store struct's `+0x24`, `+0x25`, `+0x27`, `+0x1d0`; what `0x08045590` and `0x0807ee40` feed (DAC, BK4819, PLL or PA); where the three codes are set; the touch ids' readers. Exact first step: `stock-ana.sh "callers 0x08045590 2;callers 0x0807ee40 2"`, then disassemble each caller's use of the result.
