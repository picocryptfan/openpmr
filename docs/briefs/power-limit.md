# power-limit: a watt limit that stops TX and says what to lower; our TX state reported over the USB link

Agent: pmr171-dev, Opus high (a TX protection). Call budget 80, hard: 8 for reading, 47 for items 1-3, 25 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 18:53 UTC by the coordinator.

## Why

The owner, 8 Dec 2026: PA bias will be settable "with a power safety trigger (say 21w on HF and 6w on vhf/UHF. So pa bias doesn't break anything, telling the user to lower specific settings or turn off the watt protection all together"; and "We also have to assume stock can potentially be broken." The limit goes in today's release; the PA bias rows come in the next build. Also: RF during TX stops the SWD probe, so TX tests need our build to report its own TX state over the USB link.

## Start

Worktree `/home/user/Work/pmr171-wt/power-limit`, branch `power-limit` in both repositories (main 38174e79, fork 83bee5f6: tx-power). Read by search and ranges: `docs/reports/tx-power.md`, `tx-review-2.md`, `tx-recheck.md`, `tx-indicator.md`, `firmware/txprotect` and its glue (how the SWR trip samples, latches and unkeys), `firmware/txrefuse`, the forward power reading (its calibration and coupling), the Settings app's Transmit group (`firmware/settings`, `uiapps`), `docs/protocol.md` (METERS 0x23, PTT_STATE 0x31), `web/`.

## What to do

1. **Watt limit**: two settings, HF (default 21 W) and VHF/UHF (default 6 W), in whole watts, plus "Watt limit" on/off (default on); in Settings › Transmit, over the link and in the web app, kept in the store as every setting is (new ids: check which are free). While keyed, forward power above the band's limit for the time the SWR trip uses (same sampling and latch style) unkeys fully at once and shows a message naming the cause and what to do, for example "TX STOPPED: 24 W OVER 21 W HF LIMIT. LOWER POWER OR TURN WATT LIMIT OFF" (the screen's width decides the wording; the PA bias rows join it in the next build); the link gets PTT_STATE with its own reason code (`firmware/txrefuse`'s table, the web text, `docs/protocol.md`). Off means no watt trip; the SWR, temperature, battery and TX timer trips hold whatever it is set to. Add it to `development/hidden-settings.md` nowhere (it's a visible setting) but name it in `docs/stock-firmware.md` as ours, not the stock's.
2. **TX state over the link**: while keyed, at 4 Hz or more on the METERS stream (or a new message if METERS can't carry it; say which), our firmware sends: the path (HF or VHF/UHF), PB1 and PA9 as driven, both DAC1 values as written, the power factor in use, forward and reflected power, SWR, the temperature and supply readings, and the TX frequency and mode. Documented in `docs/protocol.md`, decoded by the web app (a small TX panel), host-tested.
3. **The power reading's honesty**: say in the report how forward power is computed (file:line, which calibration), and whether it is known to match a real meter (it isn't yet: the owner's external meter will check it).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. Each behaviour with a host test or panelsim check shown failing with it taken out (say which edit). Stay out of the DAC computation and the calibration import (`tx-cal` runs beside you in `firmware/txswitch` and the import code; join its work at merge time, not before).

## Leave alone

Calibration data, the EEPROM, `tools/swd/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/pl-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/power-limit-<fork hash>.elf`, checked to exist), panelsim, `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Commit and push after each item, in both repositories where both change. Report `docs/reports/power-limit.md`, at most 25 lines: per item what was built with file:line, the new ids and reason code, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
