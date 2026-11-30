# aprs-rx: APRS and AX.25 packets received on the radio, on its screen and on the link

Brief `docs/briefs/aprs-rx.md`; Opus high, budget 45 calls. Receive only: nothing here keys TX. Running record.

## Items
1. Receive, pure part: `firmware/decrx` mode 5 APRS (after HELL), AFSK 1200 at 12 kHz (the 48 kHz FM tap through both half-band stages; `aprs-modem`'s table found 12 and 48 kHz equal, 12 is a quarter of the cycles). Each good frame: one PACKET record (port 0, flags 0, the frame) and one screen line `SRC>DEST,PATH:info`, cut to 64 characters, unprintable bytes as dots. Test `test_decrx` `t_aprs`: a frame rendered at 48 kHz with 6 dB of de-emphasis twist, twice, through the ring and the half-bands: 2 records, PACKET both ways, the two lines; the cut; the PACKET checks.
   - `test_decrx`'s rate check held `!decrx_rate_ok(5, 12000)` (mode 5 unknown); 5 is now APRS as the brief asks, so it reads `DECRX_MODE_MAX + 1`: the same check, one past the new end.
2. Link: 0x98 PACKET in C (`oproto_packet_check`), Python, web codecs and `docs/protocol.md`; cap bit 15. Vectors: 2 good (plain and compressed position, a used digipeater), 4 bad (short, long, port, flags): C 68 good, 44 bad; web test counts 68 and 40.

3. Fork glue (fork `35fe1d71`): DECODER gains APRS (value 5, after HELL; config id 540 kept, `DECODER_MAX` 5), fed from the FM tap (48 kHz) as DSC VHF is; same TX rule (nothing fed during TX, `ptt_req`, `tx_stop_req`, tune or CAT PTT). A PACKET record goes out as 0x98 through `Pmr171Oproto_PushDecode` (sessions with settings or FT8 on); the line goes to UHSDR's text box. `OP_CAPS` gains bit 15 (`pmr171_oproto_glue.c`, the two defines only: `send-hold` may touch that file, an easy merge). Fork Makefile adds `packet/ax25.c`. No host test of the glue itself (UHSDR types); its pure part is `t_aprs`.
4. Web app (`008a0d2`): `decoders.js` parses PACKET (from, to, path with the H star, info as text, unprintable as dots) and APRS positions, plain (`!`, `=`, `/`, `@`, ambiguity spaces as 0) and compressed; Mic-E not yet. The decoder view lists packets: local time, from, to, path, latitude and longitude, info. `link.js` emits `packet`. The demo, DECODER APRS, pushes a packet every 20 s from `X1DEMO-9` (X1 is no country's prefix), plain and compressed in turn. Tests `web/test/aprs.test.js` (3) and one demo test in `send.test.js`.

## Defaults, limits, cost
- Screen line 64 characters (the text records' length; a guess at what fits the box, not checked on the device). Port 0 and flags 0 on every frame; flags bit 0 (the radio sent it) is for later.
- RAM, estimated: records grow from 232 to 334 bytes (9 of them, +0.9 KiB), a static parsed frame 352 bytes, the APRS demodulator and deframer (504) share the decoders' union. Flash: `ax25.c` about 1.8 KB at `-Os` (`aprs-modem`'s size table) plus about 0.5 KB in decrx. Real figures: the builds' map, below.
- A frame bigger than a client's max payload: the record waits in the queue as a full link does; the web app takes 1024, a 64-byte client would hold it (Next).

## A device run would confirm
1. 144.390 MHz (or the local APRS frequency) in FM, DECODER APRS: lines in the text box, packets in the web app's decoder view with positions.
2. FT8 on as well: no ring overruns (`R.overruns`), both decoding.
3. A key-up with APRS on: nothing fed during TX, decoding back after.

## Checks
- On `008a0d2` before the final run: `test_decrx` ok (APRS 2 of 2 frames), `test_oproto` 68 good, 44 bad, 0 failed; pytest 33 passed; web 48 pass, 0 fail.
- Final run on `008a0d2`, fork `35fe1d71`: `make -C firmware check test` rc 0, 0 FAIL lines; hamlib 33 of 33; pytest 33 passed; panelsim 5/5 scenes, 0 new warnings; web 48 pass, 0 fail.
- Builds: not seen by this job (budget). Started at 12:13 UTC by the same run, one at a time behind the machine-wide lock: run pid 1231432 (`~/Work/pmr171-wt/aprs-rx-job/checks.sh`), summary `~/Work/pmr171-wt/aprs-rx-job/summary2`, logs `build-firmware-pmr171*.log` there. Warnings, layout, EEPROM and pin checks unconfirmed until it ends.

## Next
- First: read `summary2` when pid 1231432 ends; three builds rc 0 with 37 warnings each, or name each new one here.
Mic-E parsing, the station list, a too-big frame dropped for a small client, beacon TX through the TX check, KISS on USB.
