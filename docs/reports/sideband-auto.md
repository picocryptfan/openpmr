# sideband-auto: the recommended sideband for each band and mode by default

Branch `sideband-auto` from master 642cfbdf. The owner, 21 Dec 2026: "Set the side band automatically for the default or recommended side band for each band and mode." Code: 9df84075.

## 1. What the firmware did (master 642cfbdf)
- SSB voice: a band with nothing in its band memory starts in `uk_band_mode` (`firmware/uikeys/uikeys.c:347`; rows at 330-340, comment `uikeys.h:121`): LSB below 10 MHz, USB above, USB on 60 m (5.25-5.45 MHz), FM on 2 m and 70 cm, AM on the air band. Used by `pmr171_uikeys_glue.c:202` (comment at `pmr171_uikeys_glue.h:55`). After that, UHSDR's band memory keeps the mode last used on each band.
- UHSDR's LSB/USB auto select (`ui_menu.c:607`, `AUTO_LSB_USB_ON`; default `AUTO_LSB_USB_60M`, `ui_configuration.h:115`): `RadioManagement_SSB_AutoSideBand` and the DIGI enable (`radio_management.c:2166`) set the side by frequency. The PMR-171 glue undoes it for DIGI: the CAT mode set (`pmr171_cat_glue.c:228`) and the channel list (`pmr171_chanui_glue.c:64`) put back the side they found ("sideband-free" rounds 6 and 7).
- Digital modes: RTTY, PSK, plain DIGI and FreeDV keep their side in `ts.digi_lsb`; FT8, FT4, JS8, WSPR, Olivia, NavTex, DSC on HF, Feld Hell, SSTV and WeFax keep it in the demod (`uk_sb_kind`). Each started on USB until the user's first pick (`sb_start`, `pmr171_modekey_glue.c:115`), except SSTV, which started on LSB at the 3845, 3735 and 7171 kHz dials (#72, the owner, 17 Dec 2026) and USB elsewhere.
- Decoder rows (`firmware/uimodes/uimodes.c:425-449`): each digital mode's start dial per band, with a side column (USB everywhere but SSTV on 80 and 40 m, FM for APRS and DSC on VHF).
- The user's pick: `sb_mem`, a byte per mode (RAM), kept over power off in settings 992-994 (`uk_sb_keep`). Any side seen by `Pmr171ModeKey_Now` that differs from SSTV's start side was noted as the pick, so a mode's USB start was noted as a USB "pick" the first time it was looked at. A pick wins on every band.
- CW: no side (round 5). AM, FM, APRS: none.
- The brief gives `pmr171_uikeys_glue.h:55` under `firmware/uikeys/`; it is under `uhsdr/mchf-eclipse/drivers/pmr171/`.

## 2. The recommended side
| Mode | Side | Source |
|---|---|---|
| SSB voice | LSB below 10 MHz, USB from 10 MHz up; USB on 60 m | IARU Region 1 HF band plan (2021/06 PDF, Notes, "Sideband usage": "Below 10 MHz lower sideband (LSB) is recommended, and above 10 MHz use upper sideband (USB). The exception to this is on the 5 MHz band where USB is recommended."); Wikipedia "60-meter band": channelized USB is mandatory in the US |
| SSTV | as SSB voice | The R1 plan puts the image centres (3735, 7165, 14230, 21340, 28680 kHz) in the all-mode voice segments; no source names SSTV's side. Matches #72's LSB dials |
| FT8, FT4, JS8, WSPR, Olivia | USB on every band | WSJT-X 2.7 user guide: "WSJT-X uses upper sideband mode for both transmitting and receiving" (JS8 and Olivia: no source fetched; USB as before, as their dial rows) |
| PSK31 | USB on every band | Wikipedia "PSK31": "operators generally use upper sideband (USB), even on frequencies below 10 MHz" |
| FreeDV | USB on every band | freedv-gui user manual: "FreeDV has standardized on upper sideband for RADE, regardless of the location in the band" |
| RTTY | USB, as before | No source I could fetch names RTTY's side (the fldigi help page refused; ARRL's RTTY page and Wikipedia don't say). Question 1 |
| Plain DIGI, NavTex, DSC on HF, Feld Hell, WeFax | USB | No band plan source; kept as before (receive-only utility modes, and DIGI is the sound card's own mode) |
| CW, AM, FM, APRS | none | |
- Region: the R1 plan is the only band plan fetched. The 10 MHz split and 60 m USB don't depend on the radio's region setting as far as the sources go; Region 2 and 3 plans weren't fetched (not known whether any differs). So the table has no region key.

## 3. What changed (9df84075)
- One table, `uk_sb_rows` in `firmware/uikeys/uikeys.c`: rows of (modes as a bit per `uk_mode`, band lo-hi, side), first match wins. `uk_sb_rec(mode, hz)` gives the table's side (-1 for none); `uk_sb_side(mem, mode, hz)` gives the user's pick where there is one, else the table's.
- `uk_band_mode` takes SSB's side from the table; its three SSB rows went (same results).
- A mode change (`Pmr171ModeKey_Set`): FT8 and the other demod-side modes start on `uk_sb_side` at the start dial; RTTY, PSK, DIGI and FreeDV (`sb_start`, also from `Pmr171ModeKey_DigiStart` on a band change, the A/B swap, CAT and the channel list) the same at the dial. The table's start side is not noted as a pick (#72's `sb_auto`, now for every mode), so it never ends up saved as one.
- A band change (`UiDriver_SelectBandMemory`, new `Pmr171ModeKey_BandDemod`): in a demod-side mode (FT8, SSTV, ...) the new band's side is the mode's (pick, else table), not the SSB side the band memory holds. Before, the band memory's side was used and then noted as the user's pick. Plain SSB still takes the band memory's mode.
- Behaviour that moves: SSTV now starts on LSB anywhere below 10 MHz but 60 m (was USB away from #72's three dials); a band change in FT8 and the like keeps their side; a start side is no longer saved as a pick. Everything else starts where it did, because the table's data rows are USB.

## 4. Tests (on 9df84075, host binaries this change touches)
- test_modekey_glue ok (0 failed), test_modeset_glue ok (0 failed), test_uikeys 11124/0, test_uikeys_rxonly 11124/0.
- New: the table pinned (SSB and SSTV on each side of 10 MHz and the 60 m edges, each data mode on every band, the modes with no side, every mode with a side has a row, `uk_band_mode` agrees); `uk_sb_side` with and without a pick; the start not noted, a later pick kept on another band; `BandDemod` for SSTV, FT8, AM and plain SSB.
- With the two `sb_auto` lines cut from the glue: test_modekey_glue 2 fail, test_modeset_glue 5 fail.
- Four old checks held the old rule (a USB start noted as the user's pick: `sb_mem == 1`): changed to "no pick" (`test_modekey_glue.c:207`, `test_modeset_glue.c:160, 163, 203`). The side they check is unchanged.
- Firmware build: not run. Another job's merge check (`tools/merge-check.sh`) ran from before 14:18 UTC to at least 14:26 UTC, past this job's call budget, so `tools/build-uhsdr.sh firmware-pmr171` on 9df84075 is left to the coordinator: text, data and bss are not known.

## 5. Review fixes (sideband-auto-2, 65bfcc2e; review-239's findings)
- Finding 1, a frequency jump in SSTV across 10 MHz: keypad entry calls `band_to` with jump on; CAT's frequency set and the link's STATE_SET reach it through `Pmr171UiKeys_TuneBand` (checked by grep: the review's reading holds). `band_to` now takes the mode heard before the move (`Pmr171ModeKey_Now`) and puts the kept demod on that mode's side at the frequency asked for (new `Pmr171ModeKey_SideAt`: the user's pick, else the table's, not noted as a pick). Was: the old side kept, then noted as SSTV's pick.
- Finding 2, the VFO A/B swap: `RadioManagement_ToggleVfoAB` runs VFO B's demod through `Pmr171ModeKey_BandDemod` at VFO B's dial, before `ts.digital_mode` changes, so FT8, SSTV and the like keep their own side (pick, else table) and no pick is noted. Plain SSB still takes VFO B's side.
- Finding 3, the old 10 MHz rule: on the PMR-171, `RadioManagement_SSB_AutoSideBand` returns the table's voice side (`Pmr171ModeKey_SsbSide`: USB on 60 m under "ON" and "60M" alike), and the channel glue's `set_mode` applies a stored LSB or USB whatever the auto-select. Left as the setting's own rule: under the auto-select, UHSDR's MODE step offers plain SSB only on the table's side (the mode keys' LSB and USB are not gated). Not changed or checked: `RadioManagement_CalculateCWSidebandMode`'s menu and start-up callers; whether UHSDR's 60 m band holds 5.450000 MHz (the auto side no longer reads the band).
- Low 4, DIGI starts reading the old dial: `sb_start` takes the dial, and `Set` passes the dial it moves to. No change in behaviour today (the DIGI-kind rows are USB on every band), so no test can fail without it. Same class, left: a jump that keeps DIGI starts it (`band_modes`' `DigiStart`) at the band memory's dial, not the frequency typed.
- Low 5, ids 992-994 from builds before #239 acting as picks: not changed. An old false pick can't be told from a real one (the old builds wrote no marker); whether any unit holds one is not known: reading ids 992-994 on a unit that ran a pre-#239 build would settle it.
- Tests on 65bfcc2e: test_modeset_glue ok (0 failed), test_modekey_glue ok (0 failed), test_pttwait 0 failed, test_txc_glue ok, test_vupower ok (the other tests cut from `radio_management.c`). New checks in test_modeset_glue: `band_to` and `Pmr171UiKeys_TuneBand` in SSTV across 10 MHz both ways, a band memory left in USB, LSB or FM, and a pick kept; plain SSB kept on a jump; the A/B swap in FT8 (a pick kept) and SSTV; the auto-select's side and `set_mode` under it. Before the fix: 14 of them failed. The test now cuts the real `band_to`, `Pmr171UiKeys_TuneBand` and `RadioManagement_SSB_AutoSideBand` out of the sources (its 10 MHz stub went). test_modekey_glue's `sb_start` calls pass the dial (the new argument only).
- Firmware build: not run (left to the coordinator).
- Radio rows for the coordinator: (4) SSTV on 14.230 MHz, type 3.845 MHz: LSB; back to 14.230: USB; (5) FT8 on 20 m, VFO B on 20 m left in LSB, swap: FT8 on USB; (6) a channel stored as USB at 7 MHz with the LSB/USB auto-select on: recalled on USB.

## 6. Round 2 (review-239 round 2: Aram's changes requested, 22 Dec 2026)
- The restart path (30bb6a7e): `sb_auto` starts at none after a restart and `Pmr171ModeKey_SbLoad` re-armed only DIGI, so SSTV left on LSB below 10 MHz was noted as a pick at the first `Pmr171ModeKey_Now`. `SbLoad` now puts a mode that keeps its side in the demod (FT8, FT4, JS8, WSPR, Olivia, NavTex, DSC, Feld Hell, SSTV, WeFax) on the saved pick, else the table's side at the dial loaded, through `Pmr171ModeKey_SideAt`, which re-arms `sb_auto`; DIGI kinds as before (`DigiStart`). Voice SSB, CW, AM and FM: untouched. New `heard()` is `Now`'s mode lookup without the noting.
- Default chosen: with no pick saved and the demod on the other side (an older image's start), the restart moves it to the table's side, as `DigiStart` does for DIGI and the MODE key's start does, instead of keeping it and noting it as a pick.
- Test (test_modekey_glue, 2f2d623d): each of the 14 auto modes at 3.6, 3.845, 7.1, 14.1 and 21.1 MHz, with no pick on the table's side, no pick on the other side, and LSB picked and saved; then voice LSB on 20 m left alone. On 2f2d623d (the code of 4df27113): 100 failed, every demod-kind mode in the two no-pick cases. On 30bb6a7e: 0 failed.
- Tests on 30bb6a7e: test_modekey_glue ok (0 failed), test_modeset_glue ok (0 failed), test_uikeys 11124 checks 0 failed, test_uikeys_rxonly 11124 checks 0 failed, test_catmode 1680 pairs 64751 checks 0 failed, test_catfreq_glue ok.
- Voice SSB in #239 (read from the code, not changed): a band change (band keys, band list) brings back the side last used on that band, from UHSDR's band memory, and the table's side on a band never used. A frequency jump to another band (keypad, CAT, the app's STATE_SET) and a restart keep the side in use, and leaving the new band saves that side in its band memory. A hand pick holds on its band until picked again. See question 2.
- Radio row for the coordinator: (7) SSTV on 3.7 MHz (LSB, no pick), restart: SSTV on LSB; band key to 20 m: USB; back to 80 m: LSB.

## Next
- The radio rows in 4, 5 and 6, then the owner's answers to questions 1 and 2.

## Not done, out of date
- `pmr171_uikeys_glue.h:55`'s comment still says "LSB below 10 MHz, USB above" (60 m left out); the decoder rows' side column duplicates the table for their dials (`d.sb` is now used only for FM and the 3 kHz LSB shift).
- `CLAUDE.md`'s "USB is their default" line (the coordinator's next docs merge, per the brief); `sideband-free.md`'s round 2 "Default" line.
- No radio rows run (no radio in this job). Rows for the coordinator: (1) SSTV from the Modes list on 3.7 MHz starts on LSB, on 14.1 MHz on USB; (2) FT8 on 14.074, band key to 40 m: FT8 on USB; (3) pick LSB in FT8 on 20 m, band to 40 m: LSB, and still after a restart.

## Questions for the owner
1. Should RTTY start on LSB on every band? Recommend no (USB stays) until you name the side you use: no source I could fetch settles it. In this firmware mark is the higher RF tone on either side (sideband-free round 4), so only where the signal sits against the dial changes. With no answer, RTTY stays on USB; a yes is one row in `uk_sb_rows`.
2. Should voice SSB go to the recommended side for the band on every band change and frequency jump, with a hand pick of LSB or USB holding until the band changes? Recommend yes: it follows "Set the side band automatically for the default or recommended side band for each band and mode" and keeps "the ability to change the sideband". Today a pick stays with its band for good, and a jump carries the side across bands. With no answer, voice SSB stays as it is.
