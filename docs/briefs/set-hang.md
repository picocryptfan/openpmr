# set-hang: the SET app's help hangs the radio; drop two stock apps; finish panel-speed's checks

Agent: pmr171-dev, Opus high (a hang on the radio, the app list, the display path). Call budget 40, hard: about 5 for reading, 8 for item 1, 6 for item 2, 12 for item 3, the last 9 for the builds, checks and report. Items in this order; stop an item that grows past its share plus 3 and put it in Next. Written 3 Dec 2026 16:15 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

## Start

Worktree `/home/user/Work/pmr171-wt/set-hang`, branch `set-hang` in main and the fork (`uhsdr/`), both started from `panel-speed`'s heads (main 32b5f1c6, fork a8b5f839), so this job carries panel-speed's work and finishes it. Read `docs/reports/panel-speed.md` (25 lines) and `tools/panelsim/README.md`. Search, don't read whole files: `set_help` in `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_uiapps_glue.c`, `ua_apps` in `firmware/uiapps/`.

## What to do

1. **The hang.** The owner, about 16:08 UTC 3 Dec, on image AA: opening the SET page froze the radio. Read-only SWD at 16:10 UTC (`~/Work/pmr171-re/swd/runs/20261203T161034Z-heartbeat-settings-freeze.txt`): the main loop's counter and the tick stopped; the PCs sat in `set_help` and `Pmr171Font_Width`/`next_cp`. The cause, read from the code: `set_help`'s word wrap (two loops near lines 300-315) does `sp = cut; while (sp > 0 && h[sp] != ' ') sp--;`, so when `h[cut]` is a space, `sp == cut` and `cut` never shrinks.
   - Fix both loops so every pass makes progress: search from `cut - 1`; a word wider than the line is cut hard.
   - Search the fork's `drivers/pmr171/` and `firmware/` for any other wrap loop of this shape and fix it the same way. Name each.
   - Test: a host test or panelsim scene with help text whose wrap point falls on a space, and one with a word wider than the line; both must end with the right lines. Then draw every SET row's help in panelsim: none hangs, none runs past the panel's edge.
2. **The apps.** The owner, about 16:08 UTC: "please remove the apps from the app screen we won't carry over from stock". By roadmap item 44, Q-CHAT isn't in the stock image and MESSAGE opens nothing in it. Remove both from the app screen and keep every other app.
   - `ua_apps` in `firmware/uiapps/uiapps.c` and `UA_APPS` in `uiapps.h`, and everything keyed to an app's position: the number keys' mapping, the glue, panelsim scenes, host tests, the web app's app list if it mirrors the radio's.
   - If the protocol or the store carries an app's index, keep the numbers on the wire and in the store stable, and say how.
   - Docs that list the app screen: one line in roadmap item 44 and `docs/coverage.md` if it lists them ("removed from the app screen, 3 Dec 2026").
3. **Finish panel-speed's checks.** panelsim on panel-speed passes 31 of 41 scenes against the base's 41. Ten fail the "text covered in part" check, which, panel-speed says, counts a band's single window as covering text. Three end frames differ from the base: `linked` (1186 px), `startup` and `startfail` (316 px each), cause unknown.
   - Find each cause. If the check is wrong, teach it about band windows without weakening what it is for: text overdrawn by a later fill in the same step.
   - If a frame differs because the draw is wrong, fix the draw. If the sim's timing moved, show it.
   - The end: 41 of 41 with the base's end frames, or each remaining difference explained.
   - Leave `SPIBUS_DIV_PANEL_FAST` as it is; the coordinator decides it with parity-fix's clock change.

## Leave alone

`parity-fix`'s areas: the clock tree in the fork's `main.c`, `firmware/spidma/spibus.h`, the 1 s notes, the tick, start-up and power-off waits. `rx-deaf`'s: the receive chain's relays, filters, LO words and codec gain. The protocol's vectors, the store's format, sectors 0, 14 and 15, the serial EEPROM, `tools/swd/`. No device, no `openocd`, no USB serial port, no key-up. Don't touch `STATUS.md` or `docs/status-archive.md`. Scratch under `$CLAUDE_JOB_DIR/tmp/sh-*`, never `/tmp`. Stop every run you start, by its session or process group, and check it's gone.

## Checks

- Host tests covering what changed, by name; `make -s -C firmware check`. Skip `make test`.
- panelsim: every scene, end frames against the base (say the count).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, once each. It waits for the shared lock (a merge check may hold it for a while); never start two. If one gives up on the lock, start it once more.
- `tools/check-pmr171-layout.sh` on each ELF: quote the result lines, warnings at 37 each, bank 1 free.
- Commit and push after each item, in both repositories where both change (`git push -q -u origin set-hang` the first time in each).

## Report

`docs/reports/set-hang.md`, at most 25 lines: the hang's fix and every loop changed, the apps removed and what was keyed to them, panelsim's count and each difference explained, tests, both images' layout lines and bank 1 free, Next. Commit it alone. Push the branch in both repositories. Hand back at most 4 lines.
