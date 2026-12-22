# store-v2-fix-5: review 3's findings, before the merge

Agent: pmr171-dev, Opus high (the owner's settings, keys and channels; flash erases). Call budget 40, hard: 5 for reading, 25 for the fixes and their tests, 10 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

Worktree `/home/user/Work/pmr171-wt/store-v2`, branch `store-v2` in both repositories (main 4567cb0f, fork 1d21cdae). Read `docs/reports/store-v2-review-3.md` (all of it), then the code it names by ranges.

Fix, each with a test or panelsim check shown failing before (say the edit or the old result):
1. The Reset store question's text (uiapps.c:152-156): say truthfully that settings and keys go back to those saved before the move, so later changes are lost, as well as channels not in the app's backup; it must fit (panelsim's text-fit check).
2. Link keys must not answer the Reset store question (uikeys_glue.c:760-772): drop them as for the firmware update's question, and make the comment true.
3. The store mark counts only faults raised by the store's own code in thread mode, not faults inside unrelated interrupts (fault.c:158-160).
4. The question's state cleared when its page closes, Restore included (uiapps_glue.c:1575-1590).
5. A hang inside the store: if the watchdog resets the radio while the store mark is set, count it as a store fault (read the mark and the reset cause before the boot clears the mark). If this can't be done safely within the budget, say why and leave it for later.
6. Tests the review found missing: `Pmr171Chan_ResetStore` refused in TX; LEFT, a long RIGHT, ENC and a link key each leave the question with nothing changed.

Only sectors 12-13 are ever erased; 10-11 are read; 0, 14, 15 and the serial EEPROM never written. TX Lock's default and the TX range's default stay as they are; every protection holds. The DMR PTT question (no caller of `Pmr171TxPolicy_DmrPtt` found): note it in the report's Next, no change.

Other jobs run beside you: `tuner-start`, `integ-9`. Stay out of their files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/sv5-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36, layout ok, guard checks ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/store-v2-<fork hash>.elf`, checked to exist), the host tests you touch (test_chs2, test_flash_store, test_uiapps, the fault and glue tests), panelsim with only your scenes. The whole panelsim and `make check test` are run by the coordinator after you hand back. Commit and push after each step, in both repositories where both change. Report: a section "Fix job 5" in `docs/reports/store-v2.md`, at most 12 lines, and update its Next. Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
