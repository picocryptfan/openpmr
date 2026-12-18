# stock-meter: how the stock computes its shown watts and SWR

Brief `docs/briefs/stock-meter.md`. Branch `stock-meter` (base 0e8df4c5). Static only: `tools/stock-ana.sh` on the SWD backup's app (linked 0x08020000), listings outside the repository. No radio, no build. Confidence: read in code (instructions and constants read), inferred (a role or a cause from the code around it), not found.

## 1. The power bar and the shown watts
- The meter tick `0x08046638` runs once per pass of `0x08059b48` (call at `0x08059b7c`, no TX gate in front of it): five ADC3 reads of channel 1 (forward) and 2 (reflected) are summed, and on the 6th call `F` (struct `0x24016fc0` +8) is worked out with UHSDR's mcHF curve (`0x080464e8`, as `adc-meters.md`), then times the band's forward trim, 1 + (t - 100)/100, t the u16 at `0x24017278` + 2 x band index (read in code).
- The display routine (`0x0804eefc` to `0x0804f334`, no direct caller found) draws the power bar from `F` alone. HF, range byte ts+0x128 = 0 (the 20 W range, txc-fm-digi): bar value = F x 16, cut to a byte, drawn by `0x0804c140`. When byte ts+0x25a is set (inferred: the watts number is on), the number is F x 16 x 30 / 34 = **14.12 x F**, printed as one decimal and a W (`0x0804f1a4`-`0x0804f1f2`; 34 at `0x0804f364`) (read in code).
- Other cases (read in code; roles inferred): HF range 1: bar F x 70, number F x 70 x 5 / 34 = 10.29 x F. V/UHF (`0x0804ee70` true): k from `0x0804591c` - 11 (inferred: the ALL band index), 100 for 11-13, 200 for 14-15, else 0; range 0: bar F x k, number F x k x 30 / 34; range 1: bar F x 4k, number F x 4k x 20 / 34. Any other range value prints 0.0 W.
- Under F = 0.05 W the display skips the SWR smoothing and draws the SWR bar at 0 (`0x0804ef8c`-`0x0804efa2`, `0x0804f282`) (read in code).
- The same 16 x 30 / 34 is in the stock's over-power cut `0x080483c0`, called with F after every result: HF, 20 W range, in TX (ts+0xaf = 1), when F x 14.12 > 30 W and byte ts+0x1af is set it lowers a value at `0x24017014` +0x30 by 3 (through `0x0804d67c` with 0 and 250, inferred: an add held in 0-250; set to 100 out of TX and outside this case), and on band index 10 above 12 W by 1, then calls `0x08045f54` (read in code; what +0x30 drives is not traced). And in the FM loop (txc-fm-digi). So every watt figure the stock shows or acts on in the HF 20 W range is 14.12 x F; the factor is the same on every HF band, and the band enters only through the forward trim.

## 2. Why Aram's RAM values stayed 0.01 and 1.0 keyed
- 0.01 and 1.0 are what the tick writes when F (after the trim) is under 0.05 W: F = 0.01, reflected 0.001 when under 0.02, SWR (+0x20) 1.0 (`0x08046760`-`0x08046796`; 0.05, 0.02 at `0x08046960`, `0x08046968`) (read in code). A reflected of exactly 0 is not a value that branch leaves: it writes 0.001, so 0 was either a rounded print or another field (not known; which addresses Aram read is not recorded in this repository).
- The cause is not settled. Three candidates, all inferred: (a) this band's forward trim near 0: t of 4 or less turns about 1 W of raw curve into under 0.05; (b) the SWD read saw memory, not the core's data cache: the stock holds a D-cache enable (`0x0802f9ae`: invalidate by set and way, then CCR bit 16) and an I-cache enable (`0x0802f984`); no direct call to either was found, inlined copies weren't searched, and the MPU set-up wasn't traced; with the D-cache on and `0x24016fc0` write-back, a hot line written every 10 ms need never reach memory; (c) the read came from another address or a moment between key-ups. Against "the stock reads nothing keyed": the tick has no TX gate, and the same formula on our firmware read about 1 W at 23-25 W on this unit (tx-meter.md).
- What settles it, receive only on the stock: an SWD read of CCR (`0xE000ED14`, bit 16) and of the trim u16 for the band used; then, keyed with the owner there, reads of `0x24016fc8`, `0x24016fcc`, `0x24016fe0`.

## 3. The stock's reflected and SWR rule (read in code unless marked)
- F < 0.05: as §2, and SWR 1. F under 0.08: no new SWR. F >= 0.08 and F > R: R less 0.1 F if that stays above 0, else R less 0.05 F if above 0, else R as read; SWR = (1 + sqrt(R/F)) / (1 - sqrt(R/F)).
- Then `0x0805cb60` (not read before): on band index 0-5, an SWR from 1 up to under 1.5 is multiplied by 0.8 (0.2 at `0x0805cba8`); then an SWR from 0 to 1 becomes 1. F <= R with R above 0.5: SWR 14.
- Tail (`0x08046866`): cap at 14, under 1 becomes 1; the SWR trim as in protect-trace-3; the trip after 25 results over ts+0x455.
- The SWR shown: a quarter new, three quarters old (+0x24), the bar at 4 x that; on V/UHF the bar is 0 unless ts+0x5a2 = 7 or ts+0x5bd = 4 (`0x0804efee`-`0x0804f008`; roles not known). The mW numbers mode (struct +0x28, inferred: UHSDR's power-meter numbers) shows forward and reflected filtered 0.1 new and 0.9 old, times 1000.

## 4. The law rows 5-9 check
- Stock: shown W = 14.12 x F on HF, 20 W range, with F the curve times the band's forward trim. Ours at scale S (setting 876) shows F x S / 100, F taken the same way (tx-meter.md). So the stock's meter is ours at S = 1412 with the trims imported as the stock holds them.
- Rows 1-2 of tx-meter (rows 5-9 of the TX plan): for each step, tuner W / ours at S = 100 against 14.12. Within 10 %: the stock's law holds and S = 1410 matches the stock. Steady at another ratio: the stock's own meter is off by ratio / 14.12 too (inferred: same F, same factor). Not steady across steps: the curve's shape is wrong, not its scale (as tx-meter row 2 says). The STATUS figures (23-25 W, about 1 W) give about 23: with ours at trim x1, the stock would show 14.12 x its trim factor x 1 W, right only with this band's factor near 1.6-1.8 (t 160-180), 1.6-1.8 times low at t 100. Whether ours had the trims imported is not known (tx-meter.md); the rows settle it.
- SWR: ours and the stock agree only if ours has the 0.8 under 1.5 on bands 0-5 too; whether ours has it is not checked in this job. A tuner SWR beside ours reads higher than the stock's rule by design.

## Docs made out of date (not changed here; the coordinator's)
- `adc-meters.md` § Not followed: `0x0805cb60` is now read (§3). `tx-meter.md` § Cause: "the stock most likely under-reads the same way": the stock shows 14.12 x F, so it does not show the bare curve. `tx-plan.md` § 1, Meter forward scale and Stock's power: same.

## Tool note
- `tools/stock-ana.sh` ran only the first command when given several, as separate arguments or as one string with spaces; one command per run worked.

## Checks
- No code changed: no tests. `git status` clean at the last commit.

## Next
- Coordinator: the §2 SWD reads (receive only first), and whether ours applies `0x0805cb60`'s 0.8.
