# broadcast-fm: the RADIO chip as a broadcast FM receiver in our firmware, with seek and presets

Agent: pmr171-dev, Opus high. Call budget 60, hard: about 14 for `firmware/fmchip` and its tests, 10 for the fork's chip glue, 8 for the audio switch and the TX refusal, 10 for the settings and menu entries, the last 18 for the builds, the checks and the report. Written 29 Nov 2026 19:08 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. Roadmap items 41 and 35 (`docs/roadmap.md`), `docs/reports/radio-trace.md` § Lines for a broadcast FM job. Config ids 513-529 are yours (494 was the last id taken on 30 Nov 2026); take only what you need, from 513, and say in the report which you used.

## Why

The stock's RADIO app tunes a separate RDA5807-family chip on the expander bus and switches its audio to the speaker with expander bits; it saves only the last frequency and volume and has no seek, presets, stereo or signal display (`docs/reports/radio-trace.md`, high on the calls). Ours has no broadcast FM at all. This job carries the stock's function and adds station seek and presets; the full-screen app waits for the launcher (item 35).

## Read only

- `docs/reports/radio-trace.md` (all of it, about 50 lines), `docs/hardware-reference.md` (search "RDA5807", "Broadcast FM audio"), `docs/reports/expander-bus.md` (the expander writes our image allows and how the glue checks them), the RDA5807M datasheet's register map (public; use its start values, not the stock's tables).
- `firmware/softi2c/` (the EEPROM guard), `firmware/expander/`, `firmware/` for the module and test style.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_expander_glue.[ch]` (the one bus handle; how the Si5351 calls share it), `ui_configuration.[ch]` (how usb-glue and the jobs since added config ids at the end), the PTT and TX entry points the glue already hooks, open by function.

## What to change

Worktree `~/Work/pmr171-wt/broadcast-fm`, branch `broadcast-fm` here, the fork at its `uhsdr/` on branch `broadcast-fm` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`; the plain `firmware` build stays as upstream.

1. `firmware/fmchip` (new, portable C11, host-tested): the chip over a write/read callback at 7-bit 0x11 (random access, as the stock's RADIO driver uses), and no other address. Read the chip id first and refuse to start on an unknown one; power up with the datasheet's start values; band 87.5-108 MHz (the stock's 88-108 inside it), 100 kHz spacing; tune by channel and report done on the STC bit, polled from a tick, never a busy wait; seek up and down with the seek-fail bit handled and the band ends wrapping; volume 0-15; read RSSI and the stereo bit; power down. Host tests against a fake chip: each register write in order for power-up, tune, seek, volume and power-down; the id check; a seek that fails; only address 0x11 on the bus; a frequency outside the band clamped.
2. Fork glue: the chip on the existing soft I2C handle in the expander glue, the same way the Si5351 calls share it, so the EEPROM guard covers it. Polled from the main loop's tick; no I2C transaction while the expander or Si5351 code holds the bus.
3. Fork, the audio switch: on open, the expander bits radio-trace found (exp 0 bit 14 low, the exp 5 source bit for the board variant, exp 0 bit 10 high), on close the reverse and the receiver's own source restored. The exp 5 bit by board variant and every bit in a table keyed by model id and board variant (TBR-119 and Q900 rows unknown). The exp 5 low nibble: set the stock's RADIO code only if radio-trace's report gives it and it is not one of the TX codes; otherwise leave it at the receive value and say so. Each bit goes on the full image's expander allow-list only in this set-up. While broadcast FM is open, PTT, CAT TX and every other TX request is refused in the glue before the TX hook (no TX change beyond a refusal), and a refused request leaves FM open.
4. Fork, settings: new config ids at the end, after the last id at your base (no existing id or default changes): FM on/off (not saved on: start-up is always off), frequency (default 93.8 MHz, saved), volume (default 6, saved), and eight presets (empty by default), with menu entries in a PMR-171 group: on/off, tune, seek up and down, volume, save and recall a preset, and a read-only line for RSSI and stereo if the menu code allows one cheaply (say if not). The stock keeps frequency and volume in ids 32 and 33, which mean other things in UHSDR: ours keeps UHSDR's meanings, and a host test checks the import table takes neither.
5. `docs/hardware-reference.md`: one line for the chip as our firmware drives it.

## Leave alone

No device, no `openocd`, no flashing. `firmware/txpolicy/` and every TX-side bit beyond the refusal in item 3. The app launcher (item 35): no new screen. RDS (a later job, if the chip id says the part has it). The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no copied tables, no values from this unit.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `tools/pinmap/check.py` after the builds (it reads `build/uhsdr/fw-i40h7.elf`: keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes, 5/5 scenes.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin broadcast-fm` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/broadcast-fm.md` at your first commit and keep it current (items done with their commits, the new ids, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Report at `docs/reports/broadcast-fm.md` (at most 50 lines): commits in both repositories, each item with its tests, the new config ids, the expander bits and what was left at the receive value, the warnings, what a device run would confirm (the chip id reads, a local station plays from the speaker, seek stops on stations, the receiver's audio comes back on close, PTT does nothing while FM is open), Next.

## After

The coordinator merges `broadcast-fm` (fork first), then the next item in `STATUS.md` § Pick up here.
