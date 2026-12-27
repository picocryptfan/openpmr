# The world's channel lists, read by the radio (25 Dec 2026)

Branch `world-read`, from `batch-12d` (f97a3a389). Job 3 of the design. The lists are in the image and its channel code can show and recall their channels, but no screen offers them yet. Nothing was tried on a radio.

## What is in (198b876fd)
- **The table** is `wc_table.c` as `gen.py` made it for `world-channels`; `make check` still fails when it is out of date. New is its reader, `firmware/worldchan/worldchan.c`: `wc_get(idx)` gives a user's channel through `chan_get`, a built-in one from the table, and an empty record for anything else.
- **The address** is `0x8000 | list << 8 | place`. The list's lines, the text, the filter, the steps and the recall take it. The menu, the store, the link, CAT, the channel scan and the priority channel don't: `chanui_in_use` is now false past 999, so a missed one finds an empty channel, not channel 1000.
- **Keys on a built-in channel**: knob, UP and DOWN step round its own list. MENU, LEFT and RIGHT do nothing until job 4 gives them the copy. BAND held opens the user's own list, and closing it goes back to the built-in channel.
- **A data channel** has the skip flag, as the app's copy of it does. A tone is sent, not needed to hear, also as the app's.
- **Development builds**: write an address to `pmr171_wc_go` over the probe, and the next tick recalls it.

## After a restart
- Coming back needs no address. Three settings hold what the channel is: ids 1016 and 1017 its frequency (low half, high half), 1018 its mode in bits 0-2 and, in bits 3-15, a check of its list's name and areas, number, place, name, second frequency and tone. All 0: none.
- At the start the row is looked up by those. Found: channel mode on it. Not found, since a list changed or was renamed: its frequency and mode, with no channel shown.
- In both, the user's own VFO stays the one that is saved. A/B puts the VFO's own frequency back and then swaps to the other VFO, as on any channel (`ab_on_channel`), and a move of the dial takes over. In the second case the fallback has no split and no tone, and TX is on that one frequency.
- This differs from the user's own channels: after a restart from one of those the radio is on the VFO, as before.
- The store has 4 ids left (1019-1022).

## TX
- Nothing new. The recall is the one the user's channels use, TX is on the RX frequency where a row has one frequency, and the power is the VFO's. `chanui_tx_off` and what it calls stay in bank 1 and call nothing of the table (the object's calls were listed).
- The host test keys each of the 1,601 channels with the range on regional (US), the same with TX lock on, and with the range on filters. Each gets the TX check's answer for that frequency, and with TX lock on none keys. That test stands in for UHSDR's TX switch with our own `txp_check`; the switch itself and the SWR, heat and supply protections did not change and were not run here.

## Flash and RAM
- Before (`batch-12d`'s build): bank 1 has 85,692 B free, sectors 8-11 have 167,668 B free.
- After: not known until the queued build ends. The objects, built with the firmware's own flags: table 16,891 B, reader 1,394 B, `chanui.c` 375 B more. The channel glue's growth in bank 1 is not measured. RAM: 122 B for the reader.

## Tests (on 198b876fd's code)
- 0 failed in each: `test_worldchan` (1,601 rows through the reader, each found again after a start, every possible address), `test_chanui` (a marker in slot 1000 and each reader and writer called with a built-in address), `test_chanui_keyed`, `test_chanrecall_glue`, `test_memmap`, `test_fmapp`, `test_modeset_glue`, `test_pwrwords`, `test_scan`. The store id check and `check-worldchan` pass.
- `test_fmapp` expects the first unused id to be 1019 now, not 1016.
- `armsyn.sh` plain, dev and rx: 0 errors, over the 13 files the change touches.
- 27 rules broken one at a time in a copy: each failed its test.
- The panel simulator builds with the two new files; its checks and the full host suite were not run.

## Next
1. The queued build's figures against those above.
2. Job 4, `world-list`: the first page, the copy, the digits.
