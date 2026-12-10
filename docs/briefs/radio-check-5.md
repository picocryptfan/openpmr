# radio-check-5: link-fix and cat25-regionx on the radio (0x42, CHAN_READ, Import channels, CAT 0x25), 0x49 with a made-up key, the flash error flags

Agent: pmr171-dev, Opus high (device rows and judging what fails). Call budget 45, hard: 6 for reading, 8 for the script, 22 for device rows, 9 for the report. Past about 150k tokens of context with work left: commit, push, write what's left and stop. Never guess (a hard rule since 8 Dec 2026): each result with its evidence; what a row can't show is said to be not known. Written 10 Dec 2026 by the coordinator.

## Why
radio-check-4b (`docs/reports/radio-check-4.md` § radio-check-4b) found four failures; `link-fix` (`docs/reports/link-fix.md`: read it whole, its radio rows above all) fixed three; `cat25-regionx` (`git show origin/cat25-regionx:docs/reports/cat25-regionx.md`) added CAT 0x25 (the display layout). The ELF: `/home/user/.claude/jobs/8d7d82b5/tmp/rc5/merge16-5f3048bc.elf` (master 1cd9a96b, fork 5f3048bc: merge 16, built by its merge check, whose host tests are still running; the coordinator tells you if they fail). Also `docs/hardware-unknowns.md` row 67: flash SR1 RDPERR and RDSERR and SR2 RDPERR were seen set after radio-check-4b, cause not known.

## Start
Worktree `/home/user/Work/pmr171-wt/radio-check-5`, branch `radio-check-5` (main only). Read by search: `docs/device-runs.md` § Guards; radio-check-4b's section and its scripts in `/home/user/.claude/jobs/8d7d82b5/tmp/rc4/` (`rc4b.py`, `rc4.py`: reuse them); `docs/protocol.md` for KEY_SET (or however a hop key is loaded) and HOP_STATE; `docs/reports/cat-hop.md`.

## Rows, in one script under `$CLAUDE_JOB_DIR/tmp/rc5/`
1. **Install**: the radio is free (no `openocd`, `fuser /dev/ttyACM0` empty); `tools/swd/run.py flash-boot-test <elf> --write` (never sectors 0, 14, 15 or the serial EEPROM; the store stays); `pmr171_calib_imported` reads 1; `diag` no problems. Then FLASH SR1 and SR2 read (read only) right after the boot.
2. **0x42**: from VFO, 1 then the chanui state (channel mode, no list) and the RX frequency; 0 then VFO; 2 ignored.
3. **CHAN_READ of all 1000 at once**: every frame in order and CHAN_END last; the time it took. FLASH SR1/SR2 read after it.
4. **Import channels** through link-fix's route (the question, then the run), then counts as radio-check-4b took them: ours against sector 14 read by SWD (read only, deleted at the end). FLASH SR1/SR2 read before and after the SWD read of sector 14.
5. **0x49 with a made-up key**: load a made-up hop key (random bytes you make, never a real one, never committed), 0x49 on, HOP_STATE on; 0x49 off, HOP_STATE off; then remove the made-up key and read that it is gone.
6. **CAT 0x25**: 0, 1, 2 each echoed and ours' layout read back (by the setting or the link's state), 3 echoed with the layout unchanged; the layout put back as it was.
7. **Receive on 40 m USB** and the end state: 3.503 MHz LSB, Hop off, VFO mode, split, RIT and XIT off, "USB control" Allow, the store valid (`tools/swd/run.py verify-store` or the command that gives a verdict), `diag`.

Receive only: never press PTT, long 1-4, TUNE or hold `.`; no CAT 0x00, 0x07, 0x0C, 0x21, 0x50, 0x51 or 0x65; no key-up of any kind. No flash write but the install. No SWD write at all after the install (the flags are read, not cleared). No channel content, frequency, name or key in anything committed: counts only.

## Leave alone
Code, `uhsdr/`, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `vendor/`, `swd/`. Scratch only under `$CLAUDE_JOB_DIR/tmp/rc5/`.

## Report
`docs/reports/radio-check-5.md`, at most 30 lines: each row pass or fail with its evidence, the flash flags at each read (which step set them, if any: add it to row 67 of `docs/hardware-unknowns.md` in one line), each failure's likely cause (file:line). Commit and push branch `radio-check-5`. Hand back at most 4 lines: the failures first.
