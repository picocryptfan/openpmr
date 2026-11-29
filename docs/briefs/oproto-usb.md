# oproto-usb: our open protocol on the radio's USB serial port, beside the stock CAT

Agent: pmr171-dev, Opus high. Call budget 55, hard: about 8 for the receive split and the link state, 8 for the RTS rule and its host test, 8 for PTT and the accept prompt, 10 for state and the spectrum stream, the last 21 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 21:43 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 51 and 75, `docs/protocol.md`, `docs/reports/open-protocol.md` § Next.

## Why

`open-protocol` defined the protocol and a host-tested codec (`firmware/oproto`, shared vectors in `firmware/oproto/vectors.json`), but nothing on the radio speaks it yet. This job puts it on the USB serial port beside the stock CAT, so the web app can connect over USB. The RTS rule matters most: opening a serial port can raise RTS, which UHSDR's FT-817 loop takes as PTT, and opening our web app must never key the radio.

## Read only

- `docs/protocol.md` (all, about 94 lines), `docs/reports/open-protocol.md` (all: the RTS rule, To check), `docs/reports/usb-glue.md` (the receive split in `CDC_Receive_FS`), `docs/reports/serial-glue.md` (`cat_ports`, a receive state per link), `docs/reports/tx-fixes.md` (the TX entry and the watchdogs every key-up meets), and `docs/reports/cat-spectrum.md` if it merged before you (its 512-point source: use it, don't build a second).
- `firmware/oproto/`, `firmware/cat/` for the style.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_cat_glue.[ch]`, the USB CDC receive and line-state code, UHSDR's FT-817 driver's virtual RTS PTT, `RadioManagement_Request_TxOn`, UHSDR's spectrum display values, open by function.

## What to change

Worktree `~/Work/pmr171-wt/oproto-usb`, branch `oproto-usb` here, the fork at its `uhsdr/` on branch `oproto-usb` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. The receive split: packets starting `C3 5A` go to an `oproto_link` for USB (through `oproto_link_wants`), A5 A5 to the stock CAT as now, the rest to the FT-817 driver. First check that no FT-817 command UHSDR's driver reads can start with 0xC3 (`open-protocol` § To check) and say what you found.
2. The RTS rule (`docs/protocol.md` §6.5), as a pure function in `firmware/` with a host test of every case (an opening, a late rise, DTR low, a HELLO seen, a fall unkeying at once), and the fork's virtual RTS PTT going through it. RTS PTT stays behind the same TX check. Check whether Hamlib lowers RTS after opening when its PTT is RTS (its source or `docs/reports/hamlib-check.md`) and say.
3. PTT from the link: only after the operator accepts the client on the radio (a prompt on the screen naming the link; one key accepts, another refuses, and the client stays listen-only until then), through `RadioManagement_Request_TxOn` and the TX check, dropped by the keep-alive (`oproto` keep-alive, 250/1000 ms) and when the port closes. A refused or listen-only PTT gets the protocol's error and changes nothing.
4. State: HELLO and the capability list, get and set for frequency, mode, filter and power, the meters pushed, each through UHSDR's own calls. The spectrum push from UHSDR's 512 points through `oproto_reduce` at the client's rate and point count. Sends never block the main loop: when the CDC is busy, drop the spectrum frame and keep the latest state.
5. `docs/hardware-reference.md` or `docs/stock-firmware.md`: one line saying the USB port carries both protocols.

## Leave alone

No device, no `openocd`, no flashing. Bluetooth and the LAN (later jobs), audio frames, the web app. `firmware/txpolicy/` and the TX check itself; the stock CAT's answers. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin oproto-usb` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/oproto-usb.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own.

## Done when

All checks pass on the final commits. Report at `docs/reports/oproto-usb.md` (at most 50 lines): commits in both repositories, each item with its tests, what you found on 0xC3 and on Hamlib's RTS, the warnings, the flash and RAM the image grew by, what a device run would confirm (the web app connects over USB, opening the port keys nothing, the accept prompt shows, the spectrum moves with the band, a stock CAT program still works beside it), Next.

## After

The coordinator merges `oproto-usb` (fork first), then an Opus xhigh review of its PTT path before any image with it is flashed, then the next item in `STATUS.md` § Pick up here.
