# channels-ui: channel mode, editing and memory scan on the radio itself

Agent: pmr171-dev, Opus high. Call budget 62, hard: about 12 for channel mode, 12 for storing and editing, 8 for the memory scan, 7 for the link glue, the last 23 for the screen scenes, the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 22:55 UTC by the coordinator. Owner's request (29 Nov 2026): "make sure we have a channel programming built in". Owner's decisions: `STATUS.md` § Decisions in force. Roadmap 17 and 47.

## Why

With `channels-store` the radio keeps channels, but there is no way to use or program them on the radio: UHSDR has band memories, not channels. The stock has a channel mode (`docs/stock-firmware.md`, the channels line: long AF switches, the channel number turns red to pick, MENU confirms, saving asks for a name). We emulate it and improve it: editing every common field on the radio and a memory scan, which the stock lacks.

## Read only

- `docs/stock-firmware.md` (the channels line, § Channel record), `docs/reports/chan-trace.md` § channel mode, `docs/reports/channels-store.md` (the store's calls), `docs/reports/scan-memories.md` § Fork glue, `docs/reports/rx-config.md` and `docs/reports/cw-cat.md` (how the glue adds screens and menu items).
- `firmware/keys/` (the key map), `firmware/scan/`, `firmware/memmap/`, `firmware/chanstore/`, `tools/panelsim/` (the screen scenes).
- Fork, branch `pmr171`: UHSDR's UI driver, menu and frequency display, the band memory recall, open by function.
- `~/claude-guides/claude-style-guide/STYLE.md` § the parts on layout and text before designing the screens.

## What to change

Worktree `~/Work/pmr171-wt/channels-ui`, branch `channels-ui` here, the fork at its `uhsdr/` on branch `channels-ui` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`.

1. Channel mode: long AF switches VFO and channel mode, as the stock. In channel mode the encoder and up and down step through channels in use (empty ones skipped), and a recall sets the RX and TX frequency, mode, filter, tones and power through UHSDR's own calls; TX still goes through the TX check and the filter and PA bound. The screen shows the channel number, its name, and markers for split, tone, skip and DMR. Leaving channel mode puts the VFO back as it was.
2. Storing and editing: store the VFO (frequency, split, mode, tone) into a chosen channel, with a name entry on the encoder (the stock's RENAME, improved: letters, figures and a space, a cursor, keep or clear); edit a channel's tone, DCS, offset, power and skip from a short channel menu; clear a channel after a confirm. Each edit goes to the store at once (it debounces its own writes).
3. Memory scan: `firmware/scan` glued as `scan-memories` § Fork glue says: a scan key (say which, from the free ones in the key map), memory scan in channel mode and band scan in VFO mode, the SCAN marker and why it stopped, PTT stops it at once. The carrier input in SSB, CW and AM is an S-meter level, a new setting: take the next free config id the coordinator gives you.
4. The link glue for channels (protocol 1.1, `docs/reports/channels-proto.md` § fork glue; added 23:52 UTC): CHAN_INFO_GET to `memmap_chan_info` with the model's limits from the model table, CHAN_READ through `memmap_chan_range` then `memmap_chan_get` per channel then CHAN_END, CHAN_SET to `memmap_chan_set` (only with control, refused during TX), capability bit 9 set. Skip moves from the flags word to the store's extension once `chanstore-fix` gives it an accessor.
5. `tools/panelsim` scenes for channel mode, the name entry and a scan stopped on a signal; the docs: `docs/roadmap.md` 17 and 47 and the coverage rows point to the report.

## Leave alone

No device, no `openocd`, no flashing. The store's code (`firmware/chanstore`) and the stock CAT's wire formats. `firmware/txpolicy/` and the TX check. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes with the new scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Never commit build files (`.d`, `.Td`, `.o`, anything a build writes); if a build deletes a tracked file, say so and leave it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin channels-ui` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/channels-ui.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/channels-ui.md` (at most 50 lines): commits in both repositories, each item with its tests and scenes, the keys used, the flash and RAM the image grew by, what a device run would confirm (switch to channel mode, recall a channel the stock PC software wrote, store and name one, scan stops on a local repeater and PTT stops the scan), Next.

## After

The coordinator merges `channels-ui` (fork first), asks the owner to try channel mode on the radio once an image is flashed, then the next item in `STATUS.md` § Pick up here.
