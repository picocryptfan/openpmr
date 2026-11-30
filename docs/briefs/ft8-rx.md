# ft8-rx: FT8 and FT4 decoding on the radio, shown on the link and the web app

Agent: pmr171-dev, Opus high (code that runs on the radio in the audio path and the main loop). Call budget 60, hard: about 10 for reading, 30 for code and tests, 8 for builds, the last 12 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 09:47 UTC by the coordinator. Building lane, both repositories. Config ids from 523 are yours (`EEPROM_FIRST_UNUSED` is 523; the store holds up to 0x3ff on the PMR-171): take at most 4, and say which.

## Why

The owner's measure of done is every ham radio mode on the radio and a phone or laptop, with no other software (29 Nov 2026; `docs/coverage.md`). FT8 is the most used digital mode, and `docs/reports/coverage-design.md` puts FT8 and FT4 second of its ten. `ft8-host` built the portable part (`firmware/arena`, `firmware/ft8` on ft8_lib, host-tested; `docs/reports/ft8-host.md` § What the fork glue needs). This job puts the receive half on the radio. Sending comes in a later job, after a review.

## Read only

- `docs/reports/ft8-host.md` (all, 50 lines), `docs/reports/coverage-checks.md` § the banks, the bus masters and the arena (lines 6-9, 46-47), `docs/reports/aprs-modem.md` (how its glue taps UHSDR's audio).
- `firmware/arena/`, `firmware/ft8/`, `firmware/oproto/`; `docs/protocol.md` (the message list and how a push stream is framed).
- The fork, open by function: the linker script, UHSDR's audio interrupt and its 12 kHz decimated path (`ads.decimated_freq`), the packet glue's audio tap, the RTC driver, the main loop where other glue polls.

## What to do

1. **The arena on the radio:** 256 KiB in SRAM1+SRAM2 (0x30000000), clocks enabled (RCC_AHB2ENR bits 29 and 30) before `arena_init` at boot. Nothing else is placed there: check the linker script and the ELF, and add the region to `tools/check-pmr171-layout.sh` so a later static landing in it fails the check. Say which DMA masters reach it and whether any audio DMA buffer sits there.
2. **The audio feed:** in USB, the 12 kHz path's samples are copied into a small ring in the audio interrupt (a copy only, no decode work there), and the main loop drains the ring into `fx_feed` with each block's time. No feed while TX is on or FT8 is off. A host test for the ring (wrap, overrun counted, not blocking).
3. **The decode in slices:** each main-loop pass does at most a bounded share of the decode (a few candidates, or a time budget you can measure), so keys, the link and the TX protection never wait seconds. Host test: the sliced decode gives the same list as the whole one. Say in the report what bounds a slice and the estimate for the M7.
4. **The clock:** UTC from the RTC if the board's runs (say how you know), plus the offset from the link (`fx_set_offset`), so the web app's clock sync sets it. Without either, decoding still runs and the report says what slot timing it uses.
5. **On and off:** a menu item (FT8, FT4 or off; off by default) claims the arena while on and releases it when off; nothing else claims it today. Any id it needs, from 523.
6. **The protocol:** a decode-list message per slot (slot, mode, then per line SNR, dt, Hz and text) as a push, and commands to start FT8 or FT4, stop, and set the clock offset. `docs/protocol.md` updated; host tests in `firmware/oproto`.
7. **The web app:** an FT8 view listing each slot's decodes, with the demo radio sending made-up decodes; tests in `web/test`.
8. **Report** `docs/reports/ft8-rx.md`, at most 50 lines: each item with its tests and commits, the ids, the RAM and flash used, the warnings, what a device run would confirm (decodes on 14.074 MHz on the owner's antenna, the main loop's longest pass while decoding, the clock), Next.

## Leave alone

- Sending: no `fx_tx_*` call and no key-up path. The sequencer's TX side waits for `ft8-tx` and its review. The `-DPMR171_RX_ONLY` image may carry the decoder; a host test or an `nm` check shows no `fx_tx_` symbol is reachable in it.
- No device calls. The TX check, `firmware/txpolicy`, the protection paths, flash sectors 0, 14 and 15 and the serial EEPROM.
- The radio's own FT8 screen: it waits for a trace of the stock's view.
- `image-review` reads the last three merges meanwhile (read only): no conflict.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes; the web tests (`web/test`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time: the script holds a machine-wide lock, so never start a second build while one of yours runs. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass. If a build gives up (exit 3), run it once more, then report it. Give long runs a `timeout` that fits a build waiting on the lock (900 s or more), so they aren't cut off.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin ft8-rx` the first time).
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/ft8-rx.md` at your first commit and keep it current (items done with their commits, the ids, the warnings, a Next line with the exact next step). Commit it docs-only and push it in the same command as each commit, inside a command you run anyway, never a call of its own. A usage limit can stop you without warning, and the next job carries on from your last push.

## Done when

All checks pass on the final commits. Branch `ft8-rx` is pushed in both repositories: worktree `~/Work/pmr171-wt/ft8-rx` from local `master` (`ebb337c` or later), the fork's at `~/Work/pmr171-wt/ft8-rx/uhsdr` from local `pmr171` (`942c56dc` or later). Hand back at most 10 lines.

## After

The coordinator merges `ft8-rx` (fork first). Then `ft8-tx` (the sequencer's sending through the TX check), with an Opus xhigh review before any image that sends.
