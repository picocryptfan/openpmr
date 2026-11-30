# channels-ui: channel mode, editing and memory scan on the radio

Brief `docs/briefs/channels-ui.md`. Fork `channels-ui` 77d0fdfe (from `pmr171` acf829a3); here `channels-ui` d3b076f (code), 87b0dcf (docs), this report. No device, no flash write.

## Items
1. Channel mode (d3b076f `firmware/chanui`, fork 77d0fdfe `pmr171_chanui_glue.c`): long AF switches VFO and channel mode; the encoder, UP and DOWN step through channels in use (empty skipped, wrapping 999 to 0). A recall sets RX frequency, mode, split (TX on the other VFO), both tones and the channel's power through UHSDR's calls (`df.tune_new` as the CAT set, `RadioManagement_SetDemodMode`, `UiDriver_SetSplitMode`, `AudioManagement_CalcSubaudible*`, `RadioManagement_SetPowerLevel`); TX is untouched, so the TX check and the filter and PA bound hold. The channel number goes where UHSDR shows its band memory (green; red while picking; yellow scanning), the name and SPL, TON, DCS, SKP, DMR markers on the text line. Leaving puts the VFO back (frequency, mode, split, tones, power).
2. Storing and editing: in channel mode long LEFT or RIGHT picks a channel (red, empties included), MENU opens the name entry: the encoder or UP/DOWN change the character, LEFT/RIGHT move the cursor (shown inverted), long LEFT clears, long RIGHT puts the stored name back, MENU stores, long AF cancels. Characters: space, A-Z, 0-9, `-`, `/`, `.`. MENU in channel mode opens the channel menu: TX tone, RX tone, DCS, offset, power, skip, name, clear; MENU edits an item, each turn written at once; clear asks MENU again first. A refused write says so on the line.
3. Memory scan: long UP or DOWN, up or down; memory scan in channel mode (skips flagged channels), band scan in VFO mode (UHSDR's band edges, the tuning limits off the band table, the tuning step). While scanning UP/DOWN skip and set the direction; any other key stops it; PTT stops it in the next 10 ms tick. Carrier: FM the squelch; SSB, CW and AM `sm.s_count` against the new setting "Scan Stop Level", config id 491 (`EEPROM_PMR171_SCAN_SLEVEL`, S1-S15, S5 by default; `EEPROM_FIRST_UNUSED` now 492). A stop shows why (key, PTT, signal, no channels). Engine settings are `scan_defaults` (carrier resume).
4. Link glue (`pmr171_oproto_glue.c`): CHAN_INFO_GET to `memmap_chan_info`; CHAN_READ through `memmap_chan_range`, `memmap_chan_get` per channel (cap = client max - 2), CHAN_END; CHAN_SET to `memmap_chan_set`, BUSY during TX (the link gates control); caps 0x24F (bit 9). Limits: one range from the model's tuning table (`Pmr171Tune_Limits`).
5. Docs: roadmap 17 and 47 and the scanning coverage row point here (87b0dcf). No coverage row names channel programming on the radio; none added. Panelsim scenes: not done (budget), see Next.

## Tests
`test_chanui` (new, 0 failed): next in use both ways and wrapping, the scan source (skip, empty), the carrier rule; the name entry (append, wrap of the set, cursor limits, clear, keep, trim, unprintable bytes); mode switch, VFO-mode keys left alone, empty store refused; scan keys; store with a name (record, split, tone), store over a kept name, a refused store leaves the record; every menu item (tones wrap, the offsets list, DCS N and I, power, skip, rename), a refused edit, clear with confirm, the last channel cleared back to VFO. It passed on its first run: no test failed before a fix.

## Defaults I chose
- Extension layout 1 (`chanui.h`): byte 2 power (0 as the VFO, 1 minimal to 5 full), byte 3 DCS (index into `oproto_dcs`, 0 none), byte 4 bit 0 inverted. DCS is stored and shown, not applied: UHSDR has no DCS. Skip stays in the record's flags: moving it changes `memmap` and the link's flags too, so it is left for a job of its own.
- Offsets step through 0, ±100 k, ±500 k, ±600 k, ±1 M, ±1.6 M, ±5 M, ±7.6 MHz. Channel numbers show as index + 1 (CH001-CH1000); the stock's own numbering is not traced.
- Filter: UHSDR's for the mode; the record's filter byte (0x56) is the stock's and not mapped. WFM, packet and DMR channels tune as FM.
- Scan keys: long UP and long DOWN (UP and DOWN are not UHSDR buttons, so free in both modes). VFO-mode long LEFT/RIGHT stay UHSDR's step hold.

## Checks, fork 77d0fdfe with this repo's d3b076f firmware
`make -C firmware check test` exit 0, 0 FAIL; `make -C firmware hamlib` 33/33; pytest `pmr171/` 32 passed; `firmware-pmr171` rc 0, 37 warnings (the base's 37, none in changed files), layout, EEPROM and pins ok (44 pins); `firmware-pmr171-negtest` pin check catches all 5; `firmware-pmr171-boot` rc 0, 4 warnings, layout and pins ok; `both` 5 and 38; pinmap 84/85 pass, IDR 4/4; panelsim 5/5 scenes, 0 new warnings.
Size: about 4.0 KB more flash (the chanui, scan and glue symbols); about 2.3 KB more RAM: two 1 KB CHAN buffers in the oproto glue, the chanui and scan state.

## For review
- PTT on the PMR-171 is read in SysTick, the scan steps in the 10 ms loop: a PTT can key for up to one tick on the scanned frequency (through the TX check) before the scan stops.
- CHAN_READ sends up to 1000 CHAN frames in one dispatch; whether the USB path drops some on a full read is untested.
- The keys glue drops MENU, LEFT and RIGHT from UHSDR's buttons while channel mode owns them; a key held across the switch may be seen by both.

## A device run would confirm
1. Long AF enters channel mode on a channel the stock PC software wrote and shows its number, name and markers; long AF goes back to the same VFO.
2. The encoder, UP and DOWN step through channels in use only; split and tone channels transmit (with the owner there) on the right TX frequency and tone.
3. Long RIGHT, pick an empty channel, MENU, enter a name, MENU: it stores and survives power-off.
4. Channel menu edits (tone, offset, power, skip) take at once; clear asks first.
5. Long UP in channel mode scans and stops on a local repeater (FM squelch); PTT stops a scan at once; in SSB the stop level works.
6. A CHAN_READ of all channels over USB arrives whole.

## Next
- Panelsim scenes `chan`, `name`, `scan`: link `pmr171_chanui_glue.c`, `chanui.c`, `scan.c`, `channel_manager.c`, `memmap.c` and `oproto.c` in `mainbuild.py` with `PMR171_CAT`, give `sim_main.c` the scenes (a RAM channel table, the chanui state set), and `area` lines for the label and the text line.
- Skip to the extension (`memmap`, the 1.1 flags); one shared CHAN buffer in the oproto glue (saves 1 KB of RAM).
