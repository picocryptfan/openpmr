# settings-tx: the stock's out-of-band recall rule and VOX on USB audio as settings in our firmware

Agent: pmr171-dev, Opus high (a path that keys TX with no hand on the radio). Call budget 50, hard: about 8 for the band-recall rule and its tests, 12 for `firmware/vox` and its tests, 10 for the fork glue, the last 20 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 19:55 UTC, brought up to date 30 Nov 2026 09:07 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 21 and 50 (`docs/roadmap.md`), `docs/reports/settings-trace-5.md` § Fork's change list. Config ids 505-512 are yours (`settings-fork` took 495-499, the FM job 513-522; `EEPROM_FIRST_UNUSED` is 523 and the store holds up to 0x3ff on the PMR-171); take only what you need, from 505, and say in the report which you used.

## Why

settings-trace-5 found two TX-side settings ours lacks. OUT-BAND-EN doesn't lift any TX gate: it decides whether a band change or a channel recall pulls a frequency outside the band to the band start plus 3 kHz. VOX keys TX only when the TX audio comes over USB, from a level average against a 0-100 threshold, and drops 50 ticks after the audio stops. The owner's goal is no out-of-band restriction by default, so ours keeps the frequency by default and offers the stock's pull-back as a choice.

## Read only

- `docs/reports/settings-trace-5.md` (all of it, about 40 lines) and `docs/reports/jt-recheck.md`'s corrections to it, `docs/reports/tx-policy.md` (the check order every TX request goes through), `docs/reports/usb-glue.md` (the USB audio source), `docs/reports/link-fixes.md` (how a key-up with no hand on the radio is asked for and refused).
- `firmware/txpolicy/`, `firmware/channel/`, `firmware/` for the module and test style.
- Fork, branch `pmr171`: UHSDR's band change and memory recall (`UiDriver_ChangeBand` or what it is now), its TX audio source and USB audio input level, the PTT entry points the glue already hooks, `ui_configuration.[ch]` (how earlier jobs added config ids at the end), open by function.

## What to change

Worktree `~/Work/pmr171-wt/settings-tx`, branch `settings-tx` here from local `master` (`1d9612f` or later), the fork at its `uhsdr/` on branch `settings-tx` from local `pmr171` (`e1012e4c` or later) (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. The band-recall rule: a portable function (in `firmware/channel` or a small new module, your call) that, with the rule on, moves a frequency outside the band being entered to the band start plus 3 kHz, and with it off returns it unchanged. Band edges from the table UHSDR already uses, not a copied one. Host tests: inside, below, above, the edges, rule off. Fork: a new config id at the end (no existing id or default changes), default off (keep the frequency), a menu entry in the PMR-171 group, applied on band change and memory recall only. It never touches TX: the TX check stays as `tx-policy` built it.
2. `firmware/vox` (new, portable C11, host-tested): enable, threshold 0-100 (0 is off), a level average over the stock's 50-packet window, key when the average passes the threshold, release 50 ticks after it falls below, and a key request only while the TX source is USB audio. Host tests: the threshold both ways, the hang, no key with another source, no key at 0, release when VOX is turned off while keyed.
3. Fork glue: the USB audio input level into `firmware/vox` from UHSDR's own USB audio path, polled from a tick the main loop already has, never in an interrupt. A VOX key request goes in through the same entry and the same TX check as CAT TX, so the hardware bound, TX lock and region lock all apply; a refused request does nothing and is not retried in a loop. Two new config ids at the end: VOX on/off (default off) and the threshold (the stock's default from settings-trace-5, or 50 if it gives none: say which). Menu entries in the PMR-171 group. VOX unkeys when USB audio stops being the TX source, when USB drops, on a protection trip and at the TOT; a refused key-up or a trip clears its request. With `-DPMR171_RX_ONLY` a VOX request is refused like every key-up: a host test shows it.
4. `docs/hardware-reference.md` needs nothing; `docs/stock-firmware.md` gets one line each on how ours differs (the recall default, VOX through the TX check).

## Leave alone

No device, no `openocd`, no flashing. `fm-fixes` runs meanwhile in `firmware/fmchip`, `firmware/expander`, `firmware/btmod` and the fork's FM and Bluetooth glue: keep out of them. `firmware/txpolicy/`'s checks and their order (no change), the hardware bound, the PA and bias code, mic VOX (USB only, as the stock does). The VSWR scan (roadmap 26) and GPS forwarding (waits for the GPS job). The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes; the web tests (`web/test`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time: the script holds a machine-wide lock, so never start a second build while one of yours runs. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass. If a build gives up (exit 3), run it once more, then report it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin settings-tx` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-tx.md` at your first commit and keep it current (items done with their commits, the new ids, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/settings-tx.md` (at most 50 lines): commits in both repositories, each item with its tests, the new config ids and defaults, how a VOX request reaches the TX check, the warnings, what a device run would confirm (band change keeps or pulls an out-of-band frequency per the setting; with the owner at the radio and on their antenna, VOX keys on USB audio and drops after the hang, and does nothing with TX lock on), Next. Hand back at most 10 lines.

## After

The coordinator merges `settings-tx` (fork first). Its VOX path gets the Opus xhigh image review (with `settings-fork` and `fm-fixes`) before any image holding it is flashed, since it keys TX with no hand on the radio. Then the next item in `STATUS.md` § Pick up here.
