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

# SSTV glue (sstv-glue, 3 Dec 2026)

Brief `docs/briefs/sstv-glue.md`. Branches `sstv-glue` pushed in the fork (2d897f6e) and here (4db5fdd). Brief against code: Hell's send has no fork glue, so the send's model is FT8 and JS8's TX audio hook in `tx_processor.c`.

**Receive** (fork 5d9258c1, here 263ced6): decoder 6 "SSTV" in the DECODER menu, USB only, the mode by VIS. `decrx_open_sstv` takes the 13.6 KB receive from the caller, never the union; the glue takes it and a 4-row ring for the links (5.1 KB) from the mode arena as `ARENA_SSTV`, so the RAM is held only while SSTV is on, and SSTV and FT8, FT4, JS8 or WSPR refuse each other (the second one on stays off until its setting changes). Rows are drawn into the spectrum window as they arrive, at the largest size with the picture's shape, the nearest line and column kept and the rest dropped (no blending), not while a menu is up; the spectrum's redraw holds off while SSTV is on (`Pmr171Dec_Covers`, stubbed in panelsim) and comes back on close. The text line shows "SSTV <mode> <row>/<rows>" every 8 rows.

**Messages** (fork 2d897f6e, here fef8abf): cap bit 26. SSTV_ROW (0xB0, radio) a row's part as the row completes: picture, mode, row, x0, up to 160 RGB565 pixels (two messages a 320-pixel row); a message a main-loop pass, kept while a link is full, the oldest row dropped when 4 wait. Robot 36 is 4.4 KB/s, PD120 5.1 KB/s, inside Bluetooth's 8 KB/s only with the spectrum slow. SSTV_SEND (0xB1, control, a stop free), SSTV_PUT (0xB2, control, a row to send), SSTV_TX (0xB3, radio: state, want, row on air, late). Rows in `docs/protocol.md`. Protocol version not bumped: the coordinator's call. The Python codec lacks them.

**Web** (4db5fdd): `web/sstv.js`: the codec entries, a picture built row by row (a missing row stays black), the IndexedDB store `pmr171-sstv` with a memory fallback, letterbox fit, and the sender (RGB565 rows, 8 ahead of the radio's want). SSTV added to the DECODER names.

**Tests**, all passing on 4db5fdd (host) and 2d897f6e (fork syntax): `test_decrx` `test_sstv_e2e` (Robot 36 at 48 kHz through two half-band stages, 240 of 240 rows, mean error 2.81), `test_oproto` `t_sstv` (18 checks; 0 failed), `test_sstv` all passed, `test_menuwalk` ok, `node --test web/test/` 117 of 117, `sstv.test.js` 7 of them. Fork syntax (`-fsyntax-only` from `make -B -n`): full and RX-only 7 files each, generic 2, clean. Not run: `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx`, the generic image, panelsim, `merge-check.sh`.

**Owner's first receive test**: SSTV on, a Robot 36 and a Martin M1 picture off air or from a phone at the speaker jack; check the picture fills the spectrum window the right way up with true colours (RGB565 byte order on the panel is unchecked), the text line counts rows, the spectrum returns when SSTV is off, FT8 is refused while SSTV is on, and the app gets every row.
## Next
- Item 3, not started: the radio side of SSTV_SEND and SSTV_PUT (an 8-row ring and `sstv_tx` in the arena, a late row sent twice and counted), the encoder as a TX source in `Pmr171Ft8_TxAudio`'s hook only while the operator holds TX in USB with the digital source, never keying itself, unkeying at the end; Crypt on refused with a new "Crypt: no SSTV" through `Pmr171Crypt_ClearRefuse`; RX-only refuses. Until then the radio answers the two messages as unknown. First send test (owner present, dummy load): arm, key by PTT, check the VIS and a Robot 36 picture on a second receiver, a stop and an unkey mid-picture, and the Crypt refusal.
- The web section's page (`sstv-ui.js`, `index.html`: show the picture building, save, PNG download, pick a picture): not written; the session's message hooks need reading first.
- The ARM builds, panelsim and the device runs above; a picture area in the SPI flash after its id is read.

# SSTV send (sstv-send, 3 Dec 2026)

Brief `docs/briefs/sstv-send.md`. Branches `sstv-send` pushed in the fork (ea03ffb5) and here. Items 1 and 2 done, item 3 not started.

**Send on the radio** (fork ea03ffb5; here 9ea9b83, ad8b408): SSTV_SEND arms (decoder 6 must be on: its arena claim holds the encoder and an 8-row ring, 14 KB, taken at the first arm), SSTV_PUT fills the ring (`firmware/sstv/sstv_ring.h`, header only), SSTV_TX goes out on each change and as the arm's answer. The picture goes out through `Pmr171Ft8_TxAudio`'s hook only while the operator holds TX in USB with the digital source; it never keys or unkeys, and after its last row (or a stop) sends silence until TX drops. A row not in when its turn comes is late: the row before goes out again, counted in `late`. Refused: Crypt on ("Crypt: no SSTV", at the arm and while armed or sending), the RX-only image (OPE_RX_ONLY), TX disabled, not USB with the digital source. The operator's PTT goes through the TX check and every protection unchanged. Unkeyed mid-picture: STOPPED. Tests: `test_sstv` all passed (the ring's window, parts in order, a late row repeated and counted; Robot 36 and PD120 rendered through the ring with one row never sent: every row taken, late 1, length as `sstv_total_ms`); `test_oproto` 0 failed (4 new SSTV checks). Fork syntax, full and RX-only, 3 files each, clean; the generic image has none of them.

**Picture page** (5dd8074): `web/sstv-ui.js` and its section: the picture drawn as SSTV_ROW comes (a frame at a time), save as PNG, finished pictures kept in the browser with a PNG and delete each, a picture from the phone or laptop fitted to the mode with black bars, Arm (control) and Stop (one click, no control), the refusals in words. Without cap bit 26 the section says the radio doesn't do SSTV. The demo answers an arm with made-up colour bars as SSTV_ROW and a send that moves a row each 20 ms. Brief against code: `Sender` sent from want to want + 8, past the radio's ring when the app is ahead; it now stops 8 past the row on air (`sstv.js`). `link.js` emits `sstvrow` and `sstvtx`; `O.Cap.SSTV` added. Test: `sstv.test.js` send pacing (Robot 36 and PD120 against a model of the ring: none dropped, none late, each part once).

**Tests on 5dd8074**: `make -s -C firmware check` exit 0; `node --test web/test/` 118 of 118; pytest 35 passed. Fork ea03ffb5 syntax as above. Not run: `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx`, the generic image, panelsim, `merge-check.sh`.

## Next
- Item 3, protocol 1.4, not started (out of calls): the minor to 4 in `OPROTO_MINOR`, `web/oproto.js` VERSION, `pmr171/pmr171/oproto.py`, the doc's title and version line (SAT cap bit 25, SSTV cap bit 26); the Python codec's SAT (0xAA-0xAE) and SSTV (0xB0-0xB3) entries with pytest round trips; `test_one_version`.
- The ARM builds and panelsim above. Owner's receive test as in SSTV glue. First send test, the owner there, dummy load: decoder SSTV, USB, digital source, pick a picture, Arm, key by PTT; a Robot 36 on a second receiver with the VIS; a stop and an unkey mid-picture (STOPPED, silence until unkey); Crypt on refuses ("Crypt: no SSTV"); the RX-only image answers RX_ONLY.
