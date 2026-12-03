# dfu-web: firmware updates over USB through the chip's ROM updater (WebUSB, DfuSe)
Brief `docs/briefs/dfu-web.md`, branch `dfu-web` from `1a251eb5`. No device; a mock DfuSe device in the tests. Code `c72b2664` (`web/dfu.js`, `web/test/dfu.test.js`), `efa0d244` (page: `web/dfu-ui.js`, `index.html`), `ebf2fff1` (`web/README.md`).
## Guards (test in `dfu.test.js`)
- Only the alt setting named "@Internal Flash" is selected, never option bytes or OTP; none, or two, refuses ("only the internal flash alt setting").
- Layout string parsed, must be one region of 16 x 128 KB from 0x08000000 with sectors 1-9 readable, erasable, writable; else refused before any alt is selected (7 wrong strings, "a wrong layout string").
- Erase, write and read only inside 0x08020000-0x0813FFFF; erase only whole sectors 1-9; only commands 0x21 and 0x41 with an address go out, so no mass erase or 0x92 ("the guards refuse ..."; the mock records any access outside sectors 1-9, and every test asserts none).
- Image: `make-update.py`'s checks ported (length, SP strictly in 0x24000000-0x24100000, Thumb reset vector inside the image, 32-byte padding, ends by 0x08140000) before any erase ("a bad image is refused").
- No write without a backup on this connection ("no write without a backup"); no leave before the read-back matched.
## Write order
Backup (UPLOAD of all of sectors 1-9) → erase only sectors 1..last the image covers → write every block but the first (vector) block, skipping all-0xFF blocks → read back that part and compare → write the vector block → read it back → leave (set address 0x08000000, zero-length DNLOAD), so the stock bootloader starts the image. A body mismatch stops with the vectors still blank, so the bootloader won't start a half image. A failure names the flash's state (untouched / part written with blank vectors / vectors not matching) and the way back: the backup file with this page, then the stock file on a stick (`docs/install.md`). Busy polls are capped (20 s), each USB request times out (5 s).
## Backup
Kept in IndexedDB (`pmr171-dfu`, every one kept), offered as `pmr171-backup-<UTC>.bin`, labelled startable or not; the last one is offered again when the page opens. It passes the image checks, so it can be written back the same way.
## What the owner sees
1. Update firmware section: how to reach the updater ("the radio's update command arrives in a later image"; SWD for now), USB id, udev/WinUSB note. 2. Pick the image file: size, sectors, checks or "Refused: ...". 3. Connect to the updater (browser picker, 0483:df11). 4. Back up the radio: progress, then a download link. 5. Tick the box; Write and verify: erase, write, read-back, vector table, each with progress. 6. "Done. The radio restarts ..." or "Stopped: ..." with the flash state and recovery.
## Tests on efa0d244
`node --test web/test/`: 191 pass, 0 fail (12 new in `dfu.test.js`). `tools/mockup-shot.js`: rc 0. `tools/web-smoke.js`: rc 0, 32 ok (page loads, no console errors; it doesn't exercise the new section, which needs WebUSB).
## Device test 2 must check (`usb-cable.md` plan item 4)
The ROM's real alt names and layout string (the guard refuses anything but 16 x 128 KB from 0x08000000); its wTransferSize; erase times against the 20 s cap; that leaving at 0x08000000 starts the stock bootloader and then our image; a full backup, write and read-back from Chrome on the laptop, then Android; cable pulled mid-write and recovery from the backup file; power off mid-write and recovery by stick.
## Out of date
`docs/coverage.md` line 84 ("rollback needs our own bootloader"), per `usb-cable.md` § 3.
Next: coordinator review; the fork job (update command, `usb-cable.md` plan item 2); then device test 1.

## dfu-web-2
Brief `docs/briefs/dfu-web-2.md`. No device, no USB.
- 1. Good backup never lost: d85f7363. Verdict per backup (image checks on sectors 1-9; one read while a "write started" mark is set is never startable); mark set before the first erase, cleared after the vectors verify; the page offers this radio's newest startable backup, lists the rest with time and verdict, other radios' apart; at most 4 kept, only not-startable ones dropped, oldest first; with the mark set the kept backup stands in for a fresh one. Tests: 4 new `dfu-web-2:`; `node --test web/test/` 200 pass, 0 fail.
- Next: item 2 (restart without writing), item 3 (rollback from a backup file).
