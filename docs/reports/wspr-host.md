# wspr-host: WSPR encode and decode, host-built and tested

Brief `docs/briefs/wspr-host.md`, branch `wspr-host` from master b33d9bd. Host only: no fork, no device, no ARM build. Code commit 3223821 (`firmware/wspr/`, `firmware/test/test_wspr.c`, Makefile: `test_wspr` in `test`, `$(WSPR)` in `check`, `make -C firmware wspr-table`).

1. Encoder (`wspr_enc.c`): type 1 call, 4-character grid and dBm to the 162 symbols; `wspr_tones` gives the four tones, centre + (k - 1.5) x 1.4648 Hz. test_wspr: "K1ABC FN42 37" matches WSJT-X's published `wsprcode` vector symbol for symbol (sync parity too); lower case taken; 9 bad calls, 6 bad grids, 7 bad powers refused; pack, unpack and Fano on clean symbols for 8 calls.
2. Decoder, our own code, licence the project's (GPLv3-compatible; nothing copied, so no `third_party/`): it follows the layout of K1JT's wsprd (WSJT-X, GPLv3) and Phil Karn's Fano algorithm. 12 kHz audio mixed down from 1500 Hz, two FIR stages 8:1 and 4:1 to a 375 Hz complex baseband stored as int16; averaged 512-point spectra, 7-bin smoothing, peaks over 1400-1600 Hz (32 at most); coarse sync per peak on an 11-bin half-symbol spectrogram; fine sync on whole symbols (lag, then frequency, twice); soft symbols scaled to rms 50; Fano (delta 60, 3000 cycles a bit, Gaussian metric table, bias 0.45); dedupe; hits sorted by frequency with SNR, Hz and dt.
3. Arena bytes: 214 572 B (209.5 KiB) of the 256 KiB, `wspr_rx_bytes()`, checked against the arena's high-water: the window 171 000 B (42 750 complex int16, 114 s) and the decode's scratch 43 572 B (FFT, twiddles, spectra, the 14.5 KB coarse spectrogram, an 8 KB tone table, 3.3 KB of Fano nodes). It holds the arena alone: an FT8 claim is refused while WSPR has it (tested), as is an arena too small (and it's released).
4. Decode test (`wspr-table`, 5 slots of 4 signals a cell, white noise at 12 kHz, 1415-1600 Hz, dt -0.5 to +1.5 s, SNR in 2500 Hz):

| SNR dB | -34 | -32 | -30 | -28 | -26 to -20 |
|---|---|---|---|---|---|
| decoded | 0/20 | 0/20 | 2/20 | 19/20 | 20/20 each |

   Half decoded at about -29.1 dB (WSJT-X's wsprd: about -28 single pass, -31 with its deeper search). SNR estimate within 0.2 dB on average, dt within 0.05 s, no false decodes in the table or in noise alone. Host time (x86-64, -O2) 0.25 s a slot with 4 signals, 0.1 s on noise alone; a guess for the M7: 2 to 5 s, inside the 6 s between the window's end and the next even minute.
5. Slot timing: slots start on even UTC minutes + 1 s from `fx_clock` (`wspr_utc(local, offset)`, tested from a GPS offset); `wspr_slot_poll` gives RX at the even minute (the window opens 1 s before the slot to catch early senders, for 114 s) and TX at + 1 s when the beacon is due, dropped if over 1 s late; jumps over 20 ms are followed without firing. Audio up to 1.5 s late is zero-filled and still decoded; later waits for the next slot (tested). Beacon settings `wspr_beacon_set(every 1-30 slots, share 0-100 %)`: off by default; share picked per slot by a hash of the slot number, 20 % gave 18-22 % of 10 000 (tested).

Checks on ef48dd6 (code as 3223821): `make -s -C firmware check test` after the merge-check lock: cores compile clean, every suite 0 failed (test_wspr 79 passed); the run was cut by its 580 s timeout after si5351 on a loaded machine, so the recipe's last 10 lines (flash store to send glue rx) ran next, from `make -n test`, all 0 failed.

Next: type 2 and 3 messages (compound calls, 6-character grids); a drift search and a second pass (subtract and retry) for -30 to -31 dB; the fork glue (audio feed into `wspr_rx_feed`, the arena at boot); the screen; the beacon's TX through the TX check (`firmware/txpolicy/`); the web app; an M7 timing of the decode.
