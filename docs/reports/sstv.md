# SSTV core: send and receive on the host (sstv-core, 3 Dec 2026)

Brief `docs/briefs/sstv-core.md`; coverage row "SSTV receive and send", roadmap 66. Commits: send 8601def; receive ec33aa1, fixed in 1ed0f6b (ec33aa1 alone does not build: `idle` used before its declaration). Fork untouched.

**API** (`firmware/sstv/sstv.h`, C11, float, no allocation). Send: `sstv_tx_init(tx, mode, fs, amp, rate, src, user)`, then `sstv_tx_render(tx, out, max)` until 0; `src(user, row, rgb565, width)` is asked for each row once, as it is needed, so the picture never sits in RAM; the phase is continuous; no key-up. Receive: `sstv_rx_init(rx, 12000, row_cb, user)`, then `sstv_rx_feed(rx, x, n)` with blocks of any size; `row_cb(user, mode, row, rgb565, width)` gets each row once it's complete; `rx->mode` is the picture in progress, with counters `vis_bad`, `pictures`, `aborted` and `rate_est` (the sender's clock against ours).

**Modes and source**: Martin M1 (VIS 44), Scottie S1 (60), Robot 36 (8), PD120 (95; 640 wide, dropped with `-DSSTV_MAXW=320`). Built from the published VIS layout and line timings, quoted in the comment at the top of `sstv.c`; Robot 36 and PD120 colour is BT.601 studio-range YUV. No code from other SSTV programs. Receive: 1700 Hz mix, a 63-tap 700 Hz low-pass, the phase step as frequency, 8 bits per sample in a ring; the VIS is read in 1 ms steps; each sync is found by its trailing edge (so the VIS stop bit before the first sync can't pull it early), and a least-squares line through the syncs gives the line time (slant), with outliers more than 2 ms off dropped.

**Tests** (`test_sstv`, all passing on 1ed0f6b): `test_vis` (VIS bytes AC 3C 88 5F, 13 header tones per mode), `test_pixels`, `test_total` (sent length against the published line time times the lines plus 910 ms VIS and Scottie's 9 ms start sync: M1 +0.074 ms, S1 +0.013, R36 +0.083, PD120 +0.043; each row asked for once; no phase step), `test_parity` (a bad parity bit refused, `vis_bad` 1 and no rows; the same VIS with good parity taken), `test_roundtrip` (16 runs: 4 modes by 4 cases, every row back in each). The worst channel's mean error (0..255) for clean / 10 dB in 3 kHz / clock +0.1 % / -0.2 %, and the largest slant left:

| mode | clean | 10 dB | +0.1 % | -0.2 % | slant px |
|---|---|---|---|---|---|
| Martin M1 | 0.67 | 14.21 | 0.74 | 0.70 | 0.07 |
| Scottie S1 | 1.49 | 14.92 | 1.47 | 1.53 | 0.35 |
| Robot 36 | 5.54 | 32.52 | 5.22 | 5.25 | 0.24 |
| PD120 | 1.88 | 34.03 | 1.87 | 1.94 | 0.40 |

Limits (reasons in the test's header): clean and clock cases 3 (RGB modes) and 8 (YUV modes, whose colour is shared by two rows, so edges smear); 10 dB at 20 and 45, about 1.3 times the measured values; slant at most 0.5 px. `make -s -C firmware check`: cores compile clean, on 1ed0f6b.

**RAM and CPU**: `struct sstv_rx` 13,592 B (ring 8 KB, the line buffer: one 683 ms line at 12 kHz, never the picture; 4 channel lines 2.5 KB; one RGB565 row 1.3 KB; filter 1.3 KB). `struct sstv_tx` 3,912 B, plus 1.3 KB of stack on a Robot line pair. With `SSTV_MAXW=320` the rx is about 11.7 KB. CPU (my estimate, not measured on the radio): about 130 multiply-adds, an `atan2f` and a rotator step per sample, about 5 M cycles a second at 12 kHz, 3 % of a 168 MHz M4; folding the symmetric filter halves its share. Send is a `sinf` per sample.

**Plan (item 3)**. Radio glue: SSTV as a mode in `decrx` at `DECRX_FS_SSB`; its 13.6 KB would be the biggest member of decrx's union, so it may want an arena slot instead. Rows go to the ST7789V through spidma as they arrive (M1 and S1: 256 rows on 240 lines, so drop or blend 16; PD120 scaled by half), and to the SPI flash as a picture slot (320 x 256 x 2 = 160 KB). That needs a new flash region in memmap, the coordinator's call, since this job leaves the store's format alone. Send: a stored slot as `src`, rendered into the TX audio the way Hell's send goes out, with the key-up done by the owner under the TX policy and every protection. Web app: list, get, put and delete picture slots over the protocol, a row (640 B) per message; the phone turns PNG or JPEG into 320 x 256 RGB565 and shows received pictures. Cost on the radio: about 14 KB of RAM while SSTV is on and about 3 % of the CPU.

## Next
- Glue and screen (above); picture slots in flash; the protocol messages and the web app's picture page.
- Start a picture with no VIS (a mode chosen by hand, or found from the line time) and catch a new VIS during a picture; more modes (Martin M2, Scottie S2 and DX, Robot 72, PD90, PD180).
- Below 10 dB: average the phase step over a pixel (a complex ring, twice the RAM) or a narrower filter for the slow modes.

# SSTV glue (sstv-glue, 3 Dec 2026, in progress)

Brief `docs/briefs/sstv-glue.md`. Hell's send has no fork glue (the brief's model for the TX source): the send follows FT8 and JS8's TX audio hook in `tx_processor.c` instead.

**Receive** (item 1, fork FORK1, main MAIN1): decoder 6 "SSTV" in the DECODER menu, USB only, auto mode by VIS. `decrx_open_sstv` takes the 13.6 KB receive from the caller, never the union: the glue takes it, with a 4-row ring for the links (5.1 KB), from the mode arena as `ARENA_SSTV`, so it is held only while SSTV is on, and SSTV and FT8, FT4, JS8 or WSPR refuse each other (the second one on fails until its setting changes). Rows are drawn into the spectrum window as they arrive, at the largest size with the picture's shape, the nearest line and column kept and the rest dropped (no blending; M1 256 rows into the window's height); the spectrum's redraw holds off while SSTV is on (`Pmr171Dec_Covers`, stubbed in panelsim) and comes back on close. The text line shows "SSTV <mode> <row>/<rows>" every 8 rows. Not drawn while a menu is up. Test: `test_decrx` `test_sstv_e2e` (Robot 36 at 48 kHz through two half-band stages: 240 of 240 rows, mean error 2.81).

Next: item 2 (protocol and web), item 3 (send).
