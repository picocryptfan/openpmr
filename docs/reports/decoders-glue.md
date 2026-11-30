# decoders-glue: NavTex, DSC and Feld Hell receive on the radio

Running record; Opus high, budget 50 calls. Receive only: nothing here keys TX.

## Items
1. Pure part, `firmware/decrx` (this repo): the tap's ring (8192 floats, a block that doesn't fit dropped whole and counted), a 19-tap half-band (decimation by 2, one stage 24 to 12 kHz, two 48 to 12), the decoders under one mode, their callbacks packed as DECODE records (a queue of 8, the rest dropped and counted) and a character callback for the screen. Test `test_decrx`: ring order, wrap, whole-block drop; DC and 1 kHz pass, 10.5 kHz at 24 kHz under -40 dB; the rates each mode takes; NavTex and DSC records checked by `oproto_decode_check`; Feld Hell rendered at 24 kHz, fed through the ring and the half-band: 35 columns of "HI HI", consecutive records.
2. DECODE 0x94 made real: `firmware/oproto` (`oproto_decode_check`), the Python codec, 5 good and 6 bad vectors (C test 61 good, 35 bad), `docs/protocol.md` row, web test counts 61 and 31.

## Next
Fork glue: menu DECODER (id 540), taps in `audio_driver.c` (USB and FM), main-loop drain, screen text box, link push.
