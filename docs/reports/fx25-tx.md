# fx25-tx: APRS sends as FX.25

Branch `fx25-tx`, from `fx25-wire` at f1c0df65 (#182). Code commit 3f0f402a. No radio, no key-up.

## Done
- Encoder in `firmware/packet/fx25.c`: `fx25_pick`, `fx25_encode`, `fx25_tx_build` (NRZI line levels as `hdlc_tx_build`: flags, tag low byte first, the block's bytes, flags). From Dire Wolf 1.8.1, no code copied: `src/fx25_init.c` 343-350 (for 16, 32 or 64 check bytes, the shortest block with that many that holds the data part), `src/fx25_send.c` 296-333 (the data part: flag, stuffed frame and FCS, flag, its length with a part byte counted, flag bits to the end), 149-166 and 217-222 (unsent data bytes zero; on air tag, data, parity), `src/hdlc_send.c` 98-108 (a frame no block holds goes as plain AX.25).
- Setting "FX.25 on send" (off, 16, 32, 64), shown in the settings group beside APRS and KISS TNC, so no row in `development/hidden-settings.md`. Stored as `EEPROM_PMR171_FX25_TX`, id 990: 879 is taken on eight tuner branches and other branches reach 989, so 990 was the first free id across all remote branches; `EEPROM_FIRST_UNUSED` is now 991 here (964-989 left unused on this branch). The settings row is keyed `ST_KEY_NONE + 58` (test_settings allows store ids below 879 only), stored through `ui_configuration.c` and the uiapps glue like other such rows.
- Send path: `pmr171_aprs_glue.c` `start()` now builds through `tx_levels()`. Beacons, link (app) sends and KISS sends all go through it, so KISS frames from a host are sent as FX.25 too when the setting is on. `aprs_send_ms(nb)` already takes the bit count, so the send's time bound counts the FX.25 bits; KISS's hold of the channel adds up keyed time, so it counts them too. A static assert checks `lv` holds the longest FX.25 send at KISS's longest TX delay and tail.
- Host command `firmware/test/fx25_wav.c`: `make -C firmware fx25-wav OUT=<folder>` writes `openpmr-plain.wav`, `openpmr-fx25-16.wav`, `-32`, `-64` (48 kHz, 16-bit mono, 20 status frames from N0CALL-9 of 47 to 237 bytes, 0.5 s apart, through the firmware's own AFSK modulator). Then `atest <folder>/openpmr-fx25-16.wav` and so on. Run here: FX.25 sends 19, 18 and 14 of 20 (the rest too long for a block, sent plain), 25.0, 33.9, 34.5 and 34.6 s of signal. Not yet fed to atest.

## Send length at 1200 Bd
With the beacon's 40 flags before and 3 after: bits = 408 + 8 n, n the block's bytes sent; the time bound adds 500 ms.
- 16 check bytes: n 48, 80, 144 or 255 (data up to 32, 64, 128, 239 bytes): 0.66, 0.87, 1.30, 2.04 s.
- 32: n 64, 96, 160, 255 (data 32, 64, 128, 223): 0.77, 0.98, 1.41, 2.04 s.
- 64: n 128, 192, 255 (data 64, 128, 191): 1.19, 1.62, 2.04 s.
- Plain AX.25 is 344 bits plus the stuffed frame and FCS. The data part is the stuffed frame and FCS plus two flags, so a beacon frame of 30 to 60 bytes takes the 64-byte data block or the 128-byte one; which it takes depends on the beacon's info length, not measured here.

## Tests (touched binaries, on 3f0f402a)
test_fx25 410 checks 0 failed; test_aprs_glue 99/0; test_aprs_glue_rx 4/0; test_settings 6433214/0.
- test_fx25 `test_send`: Dire Wolf's own pick checks; for 16, 32, 64 and frames of 15 to 236 bytes: the bits equal flags, tag, block, flags; the send length is the bits; the shared receiver decodes once clean and once with nroots/2 bad bytes (fixed counter equals them); a plain HDLC deframer reads every FX.25 send; frames past a block give 0 (plain).
- test_aprs_glue `test_fx25_send`: off gives the same bits as `hdlc_tx_build`; on gives `fx25_tx_build`'s bits and a longer `aprs_send_ms`; a 300-byte frame goes plain at every setting.
- First run of test_settings failed: the row keyed 990 (store ids must be below 879) and the help text too long; fixed by the key and a shorter help, before the commit.

## Builds (on 3f0f402a, `tools/build-uhsdr.sh`)
firmware-pmr171: exit 0. firmware-pmr171-rx: rc=0, 0 errors, layout, legacy, eeprom and pin checks ok.

## Owed
- Panelsim not run (the settings page gains a row): over the call budget.
- Aram: run the four WAVs through Dire Wolf's `atest`.
- Key `ST_KEY_NONE + 58` and id 990 may meet other branches at merge.
