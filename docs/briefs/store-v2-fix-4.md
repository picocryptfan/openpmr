# store-v2-fix-4: the Reset store row in Settings, its confirm and restart; the closed-store note checked on screen

Agent: pmr171-dev, Opus high (the owner's settings, keys and channels). Call budget 45, hard: 6 for reading, 27 for the items and their tests, 12 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/store-v2`, branch `store-v2` in both repositories (main 922b5c6a, fork 32ebf04d). Read `docs/reports/store-v2.md` "Fix job 3" and its Next (search the headings), then by grep and ranges: `Pmr171Chan_Closed`, `Pmr171Chan_ResetStore`, the firmware update row and its confirm (`UA_A_FWUPDATE`), the Settings › System rows and how panelsim drives a confirm scene.

1. **Reset store** (the owner said yes, 8 Dec 2026): a Settings › System row shown only while `Pmr171Chan_Closed()`, opening a confirm built like the firmware update's: "Channels not in the app's backup are lost. Settings and keys come back from the old page (10-11)." Yes: `Pmr171Chan_ResetStore()`, then a restart; No or back: nothing changes. Refused in TX, as the function already is. Over the link too, if the link already offers the firmware update's confirm the same way (say which).
2. **The note**: show that "STORE NOT MOVED, TX OFF: RESTART" and "TX off: store" fit on the screen in a panelsim scene; shorten the text if not.
3. Panelsim scenes: the row hidden with the store open, the row and the confirm with it closed, the note. Each check shown failing with its behaviour taken out (say which edit).

Only sectors 12-13 are ever erased; 10-11 are read; 0, 14, 15 and the serial EEPROM never written. TX Lock's default and the TX range's default stay as they are; every protection holds.

Other jobs run beside you: `nor-flash`, `hw-unknowns`, `tuner-switch`. Stay out of their files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/sv4-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, guard checks ok, bank 1 free stated, floor 65,536 B; ELF to `/home/user/Work/pmr171-open-source/build/flash/store-v2-<fork hash>.elf`, checked to exist), your new scenes alone through panelsim's scene filter if it has one (say if not), and `test_chs2`/`test_flash_store` if you touch their code. The whole panelsim and `make -s -C firmware check test` are run by the coordinator after you hand back: don't start them. Commit and push after each step, in both repositories where both change. Report: a section "Fix job 4" in `docs/reports/store-v2.md`, at most 12 lines, and update its Next. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
