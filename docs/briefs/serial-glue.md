# serial-glue: CAT on the RS-232 port, each reply on its frame's own port

Agent: pmr171-dev, Opus high. Call budget 53, hard: about 8 for the port per frame, 3 for 0x0B's byte 11, 14 for the UART7 driver, 6 for the FT-817 split, 4 for the tables, 2 for the doc, the last 16 for the builds, the checks and the report. Written 29 Nov 2026 17:47 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 17 and 28 (`docs/roadmap.md`), items 1, 2, 5, 6 and 7 of `docs/reports/uart-trace.md` § What our firmware needs. Bluetooth (items 3 and 4) is a later job.

## Why

The stock answers CAT on UART7 (PF6/PF7, 9600 8N1, likely the RS-232 jack) with the same frames as on USB-C, and takes FT-817 5-byte commands there too (`docs/reports/uart-trace.md`). Ours has CAT on USB only. The stock keeps one "last port" byte for every reply, so a frame on one link can send its reply out another; ours should keep each link's state apart.

## Read only

- `docs/reports/uart-trace.md` (all of it, 70 lines); `docs/reports/cat-fix.md` and `docs/reports/usb-glue.md` (what they changed in `firmware/cat` and the glue).
- `firmware/cat/` (`cat_proto.h` whole; the receive and send entry points by function) and its tests; `firmware/txpolicy/` (the check every TX request goes through).
- Fork, branch `pmr171`: `mchf-eclipse/drivers/pmr171/pmr171_cat_glue.[ch]` (the A5 and FT-817 split usb-glue made), the H7 UART HAL and how UHSDR sets up a UART with DMA (open by function), `docs/pin-map.md` rows PF6 and PF7 (also set up as SAI1 on the OVI40 base) and the pin check (`tools/check-pmr171-pins.py`).
- How the tune limits get the model id and board variant (`firmware/rfpath/rfp_tune.h`, its caller in the fork).

## What to change

Worktree `~/Work/pmr171-wt/serial-glue`, branch `serial-glue` here, the fork at its `uhsdr/` on branch `serial-glue` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/cat`: cat-fix already sends each reply on the interface of the `cat_rx()` call that completed its frame (`enum cat_iface`), but one parser serves every interface. Give each interface its own receive state (USB, RS-232, and room for Bluetooth and the network), so bytes on one never break a frame on another. Host tests: two ports with interleaved frames each get their own replies; a frame split across bursts on one port while the other port talks.
2. Fork: UART7 on PF6/PF7, 9600 8N1, DMA receive with idle-line events into a ring, drained in the main loop into the same split as USB (A5 frames to `firmware/cat`, the rest to UHSDR's FT-817 driver, told apart by the A5 sync, never by burst length). Replies on UART7 by interrupt or DMA, never blocking the main loop. PF6/PF7 lose any SAI1 set-up from the OVI40 base; the pin check knows it.
3. A saved setting for the RS-232 link: on by default at 9600, with UHSDR's usual baud choices, as a new config value id at the end (no existing id or default changes).
4. Pins, baud and port in the per-model, per-board tables, as the tune limits are keyed. USART3 stays untouched (its connector is unknown).
5. `docs/hardware-reference.md`: the serial ports from uart-trace's table, in our own words.
6. `firmware/cat`, 0x0B's byte 11: it holds the VFO, 0 for A and 1 for B, not on-channel as ours guesses (`docs/reports/settings-trace-3.md` § 5, high; Hamlib and PanCAT read it that way). Rename `on_channel` in `cat_status.[ch]` to the VFO, fill it from the glue's VFO A/B state, and bring the status tests and `make -C firmware hamlib` to the stock's meaning.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/` and every TX-side bit: PTT over CAT on UART7 calls the existing TX hook only, so it goes through the TX policy check; no new TX path. USART1 and the Bluetooth module, USART2 and UART4 (GPS), USART3. The config store code, sectors 0, 14 and 15 and the serial EEPROM. `pmr171/`. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`.
- `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4 and links no UART7 code. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin serial-glue` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/serial-glue.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/serial-glue.md` (at most 50 lines): commits in both repositories, each item with its tests, the warnings, what a device run would confirm (an A5 status request at 9600 on the RS-232 jack gets its reply there and nowhere else; Hamlib's PMR-171 model 40001, with the link's baud set to its 115200, and its FT-817 model answer there), Next.

## After

The coordinator merges `serial-glue` (fork first), then the next item in `STATUS.md` § Pick up here.
