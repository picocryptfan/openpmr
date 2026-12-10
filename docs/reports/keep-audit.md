# keep-audit: what ours removed or left dead, against UHSDR and both stock images (10 Dec 2026)
Brief `docs/briefs/keep-audit.md`. Static only: no device, build, openocd or serial port. Main 909e8013, fork `uhsdr/` 0829f4cd, release ELF `store-16-9de6ba87.elf`. Brief against the code: none found.

How each column was read. **U**: UHSDR at dcbebe5f; `ums` is `drivers/ui/menu/ui_menu_structure.c` there, `rm` is `drivers/ui/radio_management.c`. **3.7.2**: the SWD backup's app; **3.7.7**: `FW-NEW.bin`, which has the same base (its vector table: SP 0x2407fff8, reset 0x080301c5). For each label: the address of the label as a zero-terminated string, then (`p`) the aligned word that points to it, found by a byte search (scripts and outputs in scratch, deleted; no stock text kept). **Ours**: `uk` `firmware/uikeys/uikeys.c`, `st` `firmware/settings/settings.c`, fork paths under `mchf-eclipse/drivers/`, `ukg` `pmr171/pmr171_uikeys_glue.c`. "In image" means the line is in the ELF's line table.

## Function table (TX, protections, receive, control, calibration)
| Function | U | 3.7.2 | 3.7.7 | Ours |
|---|---|---|---|---|
| TX power from the radio | `ums:330-363`, `rm:462` | PA panel power bar 0x080d7d20 (p 0x080edc08) | 0x081087c8 (p 0x08121ce4) | **stored only**: PA panel rows NONE (`uk:83-85`); PA long has no case in `ukg` (default "Not in this image yet"); no Settings row. Works from CAT 0x28 (`pmr171_cat_glue.c:491`), the app (`pmr171_oproto_glue.c:403`), a channel (`pmr171_chanui_glue.c:125`) |
| Power range H/L | none (five levels) | PA long (stock doc §1); label not searched | same | **no key or row**: Range row NONE (`uk:84`), PA long unhandled; any other setter not traced here |
| Tune power | `ums:323` | 0x080d452c (p 0x080e520c) | 0x08104f2c (p 0x0811941c) | works: `st:172`, id 313; default "as TX power" (`ui_configuration.c:289`) |
| PA bias | `ums:325,329`, `rm:652` | "CW PA Bias (If >0 )" 0x080d4550 (p 0x080e522c); "PA Bias" alone not found | 0x08104f50 (p 0x0811943c); not found | works by the stock's rule in `firmware/txswitch` (tx-current: `txswitch.c:200`, `:330-343`); UHSDR's PA_BIAS no longer loads, PA_CW_BIAS loads and nothing reads it (purge-map-2 R2) |
| ALC | `ums:98-99` | 0x080d51f8, 0x080d520c (p 0x080e5d8c, 0x080e5d9c); ALC meter 0x080d5650 | 0x08105bf8, 0x08105c0c (p 0x08119f9c, 0x08119fac) | works: `st:505,507` ids 157-158, read at `audio/audio_management.c:279,294` (in image) |
| Mic gain, compressor | `ums:95,97` | 0x080d51c4, 0x080d51e4; CMP 0x080d7638 | 0x08105bc4, 0x08105be4; CMP 0x081080ec | works: mode panels (`uk:98-106`, `pmr171_menu_glue.c:35-36,110`), `st:176,179`; `TxProcessor_VoiceCompressor` 20 lines in image |
| TX I/Q gain, phase | `ums:177-197` | 0x080d4ea0 (p 0x080e5a4c) | 0x081058a0 (p 0x08119c5c) | works: `st:521-559`; `TxProcessor_IqFinalProcessing` (`audio/tx_processor.c:304`) in image |
| TX filters, audio source | `ums:314,316,382` | SSB TX filter 0x080d4a20; audio source 0x080d7d0c (p 0x080ed7fc); Mic/Line Select not found | 0x08105420; 0x081087b4 (p 0x081218bc); Mic/Line Select 0x08104eb0 | works: `st:174,193-198`; `TxProcessor_FilterAudio` in image |
| Tune, tuner | `ums:323-324` | VSWR-TUNER 0x080d772c | 0x081081f4 | works: TUNE, long TUNE (`ukg:721-722`) |
| CW keyer, break-in | `ums:269-275` | KEY MODE 0x080d7c78 (p 0x080ed5e8), TX->RX 0x080d7c9c (p 0x080ed658) | 0x08108720 (p 0x081216a8), 0x08108744 (p 0x08121718) | **refused**: every CW key-up returns TXC_NK_CW (`firmware/txcarrier/txcarrier.c:65-67`; `txcarrier.h:36`, the stock's CW offset not mapped). The keyer runs (`CwGen_ProcessIambic` 55 lines in image); break-in row NONE (`uk:88`), Settings row info only (`st:282`) |
| VOX | none in `ums` | VOX_EN 0x080d7750 (p 0x08091bac) | 0x08108218 (p 0x080929ec) | works: `st:186-188` ids 506-507; `pmr171_vox_en`, `Pmr171Vox_Tick` linked |
| Split | in the fork (`UiDriver_SetSplitMode` linked); upstream line not read | no string found | same | CAT and app only (`glue_set_split` linked); SPLIT short opens UK_P_SPLIT, which has no panel ("That panel comes in a later image") |
| RIT, XIT | RIT `rm:629,855`; XIT none | not found as strings; the manual's R/X key (stock doc §1) | same | RIT applied (`ui/radio_management.c:1202`, in image), set only by CAT (`pmr171_cat_glue.c:480`); R/X short (UK_A_RIT) unhandled; UHSDR's encoder RIT (`ui_driver.c:4191-4194`) not in image; XIT none |
| TX timer | none | TOT-TIMER 0x080d7738 (p 0x08091ba4) | 0x08108200 (p 0x080929e4) | works: `st:170` id 437, TXPR_TOT (`firmware/txprotect/txprotect.h:44`) |
| SWR trip | `ums:328` | VSWR-PROTECTION 0x080d771c (p 0x08091b9c); VSWR-HIGH 0x080d577c | 0x081081e4 (p 0x080929dc); 0x08106198 | works: `st:161`, TXPR_VSWR_HIGH (`txprotect.h:43`); the watt limit is ours alone |
| Temperature, supply | `ums:107,159-160` (`:102` is the TCXO, not the PA) | HIGH_TEMP 0x080d5748 (p 0x080517b8), LOW_VOLTAGE 0x080d5754, HIGH_VOLTAGE 0x080d5718 | 0x08106164 (p 0x08051d7c), 0x08106170, 0x08106134 | works: `txprotect.h:45-47`; `st:415-417` |
| AGC, NR, NB, notch | `ums:84-91,100-101` | AGC 0x080d7650, NR 0x080d56e8, NB 0x080d56ec, PEAK 0x080d7d4c | 0x08108104, 0x08106104, 0x08106108, 0x081087f4 | works: RF and DSP panels bound (`uk:67-82`); receive chain in image |
| Filters | `ums:293-306` | UHSDR's paths kept (stock doc §3, rx-dsp) | not checked | works: BW key (`ukg`, P171_UA_FILTER) |
| Preamp, attenuator | none in `ums` | AMP 0x080d7654; no attenuator label found | AMP 0x08108108 | preamp works (RXP_AMP); **Attenuator row NONE** (`uk:72`) |
| CAT | `ums:135-137` (FT-817) | stock doc §4 | not checked | `firmware/cat/cat_dispatch.c`, 64 cases; 0x28 (`cat_proto.h:66`); a command-by-command match against the stock: not done here |
| Calibration rows | `ums:155,159,161,163,172-197,256,330-363` | Freq. Calibrate 0x080d4de0 (p 0x080e59ac), dBm calibrate 0x080d4cd0 (p 0x080e58bc), Pwr. Det. Null 0x080d4e0c, 20 m Full PWR Adjust 0x080d47a4 (p 0x080e53fc) | 0x081057e0 (p 0x08119bbc), 0x081056d0 (p 0x08119acc), 0x0810580c, 0x081051a4 (p 0x0811960c) | frequency (`st:493` id 75), voltmeter (`st:497` id 178), RX and TX I/Q, RTC rows; S-meter, power and SWR trims and the sensor null: no row, imported read only (`development/hidden-settings.md:10-16`) |

Both stocks keep UHSDR's menu labels with a pointer to each in one 16-byte-stride table (0x080e5xxx, 0x08119xxx). Whether the stock's own screens open that menu: not known (one xref, 0x080e5014, hit a float table instead).

## Dead controls in ours (what each should drive, per the stock)
- Keys: PA long (range H/L jump); R/X short (RIT/XIT select); SPLIT short (the split screen); `.` short (UK_A_DMR, unhandled; the stock's short `.` is not in the stock doc). Each falls to `ukg`'s default. Long 1-4 (UK_A_AUTOCALL) always shows "no texts stored yet" (`ukg`, its case); the stock sends the auto-call text (stock doc §1).
- PA panel: Power, Range, Drive (the stock's power bar; Power says 1-20 W while steps are 1-25). The pa-panel job is fixing it; not re-traced here.
- R/X long panel "Repeater offset": Shift, Offset (the stock: the RIT/XIT offset, value x 20 Hz).
- SPLIT long panel "CTCSS": Tone, Squelch by tone (the stock: T-CTSS, R-CTSS 0x080d7afc, 0x080d7b04, L-Voice, L-Time). The FM mode panel's tone rows work (UK_MENU_TONE_TX/RX); FM tone burst is a Settings row (`st:277`); L-Time has no counterpart.
- RF long panel "USB audio": Format, To the laptop, From the laptop (the stock: USB or SDR format).
- Audio panel: Speaker, Line out (Settings has "Line out level", `st:145`). RF panel: Attenuator (no stock counterpart found). CW panel: Break-in. FreeDV: Text sent, Clip (no stock counterpart). RTTY, PSK31, FT8, JS8, WSPR panels: a note row each.
- Settings stored only (ST_F_STORED): Apps shown (`st:106`), Handset volume (`st:144`; the stock's HVOL sets the handset volume, 50-80), CW practice (`st:280`; the stock's TRAINING 0x080d7c84, practice with no TX).
- From purge-map-2 (ff84b2ab): dBm display (the stock's DBM_EN 0x080d7770 shows dBm), frequency font, PTT on RTS (UHSDR `ums:137`: PTT by the serial RTS line), 20 UHSDR store rows that load and drive nothing (its R1), PA_CW_BIAS (R2).

## Findings, worst first
1. **No TX power control on the radio itself** (TX; may bear on the HF power fault, inference). The PA panel stores only and PA long does nothing; Settings has only Tune power, which defaults to the TX step. A new store starts at step 5 (CHANGELOG.md:9), and steps 5-8 read at the meter's floor on the owner's radio (tx-current A). A tester without the app or CAT keys at step 5, TUNE included, and can't raise it. Fix: pa-panel (running) plus a PA long case for the range. Small.
2. **CW never transmits** (TX). Any key-up in CW mode reaches TXC_NK_CW, so the keyer and break-in send nothing. Bears on the fault only if the tester keyed CW (they'd see a refusal, not silence). Fix: map the stock's CW offset rule (`txcarrier.h:36`) and test a key-up. Medium.
3. **FM with a sub-tone from 17 MHz is refused** (TX, V/UHF; TXC_NK_TONE, `txcarrier.c:84-86`, input `pmr171_txcarrier_glue.c:43`). The stock sends T-CTSS. Fix: the BK4819's tone words. Medium. Not HF.
4. **Frequency hopping can't transmit** (TXR_HOP, `firmware/txrefuse/txrefuse.h:32`); the stock hops (0x080d7b60). Medium to large. Not HF.
5. **RIT and split from the keys; no XIT** (control). RIT works only by CAT; the R/X and SPLIT keys do nothing. Fix: a RIT panel bound to `ts.rit_value`, a split panel (small); XIT (medium, UHSDR has none).
6. **CTCSS and USB audio panels unbound** (control). Bind them to the FM panel's tone items and the codec's USB gains. Small each.
7. **Stored-only settings** above (Handset volume, CW practice, dBm display, PTT on RTS first). Small each.
8. **Power, SWR and S-meter trims read only** (calibration; may bear on HF power, inference). A wrong imported per-band power trim can't be corrected from ours; whether any trim on the tester's radio is wrong: not known. Waits on `docs/settings-app.md` §7 question 2.
9. Low: Attenuator, Speaker, Line out, FreeDV Text sent and Clip, `.` short.

Nothing removed in: the protections (all the stock's are in, plus the watt limit), ALC, mic gain and compressor, TX I/Q, TX filters and audio source, VOX, TX timer, AGC, NR, NB, notch, filters, preamp.

## Not known, and next
- Whether the stock's screens open UHSDR's menu table; RIT, XIT and SPLIT show no label string (perhaps drawn as icons: not known); who sets the power range in ours.
- Next: a command-by-command CAT match against the stock (stock doc §4); an xref of the stock's menu group table to settle the first point.
