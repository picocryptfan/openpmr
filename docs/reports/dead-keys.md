# dead-keys: R/X, SPLIT, RIT, XIT, CTCSS, USB audio, long 1-4, Audio and RF rows (10 Dec 2026)
Brief `docs/briefs/dead-keys.md`. Branch `dead-keys` in both repositories: main code c30c9cb7, fork code 3c41c37a. Brief against the code: keys-plan.md puts quick split on SPLIT long and CTCSS behind MODE; the brief and the code's map keep the stock's CTCSS on SPLIT long, followed.

## Done (stock source for each: `docs/stock-firmware.md` key table and R/X, SPLIT, RF long rows)
1. R/X short: off, RIT, XIT, off (`uk_rx_t`, `uk_press` UK_A_RIT); RIT into UHSDR's `ts.rit_value`; the main view's strip shows "RIT +120" or "XIT -200". XIT shifts TX only: `RadioManagement_SwitchTxRx` adds it before the key-up's checks (`txp_tx_hz`), so TX range, TX lock, band limits, the TX carrier and the keyed move and recheck all see the shifted frequency; the unkey and a refused key-up take it off; A-CALL's and the carrier's pre-checks add it too. CAT's RIT now sets R/X's RIT (picked while nonzero, as before). XIT changed while keyed applies at the next key-up.
2. R/X long: "RIT and XIT" panel, two rows in Hz, 20 Hz steps, +-1200 (the stock's value x 20 Hz, -60..60; UHSDR's MIN/MAX_RIT_VALUE are the same). The "Repeater offset" rows had nothing behind them and the stock has none: removed.
3. SPLIT short: split on or off through `glue_set_split` (`Pmr171Cat_SetSplit`), refused while sending; the VFO line already shows TX on the other VFO. SPLIT long: CTCSS panel, TX tone and RX tone (the FM panel's items, same range), Tone burst (Settings 303, the stock's L-Voice). L-Time: none in ours, listed.
4. RF long: USB audio panel, Format (Settings 436, "receive audio" or "I/Q for SDR", the stock's USB or SDR), USB/line in gain (Settings 79). "To the laptop": no gain behind it, removed.
5. Long 1-4: A-CALL opens as its tile does (`ua_open_kind`) and starts the slot through `Pmr171Acall_Ui` (its TX check, its state line gives a refusal's reason); no new key-up route.
6. Audio: Line out bound (Settings 372); Speaker removed. RF: Attenuator removed. `.` short: the stock opens DMR settings; ours has no DMR app, so it says "DMR settings: no DMR app yet".
Removed rows: `development/hidden-settings.md` § Key panel rows removed (793fc859, 20ca6e93).
Defaults chosen: R/X state is RAM only, off at power-up (the stock's own power-up state not known). A panel row bound to Settings starts at that row's low end until the panel loads the real value.

## Tests (each new check fails with its line taken out: checked by mutation)
test_uikeys `test_dead_keys`, test_txpolicy `test_xit` (refuses 14.349 MHz CW + 1200 Hz XIT under US regional, allows - 1200; 4 fail with the XIT add removed), test_uiapps `test_open_kind`, test_settings `test_uk_set_rows` (each Settings-bound row has the Settings row's range). Changed on purpose: SPLIT short's map row and the panels' row counts.
Suite counts on c30c9cb7: uikeys 10629/0 failed, uikeys_rxonly 10629/0, txpolicy all passed, uiapps 66836/0, settings 6411090/0, menuwalk ok, uimodes 504/0.

## Builds and checks (fork 3c41c37a, main c30c9cb7)
- firmware-pmr171 rc 0, 36 warnings (36 in tx-cal and tx-power's reports), layout ok, bool order ok, bank 1 75,688 B free.
- both: bootloader rc 0 (5 warnings), generic firmware rc 0 (38 warnings; its baseline not checked here). firmware-pmr171-rx rc 0, 36 warnings, bank 1 149,612 B free.
- `node --test web/test/` rc 0 (web unchanged).
- `make -k -s -C firmware check test FLASH_SRC=/nonexistent`: still running at hand-back (checks.sh pid 1838039, log `$CLAUDE_JOB_DIR/tmp/dk-logs/c-make.log`, summary `checks-summary.txt`); result not known.
- panelsim: not run (call budget).

## On the radio (06:52-06:56 UTC)
1. Radio free (no openocd, ttyACM0 free); `flash-boot-test dk-3c41c37a.elf --write`: sectors 1-9 written and read back ok, running.
2. Key rows: SPLIT short twice, R/X short three times (ends split off, RIT and XIT off), R/X long, SPLIT long, RF long, AF, each closed with MENU. No key-up of any kind; USB control and the store untouched.
3. `diag` after: problems none. The state reads were not evidence: the `symbol` row reads only ts's first 64 words, which hold neither the split flag nor `rit_value`, so split and RIT on the radio are not shown here.

## Next
Read `checks-summary.txt` for the make result; run panelsim; on the radio, read split and RIT through the link's state (or a wider ts read) after SPLIT and R/X, and look at the screen for the strip's RIT/XIT and the four panels. CAT 0x2C (XIT) is not wired (only RIT).
