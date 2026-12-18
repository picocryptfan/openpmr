# cat-fix: `firmware/cat` answers as the stock's handler does

Brief: `docs/briefs/cat-fix.md`. Image: the SWD backup from 0x20000, linked at 0x08020000; every address is in that image. No device, no fork changes, no builds of the fork.

## Commits
- `d42f42e` report, item 1; `612ff65` firmware/cat: echo, remaps, band table, new replies, CRC on 0x09, addresses, tests; `e07357b` host notes for 0x00/0x01; the commit holding this file: report.

## Item 1: trace (static reading)
- 0x0B builder `0x08052fb8` against `cat_status.c`: same 24 bytes in the same order (high for order and encoding). d0 TX flag; d1, d2 modes; d3-10 VFO A, B big-endian; d11 `0x0804ec90` (on-channel, guess); d12 1 / 2 / 0 by `0x0804fd50` / `0x0804ee60` (NR/NB); d13, d14 RIT/XIT +60; d15 filter; d16 span; d17 a word / 10 by multiply-shift, so it truncates where ours rounds `(mV+50)/100` (medium: unit not traced); d18-20 RTC h/m/s; d21 bits 0-3 four flags, bit 4 when `+0x143` is 1, bit 5 when `+0x128` is NOT 1 (inverted test); d22 meter & 0x7F with bit 7 = the TX flag; d23 meter2 & 0x3F, bits 6-7 `+0xbb`. Not changed (no fix names it): d17, for the next job.
- Remap `0x080945e0` (high): CMD 1-8 switched before the LEN test. 0x01 d0 1 -> 2 (no code: echo), else none; 0x02 0/1/2 -> 3/4/5, else none; 0x05 1 -> 6, else none; 0x07 0/1 -> 0/1, else none; 0x08 -> 7, d0 clamped 5..48. Others: LEN > 0x69 none, else as is.
- Epilogue `0x08058b02`: mode 0 echo, 1 built reply, 2 none (high).
- 0x00 (`0x08057c1e`): always keys (`0x08094308`), replies 07 00 (high). Ours replied and never keyed: now keys through `set_ptt`.
- 0x07 d0 1 (`0x08057c5e`): unkeys (`0x08094370`), replies 07 01; echo instead when the session word `+0x64` is 1 (high). 0x06 (`0x08057ca2`): echo (high).
- 0x1D (`0x08058054`): d0 <= 11 -> band d0-1 (0 wraps), d0 >= 12 -> band d0; when `+0x5d` is set, nothing set but still echoed (`0x08058b38`) (high).
- 0x2D (`0x0805850e`): 2 bytes, the same as 0x0B d22, d23 (high). 0x53: the model identity `+0x5a2` (high). 0x66: identity, then the 32-bit value of `0x0806d88c` big-endian (high; the stock appears to send the chip's unique ID word 0, read in the code: cat-0x66-uid; ours sends a tick on purpose). 0x54: d0 0 -> 54 00 r, r = region `+0x5bd` (0 ALL, 1-3 ITU, 4 AIR); else sets it from d1, clamped (high), reply after a set medium.
- 0x67 (`0x08058ae8`): identity = d0 clamped 0-7, echo (high). What the stock switches with it: the model identity ("variant B") picks its model tables and wirings, the brand-name menu entry, and with `+0x5bd` the PA gain of the BK4819 PA write (`docs/reports/bk4819.md`).
- Not traced (budget): 0x2E, 0x39, 0x44, 0x55-0x64; in Next.

## Fixes (all in `612ff65`, tests in `firmware/test/test_cat.c`)
1. Echo (fix 1): every echo command sends the request back, fresh CRC, its own length (the stock's stale length not copied); no-handler commands and 0x68, 0x6A-0xFF echo; 0x69 and LEN > 0x69 get none. Tests `t_echo`, the updated 0x77 case in `t_dispatch` (it was "ignored").
2. Remaps (fix 2) in `remap()`; 0x00 and 0x07 key and unkey only through `ops->set_ptt`. Test `t_remap` (each remap, both arms).
3. Bands (fix 3): `cat_band_from_wire(model, n)`, a row table keyed by `enum cat_model` (from the board); PMR-171 1-11 -> 0-10, 12-13 -> 12-13, others ignored (default I chose: the stock also passes 14-17 through; those have no receive row). TBR-119 and Q900 copy the PMR-171's rows (the shared image's handler doesn't read the model). Ignored in TX via the new `in_tx` hook (NULL: the last CAT key request), still echoed. Test `t_band` (edges per model, TX block).
4. Replies (fix 4): 0x2D (`fill_meter`, else 0x0B's d22, d23), 0x53, 0x54, 0x66 (new `tick` hook), 0x67. 0x67 and 0x54 change only bytes in `cat_ctx` that are reported back: model tables stay keyed by `board_model` (`cat_ctx_set_model`), and 0x54 never reaches the TX policy. Test `t_replies`.
5. Addresses (fix 5) in `cat_proto.h`, `cat_dispatch.h`, `cat_dispatch.c`; the parser's split-frame and LEN handling said in `cat_proto.h` (fix 6).
6. Found by the bad-CRC test (`t_badcrc_port` failed first: a 0x09 with a bad CRC got through): the parser skipped the CRC for 0x09. The stock checks every CRC (cat-trace); now ours does too. `t_txpolicy`: a key over CAT, refused with TX lock on and outside the hardware bound, keyed inside it. `t_badcrc_port` also checks each reply goes out on its frame's own interface.
- Host (`e07357b`): `pmr171/protocol.py` notes said 0x00 "replies as PTT(0)"; it keys TX. Comments only.

## For the fork glue
- `set_band` now gets the stock band index (0 160 m ... 10 6 m, 12 2 m, 13 70 cm): map it to UHSDR's band ids. Set `in_tx` (TX state), `tick`, and call `cat_ctx_set_model` with the board's model.
- Levels with a likely UHSDR equivalent (guess, UHSDR not read here): RF gain, AGC, NR/NB, RIT/XIT, squelch, CW sidetone, key speed (0x08, guess), split and VFO; SPK_VOL, MIC_GAIN, POWER_LEVEL are wired already.
- The `enum cat_iface` numbers differ from the stock's ports (uart-trace); one shared parser means two links' bytes must not interleave.

## Defaults I chose
- 0x04 and 0x02 d0 1/2: no reply (the stock's 16-bit reply depends on a state we don't keep). 0x44, 0x50, 0x55-0x59, 0x60-0x64: no reply until traced. 0x0C echoes before powering off. 0x54's region starts at 3 (the stock default); identity starts at 6 (guess: PMR-171).

## Checks
`make -C firmware check test` exit 0 (test_cat 109 checks, every suite passed) on `612ff65`; `pytest -q` in `pmr171/` 18 passed on `e07357b`; both again on the report commit.

## Next
Trace 0x2E (`0x0804a8c4`), 0x39 (`0x0804d338`), 0x44 (`0x0804e0d4`), 0x55-0x64 (`0x08058970`, `0x08058a36`) and 0x04's reply; decide d17 rounding; owner: should 0x54 ever set our region (TX policy), today it doesn't.
