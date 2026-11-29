# cat-spectrum: CAT 0x39 answers with a spectrum frame, 0x44 with a channel summary

Brief: `docs/briefs/cat-spectrum.md`. Branch `cat-spectrum` here (from `44c62b6`) and in the fork (from `pmr171` at `f32e2e24`, cw-cat merged). No device, no flashing. Written 29 Nov 2026 UTC.

## Commits
- Here: `edfe429` (items 1, 2, 4, 5's table), report commits.
- Fork: not yet.

## Items
1. `firmware/cat`: `spectrum_enable` gone; `spectrum_read(out[512])` copies the current frame (false or NULL: no reply). `cat_spectrum_frame`: USB, RS-232 and every port but Bluetooth A5x4, 00, 39, 512 points, CRC-16/CCITT-FALSE high, low over the 514 bytes from the 00 (520 bytes); Bluetooth 7Ex4 and point i = v[i x 512 / 80] (84). The stock's 0x39 handler (`0x0804d338`) checks only the port byte, no TX state: ours replies in TX too. `cat_spectrum_centre` rotates the 512 points so the carrier sits on point 256 and fills the DC bin and its neighbours. `cat_proto.h` note rewritten; the parser's 7E default is 80 (was 160). Test `t_spectrum_reply` (fails on the base: the functions don't exist): both layouts byte for byte from a ramp, an independent bitwise CRC, the picking at points 0, 1, 40, 78, 79, no reply without a callback or with none yet, the port of each reply, a reply in TX, the centring with an offset and without.
2. `pmr171/protocol.py`: LEN 0 + 0x39 read as the 520-byte frame (`Frame(0x39, 512 points, crc_ok)`, a stale tail gives crc_ok False and keeps the data), 7E frames 80 points only; `radio.py` takes both as spectrum. Tests `test_spectrum_usb_frame`, `test_spectrum_bt_frame` (same ramp, split feed).
4. 0x44: n = clamp(d0 << 8 | d1, 0, 999), `chan_summary` hook, `chan_summary_wire` in `firmware/channel`: 0-1 n, 6-9 RX Hz, 10-13 TX Hz (BE), 14 RX mode, zeros elsewhere; LEN 0x1D. Test: the layout from channel 42, 1000 and 65535 give 999, no hook or a short request no reply.
5. `cat_span_hz`: code c gives 48 kHz >> c (0 48 kHz ... 5 1.5 kHz, the stock's order); 0x22 passes the code (clamped 0-5) to `set_level`. Test: each code's span and its pass-through.

## Next
Fork glue: `spectrum_read` from `sd.FFT_AVGData`, 0x22 on `sd.magnify`, `chan_summary`; then builds and checks.
