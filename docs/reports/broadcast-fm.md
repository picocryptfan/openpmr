# broadcast-fm: the RADIO chip as a broadcast FM receiver, with seek and presets

Brief `docs/briefs/broadcast-fm.md`. No device, no `openocd`, no flashing. Written 30 Nov 2026 UTC.

## Commits
- Here (`broadcast-fm`): `205d79d` `firmware/fmchip`, the expander's FM hold, `test_fmchip`, Makefile; `8b50ceb` this report; `2e75731` hardware-reference line; then this report.
- Fork (`broadcast-fm`): `b7cb1fdb` glue (`pmr171_fm_glue.[ch]`), the two bus calls in the expander glue, TX refusal in `radio_management.c`, the poll in `CatDriver_HandleProtocol`, settings, menu, Makefile.

## Brief against the code
- There is no separate expander allow-list in the image: the TX-side mask in `firmware/expander` is the gate (exp 0 bits 10 and 14 are not TX-side; exp 5 bits 9 and 13 are). So the FM source bits got a hold of their own there (`expander_fm_audio`), the way `expander_rx_band` frees the band bits.

## Items
1. `firmware/fmchip` + `firmware/test/test_fmchip.c` (8 groups): power-up, tune, seek, volume and power-down writes in order; id check (5 bad ids, no write); seek found, seek failed (SF), a stop below 87.5 MHz, no STC (timeout); only 0x11 on the bus; clamping and band-end wrap; RSSI and stereo; bus failures give up after 20 in a row and then stay silent; the audio table; the expander hold; the import table takes neither 32 nor 33.

2. Fork glue: `Pmr171Fm_Write`/`_Read` beside the Si5351 calls on the one static soft I2C handle, fixed to 0x11 (anything else, or a held bus, sends nothing), so the EEPROM refusal covers them. `Pmr171Fm_Poll` runs from the main loop (`CatDriver_HandleProtocol`, beside the Bluetooth poll), so it never runs inside another bus transaction.
3. Audio switch: `fmchip_audio`, keyed by model id (`pmr171_rfpath_model`) and variant A (read from exp 6 inputs by the receive filters; the stock reads row 0, expander-audit): PMR-171 rows only (variant A 1: exp 5 bit 13; 2 and 3: bit 9); TBR-119 and Q900 have no rows, so FM refuses to open there. Open: chip start, then exp 0 bit 14 low, the source bit, exp 0 bit 10 high; close: 02h = 0, then each line back to its level before open, in reverse, then the hold released. Exp 5 low nibble: left at the receive value (radio-trace: RADIO's source state writes code 6 then 4, the same as the receiver's; TX codes are 5 and 7). Not touched: exp 2 bits 11-13, which the stock's index-0 switch also sets on close (not in the brief). Our start-up has exp 0 bit 14 low already, so open leaves it low and close restores low, where the stock's close sets it high: a device run settles which is right.
   TX refusal: `pmr171_fm_open` (set before the first expander change, cleared only when the source bit is back and the hold released) makes `RadioManagement_Request_TxOn`, `RadioManagement_Tune` and `RadioManagement_SwitchTxRx` (any TX mode) refuse and count (`pmr171_fm_tx_refusals`) before the TX policy's key-up; FM stays open. FM opens only in RX.
4. Settings. **Blocked, needs the coordinator:** the config store holds ids up to `NB_OF_VAR` 0x1ff (511, `misc/config_storage.h`), so 513-522 fail the build's `#error`. The rows are in place but held out by `#if ... <= MAX_VAR_ADDR` and `EEPROM_FIRST_UNUSED` stays 495: frequency, volume and presets work in RAM, defaults at each start. Fix: give me ids at or below 511 (and bump `EEPROM_FIRST_UNUSED`), or grow the store (config store code, left alone). Ids defined: 513 frequency (10 kHz units, 9380), 514 volume (6), 515-522 presets 1-8 (0, empty). On/off is not a setting. Menu, in the PMR-171 lines of MENU_CONF after Import Channels: FM Radio, FM Frequency, FM Seek, FM Volume, FM Preset (pick and recall), FM Save Preset (DEFLT), FM Signal (read only, RSSI and ST/MONO, refreshed when the line is drawn). No new screen.
5. `docs/hardware-reference.md`: one line under Broadcast FM audio.

## Defaults I chose
Datasheet reset values with our fields: 04h 0x0200 (soft mute, 75 us de-emphasis for North America), 05h 0x8880 | volume (from my reading of the public sheet, medium). Soft reset to enable 50 ms, enable to first tune 100 ms, STC poll 10 ms, tune timeout 500 ms, seek timeout 6 s, status every 500 ms, 20 bus failures in a row give the chip up (FM closes). A seek stop below 87.5 MHz counts as failed. Ids accepted: 0x58 in the high byte.

## Checks (here `HEAD`, fork `30499a40`)
- `make -C firmware check test`: exit 0, test_fmchip 0 failures, nothing skipped (on `205d79d`; later commits here are docs).
- `tools/build-uhsdr.sh both`: bootloader 5 warnings, firmware 38 (unchanged). `firmware-pmr171`: 37 warnings, none in a file this job touched; layout, EEPROM and full pin checks ok (merge base not rebuilt: budget). `firmware-pmr171-negtest`: pin check fails, 5 problems. `firmware-pmr171-boot`: 4 warnings, pins ok.
- After the builds: == pinmap; pinmap check: 84/85 OVI40 pins matched (98.8%), needed 98.0%: pass; pinmap IDR reads: 4/4 cases in fw-i40h7-pmr171.elf: pass; == pytest; 32 passed in 2.32s; == hamlib; hamlib exit 0; make: Leaving directory '/home/user/Work/pmr171-wt/broadcast-fm/firmware'; == panelsim
- panelsim: battery against main: differs in volt, want volt: ok panelsim: host build 0 warnings, main build 0 new fork warnings and 0 in panelsim's own files, start-up 20 commands from
- First fork build failed: `<stdbool.h>` in the glue header redefined UHSDR's own `bool` (fixed in `38b5c553`).

## Device run would confirm
1. The chip id reads 0x58xx at 0x11. 2. A local station plays from the speaker at 93.8 MHz. 3. Seek stops on stations, both ways, and wraps. 4. On close the receiver's audio comes back (and whether exp 0 bit 14 should end high, as the stock's close sets it). 5. PTT, CAT TX and TUNE do nothing while FM is open (`pmr171_fm_tx_refusals` counts them).

## Next
The settings ids (item 4, above), then a review. Done: items 1, 2, 3, 5; 4 without saving.
