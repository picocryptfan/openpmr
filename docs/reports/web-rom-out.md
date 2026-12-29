# web-rom-out: the app updates by the radio's own writer, or a USB stick

29 Dec 2026 (UTC), branch `web-rom-out` from master 70ff8c683. Brief: release audit 7, B5. Replaces #242, which did this on an older base. No radio was used.

## What changed
- `web/serial-update.js` `pathFor`: `serial` for a radio with our writer (HELLO_ACK bit 28), else `stick`. It said `rom` before.
- "Update the radio" is open only for a radio with our writer. Otherwise it is shut, its reason is beside it, and the USB stick's steps show under it:
  - nothing connected: press Connect radio; a radio on the stock firmware can't connect, so use a stick;
  - an OpenPMR build older than test.3: too old for the cable, use a stick this time;
  - the demo: nothing to update.
- The steps carry the warning from `docs/install.md`: from test.13 or older, test.15 goes on first, or the settings and keys are erased.
- Gone: `web/dfu.js`, `web/dfu-flow.js`, the ROM half of `web/dfu-ui.js` (the rest is `web/update-ui.js`), `canRead` in `serial-update.js`, `heldSectors` and `firstDiff` in `fwimage.js` (nothing else used them). The built-in firmware's check moved to `fwimage.js`.
- Gone with it: `tools/tester/50-openpmr-dfu.rules` and the password window `start-linux.sh` opened to install it. Nothing else needs the rule.
- An unfinished ROM update noted in a browser would have blocked every cable backup for good ("An update didn't finish"). The page says what to do, and drops the note when the user starts an update on a radio with our writer. The backups stay.
- Docs: manual chapter 2, `install.md`, `tester-guide.md`, `web/README.md`, `native-app.md`, `coverage.md`, `protocol.md` (the FW_UPDATE row), `flash-design.md`, `reports/usb-cable.md`, the changelog.

## The guards of #442 (by IU1WXY), all kept
- A setting queued at a dropped link, and `readRow` with no session: in `app.js`, not touched.
- The file box: cleared first, and a pick during a step changes nothing, checked before and after the file is read. The three marks of a step are one now (`updBusy`); the other two belonged to the ROM route. Its tests stay, with the credit.

## Our own writer is unchanged
- In `serial-update.js` only `pathFor`'s second answer, `canRead` and comments differ: `git diff 70ff8c683 -- web/serial-update.js`.
- `node --test web/test/`: 978 of 978 on 70ff8c683, 942 of 942 on 0d46ec499 (this report is the only commit after it).
- 46 names gone, 10 new. Of the 46, 39 were in `dfu.test.js` (3 are back in `fwimage.test.js` under new names, without their ROM parts), 3 more tested the ROM route from other files (the backup handed to it, its two questions), and 4 are renamed. Three assertions went with deleted code: `canRead` twice, and the ROM flow's refusal of a stock file (the ordinary write's own refusal is still tested).
- `dfu.test.js`'s tests of shared code are in `web/test/fwimage.test.js`: image checks, test-image list, backup verdicts, which backups are offered and kept, built-in firmware.
- Broken on purpose in a copy, all 7 caught: the three parts of #442's file guard, the route, the steps, the old note, a damaged built-in firmware.
- A new test fails if the page, `app/src`, the start scripts or the manual name the ROM route again.

## The page
`tools/web-smoke.js`: 64 ok, 0 failed, on 0d46ec499 (an earlier run gave up at 120 s with the computer's load at 27). Looked at 1100 and 390 px wide with nothing connected, the demo, an older radio and a current one (the demo made to pass as each): nothing overflows, no page errors.

## Not done
- FW_UPDATE (0xB6) stays in the firmware, the protocol and the page's codec.
- Not known: how the update page looks in the desktop app (not built here), and any of this on a radio.
- `STATUS.md` line 139 (decide on the WebUSB design) is settled by this; the coordinator's file.

Next: the merge check, then close #242 by hand.
