# js8-rx: JS8 receive on the radio (in progress)

Brief `docs/briefs/js8-rx.md`. Branch `js8-rx` in both repositories. Host load average 8-13 through the job (another build): every host time here is inflated.

1. Feed, clock, slices: `js8_decode_step` (firmware/js8) searches 4 spectrogram rows a slice, then tries 1 candidate a slice, as FT8; `js8_decode` is it in one go. Test `test_sliced` (test_js8): each of Normal, Fast, Turbo, Slow decodes the same as whole (4, 4, 4, 3 of 4 at -10 dB). Longest host slices, loaded: search 3-12 ms, a candidate 4-29 ms; an idle host gives FT8 0.7 ms and 1.4 ms for the same work. At ft8-fixes' 15x the M7's are likely 10-30 ms a search slice and up to about 40 ms a candidate (31 LDPC iterations of tanhf and atanhf): over the 20 ms aim; the device's slice count (FT8_STATE's slice_cycles, JS8's while JS8 is on) settles it. Fork glue `pmr171_js8_glue.c`: the FT8 glue's tap, ring, level, arena and clock (RTC, GPS or the link's FT8_CLOCK); no feed and no slice while TX is on or coming; the tap's rate cut to 12 kHz by whole factors.
2. Mode setting: config id 523 (FT8 setting) now 0 off, 1 FT8, 2 FT4, 3 JS8, 4 JS8 FAST, 5 JS8 TURBO, 6 JS8 SLOW; default off. The callsign and grid are FT8's (ids 525-530), read when JS8 opens.
3. Word list: headroom on `build/uhsdr/fw-i40h7-pmr171-rx.elf` (image O's ELF was not in build/flash): text+data 759 712 B of the 1 179 648 B app region, 419 936 B free. The radio's tables carry JSC's first 10 800 words (by JS8Call's order, the most common first): 66 801 B of text, 157 767 B of tables with both indexes (M7 -Os); JS8 code 11 220 B. About 170 KB in all, so about 250 KB stays free. A word past the list shows as "?" on the radio; the frame's 12 characters go to the link as heard.

Next: see the end.
