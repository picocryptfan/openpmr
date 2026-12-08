# music: the MUSIC app, the stock's Bluetooth audio kept and improved

Agent: pmr171-dev, Opus high (audio routes on the same expanders as the TX switching). Call budget 60, hard: 8 for reading, 32 for the work, 20 for the checks and the report. Run times on this busy machine: a build 3-6 min (builds queue on a lock), panelsim 15-25 min, `make -C firmware check test` 30-45 min. Run each long one detached with a summary file (as `/home/user/.claude/jobs/8d7d82b5/tmp/sv-chain/chain.sh` does) and wait in calls of at most 280 s; the waits count in the budget. Never hand back with a run going. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. Never guess (a hard rule since 8 Dec 2026). Written 8 Dec 2026 22:46 UTC by the coordinator.

## Why

The owner asked for work on the built-in apps. MUSIC is a tile that opens the "not built" page. `docs/reports/apps-state.md` (master) puts it next: the Bluetooth route exists in the glue (`Pmr171Audio_Music`). The stock's MUSIC plays a phone's music over Bluetooth to the speaker (`docs/reports/bt-modes.md` lines 17-41: the toggle `0x08058D28`, "Bluetooth audio on", the volume commands, the audio route on expander 0 bits 8/14 and expander 2 bits 11-13). The owner, 30 Nov 2026: closing MUSIC on the stock leaves the phone connected and playing; ours ends it (roadmap item 40).

## Start

Worktree `/home/user/Work/pmr171-wt/music`, branch `music` in both repositories (main 0fa587c6, fork eea147a2: apps-join, settings rows 16-bit, `EEPROM_FIRST_UNUSED` 816). `acall-2` works beside you in uiapps and panelsim: keep your uiapps edit to the MUSIC row and its screen, and add your panelsim scene in its own file or block so the merge is easy. Read by search and ranges: `bt-modes.md`, `bt-link.md`, `firmware/btmod/`, the glue's `Pmr171Audio_Music` and the route table.

## Build

1. **The screen**: the MUSIC tile opens it: Bluetooth audio on or off, the link state the module reports, volume (the module's own command for its family, A or B as `bt-modes.md` names them; where a family's command isn't known, say so and leave that family's volume at the stock's fixed value), play/pause and next/previous only if the module's command set is known to do them (else left out and said).
2. **Ending it**: leaving the screen, a PTT press or any TX request turns Bluetooth audio off and the route back to receive before anything else, as the owner asked; every TX check holds, and the route's expander writes never interleave with the TX switch's.
3. **Settings**: a volume row if the module takes one (ids from 816), in a MUSIC or Bluetooth group, the web app showing it as other rows.
4. **Tests**: host tests for the route on and off, the end on each cause, the volume command per family; a panelsim scene; each shown failing with its code taken out (say which edit).

TX Lock's default and the TX range's default stay exactly as they are; every TX check and protection holds. Sound files on a stick and recording are not in this job.

## Leave alone

Calibration data, the EEPROM, `tools/swd/`, `firmware/txswitch/`, `firmware/eepromcal/`. Sectors 0, 14 and 15 and the serial EEPROM: never erased or written. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/mus-*`. Every run through `tools/capped.sh`.

## Checks

On your final code: `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-rx` (rc 0, warnings at most 36, layout ok, pins ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/music-<fork hash>.elf`, checked to exist), panelsim (it fails to link on your base, 8 A-CALL glue functions; `acall-2` is fixing that: if it still fails only on those 8, say so and run the rest), `node --test web/test/`, `make -s -C firmware check test FLASH_SRC=/nonexistent`: rc 0 with counts. Master's `test_txswitch` was updated after your base (6d72d712): failures on its lines 24-28, 71, 119 or 304 are that: say so, don't change it. Commit and push after each item, in both repositories where both change. Report `docs/reports/music.md`, at most 25 lines: what was built with file:line, the module's commands and their source, tests and whether each failed before, checks with counts, the ELF, Next. Hand back at most 4 lines.
