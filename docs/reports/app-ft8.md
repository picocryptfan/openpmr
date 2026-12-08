# app-ft8: the FT8 tile (app series 3)

Main `06808935`, fork `58e6ec28` (branch `app-ft8` in both). Brief: `docs/briefs/app-ft8.md`.

- **What it does**: FT8 (tile 11, `UA_K_FT8`) closes the apps, sets the mode to FT8 (the last FT8 or FT4 picked) and tunes to the band's FT8 dial (`uk_ft8_dial`, WSJT-X's, by `uk_bands` index). The mode's own FT8 screen opens as it does for a mode change. While sending or tuning the tile says "Not while sending or tuning" and stays on the apps. FT8 ends at the apps (MENU held) or a mode change (`ft8_back` in the apps glue's poll, held while sending). Then: tuned in FT8, nothing put back. Otherwise MENU puts back the mode and the dial, and a mode change keeps the mode picked but puts back the dial (`ua_ft8_end`).
- **Reused**: `Pmr171ModeKey_Now/_Set` (the MODE list's own mode set), the FT8 screen, its open and close in `pmr171_uimodes_glue.c`, and the WSPR dial's pattern. Nothing drawn is new.
- **Defaults I chose**: 70 cm has no FT8 dial (a guess: its use varies), so the tile leaves the frequency there. 2 m is 144.174 MHz. A frequency in no band keeps its dial.
- **Tests**: `test_uiapps` gained `test_ft8` (11 checks: tile, MENU, knob, digit, and 8 return cases). `test_uikeys` gained 2 FT8 dial checks. Both fail to build before the change (`UA_K_FT8`, `uk_ft8_dial` missing). The apps loop skips FT8, which opens no view of ours, and `test_ft8` covers it. Before the full run: test_uiapps 22,749 checks, 0 failed; uikeys 12,746, 0 failed.
- **Panelsim**: no new scene. The tile opens the existing `ft8` screen, which `ft8`, `ft8apps` and `ft8exit` already cover.
- **Checks** (one chain on main `06808935`, fork `58e6ec28`): build rc 0, 36 warnings (base 36), flash guard 59/59, layout, legacy and EEPROM checks ok. Bank 1 has 81,436 B free, above the 65,536 B floor. ELF `/home/user/Work/pmr171-open-source/build/flash/app-ft8-58e6ec28.elf` (exists, 9,271,236 B). Panelsim rc 0, 81/81 scenes pass. `make -C firmware check test` rc 0, with no test reporting a failure.
- **Finding**: the BAND list's 2 m and 70 cm rows (`uk_bands` hz 145.000 and 433.000 MHz) are not FT8 dials, though `docs/screen-plan.md` §3 says BAND in FT8 lists each band's FT8 frequency. That is for a later job.
- **Next tiles** (what exists, rough size):
  - TEXT: the CW, RTTY and PSK31 text screen exists (`uimodes` `UM_H_TEXT`, `pmr171_cwtext_glue.c` 548 lines). It's the FT8 job's pattern again (set the last text mode and its screen opens). Small, about 100 lines.
  - A-CALL: the `UK_A_AUTOCALL` key action and `UM_MSG_AUTOCALL` exist, and `cwtext` sends CW. It needs stored texts, an editor and `tx-enable`. Medium, 300-500 lines.
  - APRS: `firmware/packet` (ax25, kiss, beacon, 520 lines), `pmr171_aprs_glue.c` (406) and GPS parsing exist. Still needed: station and message lists, distance and bearing. Medium-large, 500-800 lines.
  - HFSS: `firmware/hop` (hop, hopsync, hoprun, 930 lines) and `pmr171_hop_glue.c` (218) exist. A status view (hop set, key id, sync, time source) is small to medium, 200-300 lines.
  - MUSIC: UHSDR's `usbh_msc` is in the Makefile but there's no file system or player in our code. Large: FatFs, a decoder and a file list.
  - DMR: only channel and CAT fields name it. No module check or DMR path. Large, and it needs the module on the radio.
- **For the owner on the radio**: 1. On 40 m LSB (e.g. 7.150), open Apps, then FT8: the FT8 screen comes up on 7.074 USB. 2. Hold MENU: the apps open, and the radio is back on 7.150 LSB. 3. Repeat, tune in FT8, then hold MENU: it stays where you tuned. 4. Repeat, pick CW on the MODE key: CW on 7.150. 5. Try it in channel mode.
