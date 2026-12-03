# WeFax core: weather fax receive on the host (wefax-core, 3 Dec 2026)

Brief `docs/briefs/wefax-core.md`; coverage row "WeFax, weather fax", roadmap 78. Commits: receive core and tests 72e1971; line time kept on the picture's bar a52245d; mid-broadcast tests 85dfbf0. Fork and `firmware/sstv` untouched.

**API** (`firmware/wefax/wefax.h`, C11, float, no allocation): `wefax_rx_init(rx, 12000, lpm, width, row_cb, user)` (lpm 60, 90, 120 or 240, set by the caller as on any fax set; width up to `WEFAX_MAXW`, 1809 by default), then `wefax_rx_feed(rx, x, n)` with blocks of any size. `row_cb(user, row, grey, width)` gets each picture line once (0 black, 255 white); one line is held, never the picture. Out: `state`, `lock` (phasing or the picture's bar), `ioc` (576, 288, 0 unknown), `offset_hz`, `rate_est`, `line_start`, counters `starts`, `stops`, `pictures`.

**Parameters and source**: the published WMO radio-facsimile parameters as listed in the NOAA marine radiofacsimile schedules (quoted at the top of `wefax_rx.c`): 1900 Hz centre, black 1500, white 2300; start tone 300 Hz (IOC 576) or 675 Hz (IOC 288); 30 s of phasing; stop tone 450 Hz, then black. Our convention, to check on a real broadcast: phasing is black with a white pulse 5 % of the line, and the line starts at its leading edge. No code from other fax programs.

**How**: 1900 Hz mix, 63-tap 1 kHz low-pass, phase step as frequency; Goertzel filters on that frequency in 250 ms windows find the tones (2 s for a start tone, acted on when it ends; 1 s of stop tone ends the picture); the start tone's mean frequency is the tuning offset, or the phasing lines' black without one. Each line (or line-long chunk before a lock) is profiled in 600 bins; the strongest 5 % bar gives a line start from its two half-level crossings. Lock: 8 phasing lines in a row, or 20 lines with a consistent bar (tuned in mid-picture). A least-squares fit X = a + L j + d (d on picture-bar points only) keeps the line time true through the whole chart, so the slant goes, while d keeps the picture's bar from moving a phasing-set line start.

**Tests** (`test_wefax`, all passing on 85dfbf0; `test_sstv` passes; `make -s -C firmware check`: cores compile clean). Encoder is test-only. Init refusals (2); `test_absent`: 30 s of noise, no tones, no rows, no lock; a broadcast with phasing but no tones, no start or stop found. `test_broadcast` (12 runs, 120 rows each, start tone, phasing, stop tone): every row once, grey error, line start and slant, starts/stops/pictures 1, IOC, offset within 5 Hz, rate within 0.02 %. `test_midbroadcast` (4 runs): 12 s of phasing only, and mid-picture with no phasing (rows from line 20 on). Limits (reasons in the test): grey 2 clean, 28 (1809) and 11 (320) at 10 dB, about 1.3 times measured; line start and slant 1 px clean (the bar is read from 3-pixel bins), half at 320, 2 px at 10 dB.

| case (width 1809 unless said) | grey err | start px | slant px |
|---|---|---|---|
| clean 120 / 60 / 90 / 240 lpm | 0.56 / 0.34 / 0.49 / 1.04 | +0.09 / +0.08 / +0.19 / +0.05 | -0.21 / -0.34 / -0.40 / -0.34 |
| 10 dB in 3 kHz (1809 / 320) | 21.23 / 8.11 | +0.21 / +0.02 | +0.24 / +0.00 |
| clock +0.1 % / -0.2 % | 0.52 / 0.59 | +0.21 / +0.21 | +0.00 / +0.01 |
| offset +60 / -100 Hz (found +60.0 / -100.0) | 0.55 / 0.65 | +0.06 / +0.18 | -0.17 / +0.00 |
| IOC 288 (905 wide) / screen 320 | 0.48 / 0.51 | -0.04 / -0.00 | -0.05 / -0.00 |
| mid-phasing / +0.1 % and +60 Hz (found +62.3) | 0.99 / 0.71 | +0.21 / +0.22 | +0.67 / +0.27 |
| mid-picture / -0.2 % | 0.56 / 1.37 | -0.01 / -0.11 | -0.12 / +0.19 |

**RAM and CPU**: `struct wefax_rx` 7,000 B (1,809 B line, 3.6 KB profile, 1.3 KB filter); 5,512 B with `WEFAX_MAXW=320`. CPU (estimate, not measured on the radio): 126 multiply-adds, an `atan2f`, a rotator step and 3 Goertzel steps per sample, about 5 M cycles a second at 12 kHz, 3 % of a 168 MHz M4 (half the filter's share if folded); the bar search is 2 per second.

**Plan (item 3)**. Radio glue: WeFax as a decoder in `decrx` beside SSTV at `DECRX_FS_SSB`, lpm (default 120) a setting; at 7 KB it wants an arena slot like SSTV. One decoder at 1809 wide; the glue box-averages each line to 320 for the screen and keeps one line in 5.65, so the chart's shape holds and about 1,350 lines fit 240 screen rows, drawn through spidma as they come. Web app: each 1809-byte line streamed over the protocol as it arrives (3.6 KB/s at 120 lpm; 4-bit packing halves it), saved as PNG with the station and time; a schedule list (station, frequency, time, lpm, IOC) the operator enters, which tunes the radio over the control protocol at the set time. Cost on the radio: about 7 KB while WeFax is on, 3 % of the CPU.

## Next
- Check the phasing pulse's place and the dead-sector bar against a real broadcast (needs the radio on a fax station; the owner's call when).
- Radio glue and screen; protocol messages for lines and the web app's fax page and schedules.
- Lines a minute found from the phasing pulse spacing; a picture with no bar and no phasing tuned in mid-way does not lock (lines would need the operator's tap on the edge). 1 to 3 lines of stop tone come out before the stop is confirmed; the 1900 Hz discriminator matches SSTV's 1700 Hz one in shape, and a shared `fmdisc` piece out of `sstv/` would serve both (sstv-glue's call).

# WeFax glue (wefax-glue, 3 Dec 2026)

Brief `docs/briefs/wefax-glue.md`. Branches `wefax-glue` pushed in the fork (dcb27fd4) and here. Brief against code: the core takes no IOC, so the menu's IOC sets the line width (1809 at 576, 905 at 288).

**Receive** (fork 80532aab; here 62afd11): decoder 7 "WEFAX" in the DECODER menu, USB, `decrx_open_wefax` with the core's RAM from the caller; the glue takes it and a 4-line link ring (10.6 KB) from the mode arena as `ARENA_WEFAX`, so SSTV, FT8, FT4, JS8 and WSPR refuse it and it them. Menu WEFAX LPM (60, 90, 120, 240; 120) and WEFAX IOC (576, 288; 576), store rows 660-661; a change opens the decoder again. Each line box-averaged to the spectrum window's width (320 at most), one line kept in width/320 (5.65 at IOC 576), drawn from the top and over the oldest when full; the text line shows "WEFAX lpm IOC state lines" on a change and each 16 lines. Tests: `test_decrx` ok (new `test_wefax_open`: refusals, each lpm, both widths, 24 and 48 kHz, silence draws nothing), `test_menuwalk` ok (rows 660-661), `test_arena` ok.

**Messages** (fork dcb27fd4; here 14b9c73, doc 3c19b6d): cap bit 27. WEFAX_LINE (0xB4, radio): picture, line, width, x0, grey 4 bits a pixel, 640 pixels a part (a 1809 line is three, 905 bytes): about 1.9 KB/s at 120 lpm, 3.7 at 240, inside Bluetooth's 8 KB/s (a byte a pixel would be 7.3 at 240). WEFAX_STATE (0xB5): state (waiting, phasing, receiving, stopped), lpm, IOC, offset 0.1 Hz, lines; on a change and each 16 lines. 1.4 entry added beside proto-14's. `test_oproto` 0 failed (`t_wefax`, 17 checks).

**Fax page** (bf13173): `web/wefax.js`, `web/wefax-ui.js`, its section: the chart line by line (a missing line black), PNG named with the station and UTC time, lpm and IOC set through the WEFAX LPM and WEFAX IOC items by label, the schedule (station, kHz, UTC, lpm, IOC) in localStorage with Tune and, while the page is open with control, a tune at each entry's minute (rx_hz by STATE_SET, then lpm and IOC). Without cap bit 27 it says the radio doesn't send fax. Demo: DECODER set to WeFax pushes a made-up 120-line chart. `wefax.test.js` 3 tests (decode through the codec, state, schedule).

**Tests on bf13173**: node 123 of 123 (after the 4-bit round-trip case was corrected); `make -s -C firmware check` exit 0. Fork syntax (`-fsyntax-only` from `make -B -n`): full and RX-only 6 files each, generic 3, clean. Not run: `tools/build-uhsdr.sh firmware-pmr171`, `firmware-pmr171-rx`, the generic image, panelsim, `merge-check.sh`.

## Next
- The ARM builds and panelsim (panelsim may need stubs for `pmr171_wefax_lpm`, `_ioc` if it compiles the menu). The owner's receive test: DECODER WEFAX, USB 1.9 kHz below a fax station's listed frequency; the chart on the screen, the state line, the app's chart and PNG, FT8 refused while it's on.
- The Python codec's WEFAX_LINE and WEFAX_STATE entries; the shared `fmdisc` discriminator out of `sstv/` and `wefax/`; WEFAX_STATE at HELLO; the core's double-precision fit costs soft-float on the M4 (not measured).
