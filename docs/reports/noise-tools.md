# noise-tools report (roadmap 14)

Branches `noise-tools` here (last code commit 50a04bf) and in the fork (bf6df7fd), both pushed. 3 Dec 2026 02:01 UTC.

1. **NB** (fork 73f07889, main 0ba9c5f): UHSDR's live blanker is its LPC one, now `drivers/pmr171/pmr171_nb.c`, with a pulse count `pmr171_nb_pulses` and a time constant `pmr171_nb_tc_ms`. `test_nb` PASS (8 rows checked, 16 checks; tone at 700 Hz and speech-shaped noise, 12 kHz, 3 s, setting 10). Over the tone: ignition 262 of 300 found, error 7.2 -> -1.7 dB; power line 82/90, -4.3 -> -14.3 dB; fence 3/3 (4 counted), -8.1 -> -34.9 dB; clean tone 1 false pulse, unchanged. Over speech noise: ignition 262/300, 7.9 -> -0.7 dB; power line 81/90, -3.6 -> -12.6 dB; fence 3/3, -7.4 -> -44.3 dB; clean 0 false. The aim was 9 in 10 found and 10 dB; ignition and power line fall short, so their checks are floors (85 %, 8 dB) that only stop it getting worse. A 200 ms time constant adds false pulses (83 on clean speech): the default stays 0, as UHSDR.
2. **NR choice** (fork bf6df7fd, main 50a04bf): UHSDR's leaky LMS NR moved to `pmr171_lmsnr.c` and built (`USE_LEAKY_LMS` was off: the PMR-171 and the stock have only the spectral NR, so the stock's "underwater" NR at 160 is the spectral one, alpha 0.959). One NR runs at a time, the stored choice rules. UHSDR's menu set the LMS gain and leak with integer division (always 0): fixed. `test_lmsnr` PASS (4 rows; tone in white noise, SNR -4.3 dB in): UHSDR's gain 100: +12.0 dB, floor spread 5.5 -> 6.1 dB; gain 50: +15.0 dB, 5.5 -> 5.5 dB (no added burble); leak 0.3: +15.0 dB. Default now gain 50. Spread = the frame-to-frame standard deviation of each noise bin in dB; white noise is about 5.6.
3. Manual notch width, PEAK rename: not started (Next).

noise-tools-2 (in progress): NB at every filter width, fork a873576a, main 27ba094, test_nb PASS (48 rows). Next: manual notch rows 648+, PEAK rename, protocol 1.3.
4. Rows (fork bf6df7fd): 563 NR type, 0 spectral (default) or 1 LMS; 564 LMS gain, two_mu in millionths, 1-1000, default 50; 565 NB time constant, 0-1000 ms, default 0. New ids only, no store format change, 553 untouched; `EEPROM_FIRST_UNUSED` 566, the uiapps static assert follows. Not per mode yet.

Tests on main 50a04bf with fork bf6df7fd: test_nb PASS, test_lmsnr PASS, test_menuwalk ok. **Not run**: the build lock (`flock -w 590`) timed out at 02:00 UTC, so the ARM build, the layout check, free flash bytes, panelsim and `make check test` were not run. Turning on `USE_LEAKY_LMS` builds UHSDR code (menu items, `ts.enable_leaky_LMS`) never built for this target before: the ARM build is the first thing to check.

Listen for (the owner, by ear): with NR on in SSB, the spectral NR (type 0) at 160 and at 100: a gurgling, underwater floor and smeared word endings; then the LMS NR (type 1, gain 50): the hiss should drop with a steady floor and no burble, a tone or voice a little thinner. NB: the pulse count should climb with ignition or fence noise and sit still on a quiet band.

## Next
- Run the checks above on these commits (ARM RX build, `check-pmr171-layout.sh`, panelsim, `make -s -C firmware check test`); fix any build error from `USE_LEAKY_LMS`.
- The NB only runs on 12 kHz NR frames (`sampleRateDecim == 12000`): with wider filters it never runs, a likely cause of "seems to do nothing". Guess, not traced: the missed 1 in 8 pulses fall where the search starts 13 samples into each 128-sample frame.
- The NB count and NR type in the open protocol's state (additive), and on the DSP panel with a panelsim scene; per-mode copies of rows 563-565; the UHSDR menu's LMS on/off item is now overridden by row 563.
- A host test of the spectral NR (needs a CMSIS cfft stand-in) with the same SNR and spread figures; WDSP's EMNR (Warren Pratt, GPLv3) is the outside candidate if the spectral one stays watery.
- Item 3: a width for the manual notch (`AudioDriver_CalcBandstop`) with depth and width tests; PEAK renamed as a CW tone filter that follows the pitch.
- The crypt-keys job may also take id 563: whoever merges second renumbers.
