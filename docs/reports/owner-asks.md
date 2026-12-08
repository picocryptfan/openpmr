# owner-asks: report

Brief `docs/briefs/owner-asks.md`. Branch `owner-asks` in both repositories (main from 6cb3bc32, fork from 40e15d1b).

- **Item 2, start-frequency table** (main, commit below): FT8 70 cm row 432.174 MHz USB, span 420-450 MHz (the owner). Sources, now in a comment over `um_dial_rows`: JS8 18.104 and 50.318, JS8Call's `FrequencyList.cpp` lines 34 and 38. SSTV ITU 1 80 m: IARU Region 1 HF band plan (2021/06 PDF) gives the image centre of activity as 3735 kHz, not 3733: the row now says 3735 (no source gave 3733). SSTV ITU 2 3.845 and 7.171: ARRL band plan page. DSC HF dials: distress channels 2187.5, 4207.5, 6312, 8414.5, 12577, 16804.5 kHz from de.wikipedia "Digital Selective Calling" (en.wikipedia lists only 2187.5 and 8414.5; navcen.uscg.gov did not answer); 1700 Hz centre from `dsc_cfg_hf` in firmware/dsc/dsc.c (decrx calls it). No row removed. Test: test_uimodes 504 checks, 0 failed (new checks: FT8 70 cm 432.174 USB, SSTV ITU 1 3735; the 70 cm check fails without the row by construction, not run that way).

## Next
- Item 3, then item 1.
