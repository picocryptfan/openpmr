# cat-spectrum: CAT 0x39 answers with a spectrum frame, 0x44 with a channel summary

Brief: `docs/briefs/cat-spectrum.md`. Branch `cat-spectrum` here (from `44c62b6`) and in the fork (from `pmr171` at `f32e2e24`, cw-cat merged). No device, no flashing. Written 29 Nov 2026 UTC.

## Commits
- Here: `edfe429` (items 1, 2, 4, 5's table), report commits.
- Fork: `59fc77d3` (items 3, 4 and 5 in the glue), `92172c62` (the source split: the first build failed, below).

## Items
1. `firmware/cat`: `spectrum_enable` gone; `spectrum_read(out[512])` copies the current frame (false or NULL: no reply). `cat_spectrum_frame`: USB, RS-232 and every port but Bluetooth A5x4, 00, 39, 512 points, CRC-16/CCITT-FALSE high, low over the 514 bytes from the 00 (520 bytes); Bluetooth 7Ex4 and point i = v[i x 512 / 80] (84). The stock's 0x39 handler (`0x0804d338`) checks only the port byte, no TX state: ours replies in TX too. `cat_spectrum_centre` rotates the 512 points so the carrier sits on point 256 and fills the DC bin and its neighbours. `cat_proto.h` note rewritten; the parser's 7E default is 80 (was 160). Test `t_spectrum_reply` (fails on the base: the functions don't exist): both layouts byte for byte from a ramp, an independent bitwise CRC, the picking at points 0, 1, 40, 78, 79, no reply without a callback or with none yet, the port of each reply, a reply in TX, the centring with an offset and without.
2. `pmr171/protocol.py`: LEN 0 + 0x39 read as the 520-byte frame (`Frame(0x39, 512 points, crc_ok)`, a stale tail gives crc_ok False and keeps the data), 7E frames 80 points only; `radio.py` takes both as spectrum. Tests `test_spectrum_usb_frame`, `test_spectrum_bt_frame` (same ramp, split feed).
4. 0x44: n = clamp(d0 << 8 | d1, 0, 999), `chan_summary` hook, `chan_summary_wire` in `firmware/channel`: 0-1 n, 6-9 RX Hz, 10-13 TX Hz (BE), 14 RX mode, zeros elsewhere; LEN 0x1D. Test: the layout from channel 42, 1000 and 65535 give 999, no hook or a short request no reply.
5. `cat_span_hz`: code c gives 48 kHz >> c (0 48 kHz ... 5 1.5 kHz, the stock's order); 0x22 passes the code (clamped 0-5) to `set_level`. Test: each code's span and its pass-through.

3. Fork: `UiSpectrum_Pmr171Bins` (`ui_spectrum.c`, under `PMR171_BOARD`) makes 512 bytes from `sd.FFT_AVGData` in the scope's display order. `Pmr171Spectrum_Read(out, points)` (`pmr171_cat_glue.h`) is the source oproto-usb's push can reuse: any rate, 1-512 points picked from the 512, never waits. At magnify 0 it centres the 48 kHz span with `cat_spectrum_centre`: carrier at 256 - translate x 512 / 48000, DC at bin 255, filled only while the IF is translated. With no translate, DC sits on the carrier and is left alone. 0x39 goes through `spectrum_read`, 0x44 through `chan_summary_wire`. Each 0x22 code 0-5 sets `sd.magnify` and then `UiDriver_SpectrumChangeLayoutParameters`, as UHSDR's menu does.
5. Span: 0x22 sets it (`CAT_SPAN`). hamlib-check found the wire code is 5 - the manual's code, and that ours passes the wire code through as the stock does. Kept: code c is 48 kHz >> c, the same as UHSDR's magnify c, so the 48 kHz span is code 0, centred, with no 12 kHz offset.

## Brief against the code
- TX: the stock's 0x39 handler (`0x0804d338`, read with stock-ana) checks only the port byte, so ours replies in TX as well.
- The first fork build failed: `cat_dispatch.h` in `ui_spectrum.c` pulls in `<stdbool.h>`, which changes the type of that file's `bool` (2 errors). Fixed in `92172c62`: the CAT parts moved into the glue.

## Scale chosen
- The scope's own pixel scale: `display_offset + log10(avg) x db_scale`, with `db_scale`'s downscale gain (scope width / FFT bins) taken back out, rounded and clamped to 0-255. spectrum-trace found the stock's array display-scaled, beside `FFT_AVGData`, but not whether it is pixels or dB (medium-low). I chose UHSDR's own scope values because the bytes then follow what the screen draws, including its sliding floor. A device run would show whether the stock software expects dB steps.
- Rotating the full span wraps the band edge around: those points are the far side of the IQ band, past the anti-alias roll-off.

## Checks (fork `92172c62`, here `edfe429`, the report after)
- `make -C firmware check test`: rc 0, 0 FAIL, every suite passed, flash store 10/10. `make -C firmware hamlib`: 33/33 passed (6 answers differ from the radio, as before). `pytest -q` in `pmr171/`: 30 passed (28 before). panelsim 5/5 scenes, 0 new warnings. An earlier panelsim run, while the broken fork build was in place, gave 2/5.
- `both`: 5 and 38 warnings. `firmware-pmr171`: rc 0, 37 warnings (37 at the base, none new); layout, EEPROM and pins ok (44 of 44), saicheck 15/15, flash guard 59/59. `firmware-pmr171-negtest`: 5 pin problems, as wanted. `firmware-pmr171-boot`: 4 warnings, 11 of 11 pins, no flash writer. `tools/pinmap/check.py`: 84/85 OVI40 pins (pass), IDR reads 4/4.

## A device run would confirm
1. The stock PC software over USB-C draws a spectrum that moves with the band. PanCAT shows its CRC check passing.
2. 0x22 codes 0-5 give 48 kHz down to 1.5 kHz on the screen, and code 0 has the carrier in the middle with no DC spike.
3. 0x44 for a stored channel against the channel screen. Bytes 2-5 and 15-25 stay zero until a trace names them.

## Next
None for this brief. Open, for later jobs: 0x0B d16 (span) still reports 0, and the Bluetooth layout waits for a driver. The coordinator merges the fork's `cat-spectrum` first.
