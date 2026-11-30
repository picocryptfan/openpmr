# decoders-glue: NavTex, DSC and Feld Hell receive on the radio

Running record; Opus high, budget 50 calls. Receive only: nothing here keys TX.

## Items
1. Pure part, `firmware/decrx` (this repo): the tap's ring (8192 floats, a block that doesn't fit dropped whole and counted), a 19-tap half-band (decimation by 2, one stage 24 to 12 kHz, two 48 to 12), the decoders under one mode, their callbacks packed as DECODE records (a queue of 8, the rest dropped and counted) and a character callback for the screen. Test `test_decrx`: ring order, wrap, whole-block drop; DC and 1 kHz pass, 10.5 kHz at 24 kHz under -40 dB; the rates each mode takes; NavTex and DSC records checked by `oproto_decode_check`; Feld Hell rendered at 24 kHz, fed through the ring and the half-band: 35 columns of "HI HI", consecutive records.
2. DECODE 0x94 made real: `firmware/oproto` (`oproto_decode_check`), the Python codec, 5 good and 6 bad vectors (C test 61 good, 35 bad), `docs/protocol.md` row, web test counts 61 and 31.

3. Fork glue (fork `84a9371e`, `5f286600`, `fc5fa535`): DECODER in the PMR-171 SET menu (OFF, NAVTEX, DSC HF, DSC VHF, HELL), id 540, `EEPROM_FIRST_UNUSED` 541 (ft8-tx's 524-539: the coordinator resolves the clash at the merge); the link reaches it by the menu walk. `pmr171_dec_glue.c`: a USB tap beside FT8's (12 or 24 kHz) and an FM tap (`adb.a_buffer[1]` after the FM scaling, before AGC, 48 kHz), copy only; the main loop drains at most 1024 samples a pass, feeds only in RX with the demod the mode wants, drops what waited during TX, `ptt_req`, `tx_stop_req`, tune or CAT PTT; one DECODE a pass to sessions with settings or FT8 on; characters to UHSDR's text box. No host test for the glue itself (UHSDR types); its pure part is `decrx`.
4. FT8 on too: both run. Each decoder is a short per-sample loop and FT8's slices are already bounded; the taps are separate copies.

## Defaults, limits, cost
- Text records up to 64 characters or a line end; Hell 16 columns (about 0.9 s); a part-filled record goes after 500 ms; queue 8, more dropped and counted (not on the link yet).
- Feld Hell: columns to the link only, no screen strip (budget). All SSB decoders in USB only; no centre, invert or slant settings in the menu yet.
- Fork Makefile: `-iquote firmware/fsk`, so our `fsk.h` wins over FreeDV's `drivers/freedv/fsk.h` (FreeDV's files find theirs first, in their own folder).
- RAM: ring 32 KiB, decrx state about 2.2 KiB, glue 1 KiB. CPU: not measured on the device; the half-band is 10 multiplies an output.
- Warnings: 37 in all three builds, no new ones.

## A device run would confirm
1. NavTex on 518 kHz, dial 517.000 USB, DECODER NAVTEX: text in the box; DECODE kinds 1, 0, 2 on the link.
2. DSC on 2187.5 kHz, dial 2186.0 USB, DSC HF: a call line on screen and kind 3.
3. Channel 70 in FM, DSC VHF: a call line; no ring overruns with FT8 also on.
4. A key-up with a decoder on: nothing fed during TX, decoding back after.

## Checks (here 09a161e plus this report, fork fc5fa535)
- `make -C firmware check test` exit 0, no FAIL lines; `test_decrx` ok; oproto vectors 61 good, 35 bad, 0 failed.
- pytest 33 passed; hamlib 33 of 33 passed; decoders-table exit 0; panelsim 5/5 scenes, 0 new warnings.
- `node --test web/test/`: 35 pass, 2 fail ("every good vector both ways", "every bad channel payload is refused with its error"): `web/oproto.js` has no 0x94 yet (the second is likely the 6 DECODE bad vectors read as an unknown type; not confirmed). Left to a web job, as the brief keeps `web/` out.
- Builds: firmware-pmr171 rc=0, -rx rc=0, -negtest rc=0, each warnings=37 errors=0; layout ok, EEPROM checks ok.

## Next
A web job: DECODE in `web/oproto.js` and a view. Then the device run above, NavTex invert and centres in the menu, a Hell strip on screen.
