# review-dfu-2: the web flasher since 2e9dbb75, and the restart-into-updater button

Brief `docs/briefs/review-dfu-2.md`. Reviewed `2e9dbb75..1066b983` in `web/`, against `usb-entry` (4feb8249) and the fork's `usb-entry` worktree (b4d6c411). No device, no USB.

| Sev. | Where | What goes wrong | State |
|---|---|---|---|
| High | `web/dfu.js:286,308` (before) | `takeBackup()` and `write()` set the phase to `none` first. After a write that stopped part way, a refused retry (bad image, no "write started" mark) or a new backup put it back to `none`: "Restart without writing" then sent the leave over part-written flash, and the refusal said "Nothing on the radio has changed." | Fixed, `44ed49b4`: `keepUnfinished` (`dfu.js:387`) keeps `erased`/`vectors` until a write reads back the same; the refusals carry it. Test "review-dfu-2: after an unfinished write ..." failed before (validation false) |
| Medium | `web/dfu-ui.js:163`, `dfu.js:482` | The ask handler disables the button but doesn't set `busy`; any `update()` while FW_UPDATE waits (an access change, the checkbox, a file pick, a USB unplug) enables it again, so a second FW_UPDATE could go out before the first answer | Fixed, `6842f84d`: `askUpdater` sends one FW_UPDATE per session until its answer or time-out; a second click shows "Already asked". Test "review-dfu-2: a second ..." failed before (2 sent) |
| Medium | `web/dfu-ui.js:27` | The guard covers only the same connection. After a reconnect with the "write started" mark set, the new `Dfu` starts at `none`, so "Restart without writing" is live and sends the leave over part-written flash. Sector 0 is untouched, so the bootloader and the USB-stick recovery stay; whether it refuses a blank or part-written vector table is unchecked on the device | Not fixed (the page's wiring has no test here). Proposed: disable restart while `mark` is set, or have `useKeptBackup`/connect set the phase to `erased`. Sure: high |
| Low | `web/dfu.js:289` | A failed backup read after an unfinished write throws with no phase, so it still says "Nothing on the radio has changed" | Not fixed: no mock read failure after a failed write to test it. Fix: pass `this.phase`. Sure: high |
| Low | `web/dfu-ui.js:161-165` | While FW_UPDATE waits, the status line can show "Already asked", then the answer replaces it | Cosmetic, not fixed |
| OK | `web/oproto.js:49,192-193` | FW_UPDATE 0xB6, empty, needs control; FW_UPDATE_STATE 0xB7, u8 answer, u8 reason. Matches `protocol.md:115-116`, `firmware/oproto/oproto.c:84,337,807,1038`, `fwupdate.h:13-14` (answers 0-2, reasons 0-3), and `pmr171_oproto_glue.c:1032` (control checked, else ERROR, which `link.js` turns into "The radio refused FW_UPDATE"). The words match each code | - |
| OK | `web/dfu.js:239-246,273,320` | Sectors 0, 14 and 15 are never erased or written: the erase list is built from 1-9 only; `eraseSector`, `_command`, `_writeBlocks` and `read` refuse outside 1-9 whatever the file; no address comes from the radio's answers; the leave's pointer to 0x08000000 is always replaced by a SET_ADDRESS in 1-9 before any data block | - |
| OK | `web/dfu.js` write | Erasing held sectors past the file (4569c31f): only held ones, never blank, read back to the last erased one. DNLOAD and status time-outs, and a stop part way: the phase and recovery text, nothing sent after, no restart (existing tests) | - |
| OK | `web/test/dfu.test.js` | `sameBytes` is right: the new test (`5ecae8f3`) fails it on one byte at offset 0, 0x10000 and the last, both ways round, and on shorter, longer and empty; it passed before and after, as it should for a right helper | - |

Checks on `6842f84d`, each under the cap: `dfu.test.js` 32/32 (10 s; before the fixes 30/32, the two named above); `node --test web/test/` 212/212; `tools/mockup-shot.js` rc 0.

Safe to merge: yes. `dfu-web` never touches sectors 0, 14 or 15 and its time-outs stop cleanly. Fix the reconnect gap (Medium, `dfu-ui.js:27`) before the device run that tests a failed write.

Next: the reconnect gap and the backup-read phase, each with a test; then device test 1 (the serial number) and device test 2 (review-dfu).
