# settings-link: every menu setting and every key from the link, on the radio, and CAT 0x54's region

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 12 for the menu read and the setting path, 6 for the pushes, 6 for the keys, 4 for 0x54 and the filter-model default, the last 27 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 23:00 UTC by the coordinator, updated 30 Nov 2026 06:20 UTC (item 6, the bases). Owner's word (29 Nov 2026): "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application". Owner's decisions: `STATUS.md` § Decisions in force. Roadmap 51-54.

## Why

`settings-proto` defined the menu, setting and key messages and the web app's Settings and Panel views; the radio doesn't answer them yet. The owner also said yes to CAT 0x54 setting the region from PC software, and that the radio is a PMR-171, so its receive filter model is 6.

## Read only

- `docs/reports/settings-proto.md`, `docs/protocol.md` (the new messages), `docs/reports/oproto-usb.md` (the USB dispatch and the accept prompt), `docs/reports/tx-fixes.md` (the TX entry), `docs/reports/rx-switch.md` (the RX Filter Model setting, id 434), `docs/reports/rx-config.md` and `docs/reports/cw-cat.md` (how the glue adds menu items).
- `firmware/oproto/`, `firmware/keys/`, `firmware/txpolicy/` (the region), `firmware/cat/cat_dispatch.c` (0x54).
- Fork, branch `pmr171`: UHSDR's menu (`drivers/ui/menu/`), the key handler, `drivers/pmr171/pmr171_cat_glue.[ch]`, open by function.

## What to change

Worktree `~/Work/pmr171-wt/settings-link`, branch `settings-link` here from local `master` (`3331ba8` or later: rx-boot, js8-host and bt-fw merged), the fork at its `uhsdr/` on branch `settings-link` from local `pmr171` (`453eb17f` or later) (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`.

1. The menu read walks UHSDR's menu tree, ours included, so every item the radio's menu shows is listed; a setting read gives the value text the menu shows; a change goes through the menu's own handler (its steps, checks and side effects), saved as the menu saves; items that are TX-related need control and stay behind the TX check. Host tests for any pure part (the walk's encoding, the step rules).
2. Pushes: a change made on the radio, by a key or the menu, is sent to clients that asked, without blocking the main loop.
3. Keys: the key message presses, holds and releases keys through the same path as the panel's own keys, only with control, and a dropped link releases a held key at once.
4. CAT 0x54 sets the region setting the menu has (the owner's yes), so PC software can change it; with region lock off (the default) it changes nothing TX can do, and the filter and PA bound stays whatever the region. The receive filter model's default comes from the model table, 6 for the PMR-171 (the owner's word), so a fresh unit switches its receive filters with no menu visit.
5. Bluetooth (`docs/reports/bt-fw.md` § Next): the module family (`Pmr171Bt_Family()`) as a read-only setting, and bt-fw's three settings (ids 492-494) in the menu walk like any other. If calls remain: our protocol over USART1 too, so the glue's `feed_oproto` decodes `C3` frames as USB's do, with the same accept prompt and control rules.
6. `docs/stock-firmware.md` 0x54's line and `docs/hardware-reference.md` § RX Filter Model each get one line.

## Leave alone

No device, no `openocd`, no flashing. The receive-only image (`-DPMR171_RX_ONLY`) keeps refusing every TX request, keys from the link included. `firmware/txpolicy`'s bound and the TX check; the protocol's layouts (as `settings-proto` left them). The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Never commit build files (`.d`, `.Td`, `.o`, anything a build writes); if a build deletes a tracked file, say so and leave it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin settings-link` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-link.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/settings-link.md` (at most 50 lines): commits in both repositories, each item with its tests, menu items listed and any the walk can't reach, the flash and RAM the image grew by, what a device run would confirm (the web app's Settings view lists the radio's menu, a step there shows on the radio's screen and back, a key press from the Panel view, 0x54 from PC software), Next.

## After

The coordinator merges `settings-link` (fork first), then an Opus xhigh review of the key and TX-related setting paths before any image with it is flashed.
