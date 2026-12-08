# fmapp: the RADIO app, the stock's broadcast FM kept and improved

Code: here `08b52522`, fork `23441bcd` (branch `fmapp` in both). Brief against the code: the brief says ids 513-522 were held out; the code already stores them (`ui_configuration.c:109` guard passes, FIRST_UNUSED was 675), so they stay, and only presets 9-10 take new ids, 675-676 (FIRST_UNUSED now 677, `ui_configuration.h:729-731`).

## Built
- Tile RADIO, last in the table (`firmware/uiapps/uiapps.c:26`, UA_APPS 14), view and keys `uiapps.c:482`; logic in `firmware/fmapp/fmapp.c`: keys `:34`, presets, steps and volume `:60`, screen rows `:98`. Knob: 100 kHz steps, the band wraps; up/down: seek; left/right: volume 0-15; 1-9, 0: presets 1-10, a long press stores. Screen (glue `pmr171_uiapps_glue.c:1590`): station (with its preset), state, signal (the chip's RSSI field, 0-127; no unit claimed), stereo or mono, volume; refreshed twice a second.
- Opening RADIO turns the chip on (`:2338`); leaving it by any way turns it off (`fm_leave`, `:1596`, also from the poll). Fork glue: `Pmr171Fm_Seek`, `Pmr171Fm_Screen` (`pmr171_fm_glue.c:179,185`).
- Saved: station 513, volume 514, presets 515-522 and 675-676, all in UHSDR's settings save. Settings: a new group 12 "Broadcast FM" (`settings.c:582`) holds the on/off, station and volume rows, moved from Sound.
- Presets have no Settings rows: the row index is a byte (`uint8_t` in `st_rows`, `ua_set_rows`, the glue's page list: 12 places) and 251 of 256 are used, so the web app doesn't show them. Widening it is its own job.
- RDS: left out. The chip's part is not confirmed (radio-trace §3: "medium on the exact part"); not known whether this board's chip has RDS.

## Stock behaviour and sources
- 88.0-108.0 MHz, 100 kHz steps, volume 0-15, saves frequency and volume only (`radio-trace.md` §3). Kept, with 87.5 MHz as the foot (fmchip's band, as before this job); the stock's open tunes 93.8 MHz whatever was saved (low confidence there); ours tunes the saved station.
- Open: receiver audio line off, FM line on; close: chip 02h = 0 and each line back (`radio-trace.md` §2): kept from `fmchip_route_*`.
- What the stock does on PTT while RADIO is open: not traced. Safe choice taken: a TX request closes FM first, then every TX check runs as before (`radio_management.c:617`, `fa_tx_handover`, `fmapp.c:129`); a close that can't finish (bus error) is refused and counted as before. TX lock and TX range defaults unchanged.

## The bus
Every FM transfer (poll, menu, RADIO) and the TX switch's expander writes (`SwitchTxRx`, `Pmr171TxProtect_Tick` in `ui_driver.c`) run from the main loop, so one ends before the next starts; the codec's interrupt writer claims the bus through `i2c_hold` and FM sends nothing while it is held. One exception, unchanged: the fault handler's PA-off writes can cut a transfer, then the MCU resets. A key-up with FM closed waits on no FM transfer, as before; a key-up that closes FM first now waits for one 3-byte chip write plus the route's expander writes (computed at least 0.36 ms at the 10 us bit, not measured). Before this job that request was refused.

## Tests (`firmware/test/test_fmapp.c`), each failing with code taken out
Keys, presets (store, recall, empty, 0 is preset 10), steps, volume; saved ids (ten distinct ids below FIRST_UNUSED, each in `ui_configuration.c`); rows; TX hand-over and bus rule on the real chip driver and simulated expanders. Taken out: the close in `fa_tx_handover` (fails :201-203 and the bus rule :208); the recall's tune (:48, :53, :56); the store's write (:43-56); going on after a failed close (:212); preset 10's store row (:120). `test_uiapps` and `test_settings` changed for the 14th tile and the new group. Panelsim scene `radio` added; not run with code taken out (budget).

## Checks (here `08b52522`, fork `23441bcd`)
- `firmware-pmr171`: rc 0, 36 warnings, layout ok, pins ok (57), eeprom and nor ok, bank 1 87,460 B free (floor 65,536). ELF `/home/user/Work/pmr171-open-source/build/flash/fmapp-23441bcd.elf`, 9,369,444 B, checked to exist. `firmware-pmr171-rx`: rc 0, 36 warnings, layout ok, pins ok (53), bank 1 152,648 B free.
- Host: `test_fmapp` ok, `test_uiapps` 57,799 checks 0 failed, `test_settings` 6,407,825 checks 0 failed, `test_fmchip` passed (run one by one).
- Not run (call budget): panelsim (stopped by me after 15 min, before it finished: no result), `node --test web/test/`, `make -s -C firmware check test`.

## Ids and rows (for the merge with acall, which took 675-813)
New store ids: 2, 675-676 (presets 9-10), FIRST_UNUSED 677: they clash with acall's and need renumbering at the merge. Settings rows: none added (3 moved into the new group), so the table stays at 251 rows, under the 256-row limit.

## Next
Run panelsim, web tests and `make check test` on the final commits; renumber 675-676 at the merge; review; then a device run: RADIO plays, seek, presets survive a power cycle, PTT with RADIO open closes it and keys up only after the lines are back.
