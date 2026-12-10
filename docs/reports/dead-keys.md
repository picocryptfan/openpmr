# dead-keys: R/X, SPLIT, RIT, XIT, CTCSS, USB audio, long 1-4, Audio and RF rows (10 Dec 2026)
Brief `docs/briefs/dead-keys.md`. Branch `dead-keys` in both repositories. Running record: updated with each commit.

## Done
- Main repo, firmware: R/X state (`uk_rx_t`: off, RIT, XIT; offsets in Hz, 20 Hz steps, +-1200, the stock's value x 20 Hz, -60..60, `docs/stock-firmware.md` R/X and CAT 0x2A, 0x2C); `txp_tx_hz` (the key-up's TX frequency with XIT); panels bound: R/X long "RIT and XIT", SPLIT long CTCSS (TX tone, RX tone as the FM panel, Tone burst = Settings 303), RF long USB audio (Format = Settings 436, USB/line in gain = Settings 79), Audio's Line out = Settings 372; Speaker, Attenuator, Repeater offset rows removed (`development/hidden-settings.md`); SPLIT short = `UK_A_SPLIT`; `ua_open_kind` (long 1-4 opens A-CALL as its tile does).
- Host tests: test_uikeys `test_dead_keys`, test_txpolicy `test_xit`, test_uiapps `test_open_kind`, test_settings `test_uk_set_rows`. Each fails with its line taken out (checked: the XIT add in `txp_tx_hz` 4 fails, `uk_rx_xit_hz` 2, `uk_rx_next` case 5, the Tone burst binding 2, a wrong Settings id 2, the open in `ua_open_kind` 1).

## Next
Fork glue: uikeys glue (RXO and SET rows, R/X, SPLIT, `.`, long 1-4), XIT in `RadioManagement_SwitchTxRx`, CAT RIT through the R/X state, the strip's RIT/XIT, A-CALL's pre-check with XIT; then builds, panelsim, device rows.
