# store-grow: room for more settings in the config store, and broadcast FM's settings on

Agent: pmr171-dev, Opus high (config store code that writes flash sectors 10 and 11). Call budget 40, hard: about 8 for reading, 16 for code and tests, 7 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 07:42 UTC by the coordinator. Building lane, both repositories.

## Why

The owner wants every setting the stock has, and more, reachable from the radio and the phone or laptop. The config store holds ids only up to `NB_OF_VAR` 0x1ff (511, `misc/config_storage.h`); 494 are taken, and the queued jobs need about 35 more. `broadcast-fm` (`docs/reports/broadcast-fm.md` § Items 4) has its settings rows (ids 513-522) in place but held out by a guard, so FM forgets its frequency, volume and presets at each start.

## Read only

- `docs/reports/broadcast-fm.md`, `docs/reports/flash-checks.md` and `docs/reports/store-h7.md` if present (how the store was checked), `docs/hardware-reference.md` § flash layout.
- The fork: `misc/config_storage.[ch]`, `misc/v_eprom/uhsdr_flash.c` (the record format, the page transfer), `drivers/ui/ui_configuration.[ch]` (`EEPROM_FIRST_UNUSED`, `MAX_VAR_ADDR`, the `#error`), `misc/serial_eeprom.c` where `MAX_VAR_ADDR` is used. `firmware/test/test_flash_store.c`.

## What to do

1. **Grow the limit to 1023 ids** (`NB_OF_VAR` 0x3ff) on the PMR-171 build, or say why another number. First check what the limit reaches and say so in the report: whether the record's virtual address uses any high bits, how many records a full page transfer writes and that it fits a sector with room to spare, the RAM cache's growth, a transfer's time. The serial EEPROM paths stay unreachable on the PMR-171, and no bigger bulk read or write of the EEPROM is compiled in. Host tests on the flash store's host build: an id above 511 writes, reads back, and survives a page transfer; a store written with ids up to 494 loads unchanged after the change; a full transfer of 1023 ids fits.
2. **Broadcast FM's settings on:** remove `broadcast-fm`'s guard, keep its ids (513-522) and saving rules (FM on is never saved: start-up is always off), and set `EEPROM_FIRST_UNUSED` to match. A host test or a build check that each id saves and loads.
3. **Report** `docs/reports/store-grow.md`, at most 40 lines: the limits found, each item with its tests and commits, the warnings, what a device run would confirm, Next.

## Leave alone

- No device calls. Sectors 0, 14 and 15 and the serial EEPROM: never written. No change to which sectors the stores use, or to the layout, EEPROM and pin checks except to cover the new ids.
- `settings-fixes` is running in the fork's menu, keys and protocol glue; keep out of those files. Ids 495-512 belong to queued jobs: don't take them.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, then `both`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay as at the base (37 each; `both` 5 and 38), or the report names each new one; the layout, EEPROM and pin checks pass.

## Done when

Branch `store-grow` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/store-grow` from local `master` after the `broadcast-fm` merge, the fork's at `~/Work/pmr171-wt/store-grow/uhsdr` from local `pmr171` after it. Hand back at most 10 lines.

## After

The coordinator merges, then an Opus xhigh read of `broadcast-fm` and `store-grow` together (the expander's TX-side hold, the store growth) before an image with them is flashed.
