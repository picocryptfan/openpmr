# bt-link: our protocol and the Bluetooth settings over the radio's Bluetooth link

Agent: pmr171-dev, Opus high (control and key paths from a second link). Call budget 45, hard: about 8 for reading, 22 for code and tests, 6 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 06:43 UTC by the coordinator. Building lane, both repositories.

## Why

The owner wants to control the radio 100% from a phone or a laptop (29 Nov 2026); a phone has no USB cable, so the Bluetooth link must carry our protocol as USB does. `bt-fw` split USART1's bytes by sync byte but its glue's `feed_oproto` drops our frames (`docs/reports/bt-fw.md` § Next), and `settings-link` (`docs/reports/settings-link.md`) left its item 5 undone: the Bluetooth settings have no menu entries, so the menu walk can't list them.

## Read only

- `docs/reports/bt-fw.md`, `docs/reports/settings-link.md`, `docs/reports/oproto-usb.md` (the USB dispatch, the accept prompt), `docs/protocol.md` § links and § control.
- `firmware/oproto/`, `firmware/btmod/`; the fork's `drivers/pmr171/pmr171_bt_glue.c`, `pmr171_oproto_glue.c`, `pmr171_menu_glue.c`, open by function.

## What to do

1. **Menu entries** for ids 492-494 (Bluetooth volume, mic level, MUSIC volume) and a read-only entry for the module family (`Pmr171Bt_Family()`, not stored), together under one Bluetooth heading, so the menu walk lists and steps them like any other item.
2. **Our protocol on USART1:** the decoder keeps its state per port, so USB and Bluetooth each decode our frames at once without mixing bytes. Each port asks for control and gets the accept prompt on its own; only one port holds control at a time; a dropped Bluetooth link releases held keys and anything it keyed, as USB's drop does. Host tests: USB and Bluetooth frames interleaved; A5 CAT and our frames interleaved on USART1; control held by one port and refused to the other; the drop.
3. **Web app:** say in the report what a phone needs to reach the radio over Bluetooth (Web Serial over Bluetooth RFCOMM in which browsers, or the module's BLE side), and add only what's small and testable without the radio.
4. **Report** `docs/reports/bt-link.md`, at most 50 lines: each item with its tests and commits, the warnings, what a device run would confirm, Next.

## Leave alone

- No device calls. No new config ids. The TX check, `firmware/txpolicy`, and the receive-only image's TX refusal stay as they are.
- `boot-fixes` is running in the fork's fault and flash code, and `settings-review` reads the settings-link merge: keep out of the fault, flash and boot-stage files.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; the web tests (`web/test`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass.

## Done when

Branch `bt-link` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/bt-link` from local `master` (`f11d307` or later), the fork's at `~/Work/pmr171-wt/bt-link/uhsdr` from local `pmr171` (`540c88b0` or later). Hand back at most 10 lines.

## After

The coordinator merges, then an Opus xhigh read of the second control path before an image with it is flashed.
