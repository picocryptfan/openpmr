# ft8-rx: FT8 and FT4 decoding on the radio, shown on the link and the web app

Brief `docs/briefs/ft8-rx.md`. Branch `ft8-rx` in both repositories, from master e98d9dc and the fork's 942c56dc. Running record: kept current as the job goes.

## Items

- 2. The audio feed, host part: `firmware/ft8/fx_ring.{h,c}`, one writer (the audio interrupt, a copy only) and one reader (the main loop), 8192 floats (680 ms at 12 kHz); a block that doesn't fit is dropped whole and counted, never waited for; each pop gives the local time of its first sample. `fx_level` brings the audio to 0.05 RMS over about 2 s for the spectrogram's dB scale. Test `test_fxring`: wrap over 200 blocks of mixed sizes, the first sample's time, overrun dropped and counted at once with the data kept, the exact rest still fitting, a block over the ring refused, the level.
- 3. The sliced decode: `fx_decode_step(e, max_cand)`: the first slice is ft8_lib's candidate search alone, each next one tries up to `max_cand` candidates; `fx_decode` is the same with no bound. Test in `test_ft8`: the same slot decoded whole and in slices of 4 gives the same list (text, Hz, dt, SNR). Host: whole 35 ms, the search 14.8 ms, any later slice under 3 ms.
- 6. The protocol, host part: FT8_LIST (0x90, pushed, in parts), FT8_CTL (0x91), FT8_STATE (0x92), FT8_CLOCK (0x93), capability bit 13; test `t_ft8` in `test_oproto`.

## Next

The fork glue (arena in SRAM, the tap, the main loop, the menu item, the oproto glue), the builds, the web view, docs/protocol.md.
