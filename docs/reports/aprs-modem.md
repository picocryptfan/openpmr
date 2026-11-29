# aprs-modem: our own packet modem, AX.25, KISS and APRS, host-tested

Brief `docs/briefs/aprs-modem.md`, branch `aprs-modem`. Host only: no fork change, no fork build, no device. Written from the public specs (Bell 202, AX.25 2.2, KISS, APRS 1.0); no code from any other project read or copied. No dependencies added.

## Commits and items
- `5c73dec` module `firmware/packet/` (afsk, ax25, kiss, aprs; portable C11, no allocation), tests `firmware/test/test_packet.c`, Makefile targets `packet-table`, `packet-size`. `b054ba9` roadmap item 60 and the three coverage rows point here. Report commits after.
- 1, modem. Bell 202 (1200 Bd, 1200/2200 Hz) and HF 300 Bd at 1600/1800 Hz (the usual HF packet pair, 200 Hz shift, centre 1700 Hz; a different pair is just `afsk_cfg`). Sample rate set at init; 12 and 48 kHz tested. Receive: mix the centre to 0 Hz, 4th-order low pass, an FM discriminator (blind to tone amplitude, so twist only matters in noise), a click limiter, a slicer that tracks both tone levels (so a mistuned pair still slices), a bit clock nudged at each transition, NRZI. Float32: the H743's FPU does it in a cycle and UHSDR hands float32 audio on; sinf, cosf, tanf at init only.
- Fixed before the first commit (found by the clean round trips, 22 to 49 of 50): the level tracker was dragged by the preamble's single bits and by rounding as a signal fades out; it now learns only from the second bit of a run, while the clock is locked, and the discriminator is limited to 2.5x the deviation.
- 2, HDLC and AX.25: flags, stuffing, aborts, NRZI, FCS (CRC-16/X.25, check value `0x906E`); frames built and parsed with SSIDs, 8 digipeaters with the H bit, control, PID, info. Tests: both ways at the longest frame (328 bytes, 8 digis, 256 info with `0x7E` and `0xFF` runs in it), a flipped level refused, an overlong frame refused, bad calls, SSIDs and padding refused.
- 3, KISS: FEND, FESC, TFEND, TFESC; data on port 0 (other ports dropped); TXDELAY, P, SLOTTIME, TXTAIL, FULLDUPLEX kept as settings (defaults 50, 63, 10, 0, 0), p-persistence, the TX delay as a flag count. Tests: escapes at both ends and the middle, each setting, a bad escape and port 1 dropped.
- 4, APRS: positions both ways, uncompressed (1/100 minute) and compressed (base 91), with symbol, `!`, `=`, `/` and `@`; the spec's own examples parse; messages with number, ack, rej and the `{MM}AA` reply form; message ids 1..99999; 32-station table (call, position, symbol, last heard, path), the longest unheard dropped when full; beacon interval as a setting (0 off). Tocall `APZ171` (experimental block) until one is registered.
- 5, docs: roadmap item 60 and the coverage rows "AX.25, KISS TNC", "APRS on air", "IL2P, FX.25" point here.

## Decode table (frames of 500; SNR is signal over noise in 3 kHz; 12 kHz / 48 kHz; "worst" is the worse of the + and - cases)
| 1200 Bd | clean | 15 dB | 12 dB | 9 dB | 6 dB | 3 dB |
|---|---|---|---|---|---|---|
| flat | 500/500 | 500/500 | 500/500 | 461/457 | 6/5 | 0/0 |
| tones ±50 Hz, worst | 500/500 | 500/500 | 500/500 | 458/462 | 2/0 | 0/0 |
| twist +6 dB (de-emphasised) | 500/500 | 427/437 | 14/9 | 0/0 | 0/0 | 0/0 |
| twist -6 dB | 500/500 | 441/451 | 29/22 | 0/0 | 0/0 | 0/0 |
| baud ±1%, worst | 500/500 | 500/500 | 500/500 | 457/461 | 0/1 | 0/0 |
| **300 Bd** | | | | | | |
| flat | 500/500 | 500/500 | 500/500 | 500/500 | 500/500 | 382/366 |
| tones ±20 Hz, worst | 500/500 | 500/500 | 500/500 | 500/500 | 500/500 | 369/350 |
| twist +6 dB | 500/500 | 500/500 | 500/500 | 412/415 | 4/5 | 0/0 |
| twist -6 dB | 500/500 | 500/500 | 500/499 | 421/410 | 3/3 | 0/0 |
| baud ±1%, worst | 500/500 | 500/500 | 500/500 | 500/500 | 500/500 | 342/346 |
- False frames: 0 in every cell; 0 in 10 minutes of noise, 1 minute of silence and 10 minutes of random AFSK at each of the four set-ups (the noise runs are in `make test`; the table is `make -C firmware packet-table`, about 4 minutes).
- Findings: 6 dB of twist costs about 6 dB of SNR (the weak tone sets the error rate; the reference is the flat signal's power). 1200 Bd needs about 13 dB Eb/N0 for 90%: room left. Both are the first things to improve (Next).

## Size, RAM, cycles
- M7 `-Os` text (`make packet-size`): afsk 1930, ax25 1828, kiss 436, aprs 2474, total 6668 bytes, no data; tanf, sinf, cosf from libm at init on top.
- RAM: a receive channel 504 bytes (demodulator 160, deframer 344); transmit 56 plus 475 for the line levels of the longest frame with a 500 ms preamble at 1200 Bd; KISS decoder 360; station list 3968 (32 x 124); one parsed frame 352.
- Host (x86-64, -O2): 15 to 21 ns, 29 to 41 TSC cycles a sample. A guess for the M7: under 100 cycles a sample, about 1% of 480 MHz at 48 kHz.

## How the glue should feed it
- UHSDR's FM path: `AudioDriver_DemodFM` runs at `IQ_SAMPLE_RATE`, 48 kHz (`uhsdr_board_config.h`), and writes float32 audio to `adb.a_buffer[0]`; FM is not decimated; the demodulator de-emphasises (a one-pole low pass), so the modem sees twist, which it tolerates. Feed `a_buffer[0]` right after the demodulator, before the squelch mute, at 48 kHz, or decimate by 4 to 12 kHz for a quarter of the cycles (same results above). The SSB path is decimated to 12 kHz (`ads.decimated_freq`): feed that for 300 Bd.
- Open: if VHF/UHF FM audio on this radio comes from the BK4819 rather than the IQ path, the glue takes it from the codec instead; the modem only needs the rate.
- Transmit: `afsk_mod_render` into the TX audio path in place of the microphone, keyed by the KISS channel access (`kiss_may_send` each slot time, `afsk_demod_dcd` as busy); the TX bound stays with txpolicy.

## Screen and web app
- Screen: the station list (call, distance and bearing from our GPS, symbol, age, path), the last message and its ack state, beacon on or off with its interval. Web app: the map with symbols and tracks, the full list, message threads with retries, the settings, KISS over the LAN and USB.
- IL2P and FX.25 (later): Reed-Solomon FEC, roughly 2 to 3 dB more margin; FX.25 stays readable by plain AX.25 stations; IL2P adds scrambling and a shorter header.

## Checks on `b054ba9`
- `make -C firmware check test` passed (packet units 0 failed, packet 0 failed; si5351 and flash store skipped, no `uhsdr/` in this worktree); `make hamlib` 33 of 33; pytest in `pmr171/` 28 passed.

## A device run would confirm
1. A packet from a local digipeater decoded through the FM path, and the real twist and level. 2. Our beacon on aprs.fi through an iGate (needs the owner there and an OK for the key-up). 3. 300 Bd on HF SSB through the 12 kHz path.

## Next
- The fork glue: audio in at the FM demodulator and the 12 kHz SSB path, audio out on TX, KISS on USB, Bluetooth and the LAN, the screen. Then the modem: a twist equaliser or a two-tone correlator; Mic-E parsing (common on handhelds); message retries.
