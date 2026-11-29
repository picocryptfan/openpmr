# cat-fix: `firmware/cat` answers as the stock's handler does

Brief: `docs/briefs/cat-fix.md`. Image: the SWD backup from 0x20000, linked at 0x08020000; every address below is in that image. No device, no builds of the fork.

## Commits
- this file's first commit: item 1 findings.

## Item 1: trace (static reading of the stock image)
- 0x0B builder `0x08052fb8`: LEN 0x1B, 24 data bytes, the same order as `cat_status.c` (high for the order and encoding, medium for the meaning of the flags):
  d0 TX flag (`S`+0xaf); d1, d2 modes through a switch on the internal mode; d3-6, d7-10 VFO frequencies, big-endian (`0x0803bb84`, 4 bytes each), their source picked by `0x0804ec90`; d11 the result of `0x0804ec90` (on-channel, guess); d12 1 if `0x0804fd50`, else 2 if `0x0804ee60`, else 0 (NR/NB); d13, d14 RIT, XIT as int16 + 60; d15 filter (`+0x10e`); d16 span (`+0xbfd`); d17 a word / 10 by multiply-shift (0xCCCCCCCD, >>35): it truncates, where ours rounds `(mV+50)/100` (medium: the word's unit isn't traced); d18-20 RTC hours, minutes, seconds (`0x0806e05c`, binary format); d21 bit 0 `+0x45a`, bit 1 `+0x59d`, bit 2 `+0x59e`, bit 3 `+0x59f`, bit 4 when `+0x143` is 1, bit 5 when `+0x128` is NOT 1 (inverted test); d22 meter & 0x7F, bit 7 set from the TX flag (so "meter is PO" is the TX state, not a separate setting); d23 second meter & 0x3F, bits 6-7 from `+0xbb`.
  Not changed here (the brief's fixes don't name it): d17 truncation, for the next job.
- Remap `0x080945e0` (high): it switches on CMD 1-8 before the LEN check. 0x01 d0 1 -> 2, other -> none; 0x02 d0 0/1/2 -> 3/4/5, other -> slot unchanged (none); 0x05 d0 1 -> 6, other -> none; 0x07 d0 0/1 -> 0/1, other -> slot unchanged (none); 0x08 -> 7 with d0 clamped to 5..48 into `+0x11b`. Others: LEN > 0x69 -> none, else queued as is. d0 is read whether or not the frame has data.
- Reply modes at the epilogue `0x08058b02`: r4 0 echo, 1 built reply, 2 none (high, from handlers 0-7 and 0x0B).
- 0x00 (handler `0x08057c1e`): always keys (`0x08094308`), stores 0 or 2 at a state byte +0x1c by another flag, reply LEN 4 CMD 07 d0 0. No session test. High. Ours replied as PTT(0) and never keyed.
- 0x07 d0 1 (handler 1, `0x08057c5e`): if the session halfword `+0x64` is 1, calls `0x080579ac` and echoes; else unkeys (`0x08094370`) and replies 07 01. High.
- 0x06 (handler `0x08057ca2`): sets the reply buffer's LEN byte to 4, then echo: so the echo is sent as 9 bytes. High.
- 0x1D (`0x08058054`): ignored when `+0x5d` is set; d0 <= 11 selects band d0-1 (0 wraps to 255), d0 >= 12 selects band d0 (12-17 and above, unchecked); echo. High.
- 0x2D (`0x0805850e`): LEN 5, d0 = meter & 0x7F with bit 7 TX, d1 = meter2 & 0x3F with `+0xbb` in bits 6-7: the same two bytes as 0x0B d22, d23. High.
- 0x53 (`0x0805890a`): one byte, the model identity `+0x5a2`. High.
- 0x54 (`0x08058920`): d0 0 -> reply 54 00 r (r = `+0x5bd`, the region setting: 0 ALL, 1-3 ITU 1-3, 4 AIR per `docs/hardware-reference.md`); d0 non-zero -> sets `+0x5bd` from d1 clamped by `0x0804d6d2`; the reply after the set not read (medium).
- 0x66 (`0x08058aaa`): LEN 8: model identity, then the 32-bit value of `0x0806d88c` big-endian (kept at `+0x5b8`). High for the layout.
- 0x67 (`0x08058ae8`): `+0x5a2` = d0 clamped to 0-7 (`0x0804d6d2(v, 0, 7)`), echo. What it switches in the stock: the model identity (variant B), which picks the model tables and wirings, the brand-name menu entry and, with `+0x5bd`, the PA gain the BK4819 PA write uses (`docs/reports/bk4819.md`).

## Next
Items 2-6: the dispatcher rewrite and its tests.
