# tx-policy: TX lock, region lock and region select as settings, inside a fixed hardware TX bound

Agent: pmr171-dev, Opus high. Call budget 70, hard: keep the last 10 for the checks and the report. Written 28 Nov 2026 00:11 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 23 and 24, and the frame for 20 (`docs/roadmap.md`).

## Why

The owner's first-named goal: "opensource firmware working with tx lock and unlock in the settings page, and a region select." TX lock and region lock are settings, off by default, each user's own choice. TX always stays inside what the filters and PA cover, and that bound is not a setting. This job builds that policy as a portable, tested module and wires it into the fork's TX path and settings menu. Nothing transmits yet.

## Read only

- `STATUS.md` § Decisions in force (the lock lines); `CLAUDE.md` (the TX lock line).
- `docs/stock-firmware.md`: the `SET › OUT-BAND-EN` row (about line 58) and gap 10 (about line 180).
- `docs/reports/rf-switch.md` § filter edges, and the RF lines in `docs/hardware-reference.md` § Hardware.
- `firmware/Makefile` and one existing module (`firmware/channel/`) for the style; `firmware/test/`.
- Fork, branch `pmr171`: `mchf-eclipse/Makefile:208-236` (how `firmware/` modules are linked in); `drivers/ui/radio_management.c:906-960` (`RadioManagement_SwitchTxRx`: `tx_ok` from `RadioManagement_ValidateFrequencyForTX` at line 950); `radio_management.h:318-326` (`tx_disable`); `hardware/uhsdr_board.h:474-476` (`TX_DISABLE_*`); the config menu (`drivers/ui/menu/`, find `CONFIG_TX_DISABLE`); UHSDR's out-of-band TX setting (`CONFIG_TX_OUT_ENABLE` in `ui_menu_internal.h:117`, flag `FLAGS1_TX_OUTSIDE_BANDS` in `uhsdr_board.h:496`).

## What the code does now

- `firmware/` holds portable C11 modules (`cat/`, `channel/`) with host self-tests: `make -C firmware check test`. The fork links them under `-DPMR171_CAT`.
- UHSDR has a TX-disable setting and an out-of-band TX setting, and checks the frequency in `RadioManagement_SwitchTxRx`. Nothing knows the PMR-171's hardware bound.

## What to change

Worktree `~/Work/pmr171-wt/tx-policy`, branch `tx-policy` here, with the fork at its `uhsdr/` on branch `tx-policy` from `origin/pmr171`. The coordinator makes both and sets the commit identity.

1. `firmware/txpolicy/` (portable C11, no hardware): one check, `frequency + mode -> allowed, or refused with its reason`, in this order: the hardware bound (always), TX lock, region lock.
2. Hardware bound: a const table, compiled in, with no setter at run time. Ranges are the manual's TX coverage cut to the filter edges (`docs/reports/rf-switch.md`), each row naming its source and marked provisional until the PA limits are read (roadmap 20). Outside every range, TX is refused whatever the settings say.
3. Settings: TX lock (off by default) and region lock (off by default), and a selected region (none by default). Turning region lock on with no region picked is refused by the setter, with a reason the menu can show.
4. Region band plans: amateur allocations per region as data (ITU Regions 1, 2 and 3, plus Canada and the US to start), each with its public source named in a comment. Plain facts, no legal commentary (`CLAUDE.md`).
5. Host tests in `firmware/test/` covering every refusal and the defaults, wired into `make -C firmware check test`.
6. The fork, with `-DPMR171_BOARD`: the module linked in as the CAT modules are; `RadioManagement_SwitchTxRx` refuses TX when the module refuses; TX lock is UHSDR's user TX disable; UHSDR's own out-of-band TX setting is replaced by region lock; three entries in the config menu (TX lock, region lock, region), saved in the config store. The boot-test image stays as it is.

## Leave alone

No device, no flashing. Anything that drives TX hardware (PTT, PA, expander bits): later jobs. Screens beyond the three menu entries (band plan display is release 0.4). `pmr171/`. Commit nothing from `vendor/` or `swd/`.

## Checks

- `make -C firmware check test`; `tools/build-uhsdr.sh both` unchanged (5 and 40 warnings); `firmware-pmr171` and `firmware-pmr171-boot` pass their checks.
- One heavy build at a time: `pgrep -c make` before each build; if another runs, wait in a loop capped at 20 minutes that says why it gave up.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin tx-policy` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

All checks pass on the final commits. Report at `docs/reports/tx-policy.md` (at most 80 lines): commits in both repositories, the check order, the bound table with sources, the regions included, the menu entries and their defaults, what waits on the PA limits, Next.

## After

The coordinator merges `tx-policy` into `master` here and `pmr171` in the fork.
