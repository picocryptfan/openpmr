# cat-ptt-unplug: CAT's PTT drops when its USB or Bluetooth link goes

Job report, 19 Dec 2026. Brief: tx-review-7 finding 3; follow-up: review-162 findings 1 and 2 (Bluetooth part). Branch `cat-ptt-unplug`, from master 4ba3bc82. PR #162.

## The gap (checked at 4ba3bc82)
- `cat_usb_service` (`pmr171_cat_glue.c:1042-1047`) reset the USB ring and parser on DISCONNECTED but left `cat_ptt_active` (set at :284). The release at `radio_management.c:2232` needs `CatDriver_CatPttActive()` false, so a USB CAT key-up stayed keyed after an unplug or host suspend until the TX timer. The FT-817 driver's reset (`cat_driver.c:1336-1341`) left its flag set too (cleared only at :56).
- Suspend: VBUS sensing is off, so an unplug shows up as a bus suspend (`usbd_core.c:467`, from `HAL_PCD_SuspendCallback`, ovi40-h7 `usbd_conf.c:227-230`); `CatDriver_GetInterfaceState()` reads anything but CONFIGURED as DISCONNECTED, so both take one branch (`docs/reports/oproto-review.md:23`).
- Bluetooth: the module's DISCONNECT (`pmr171_bt_glue.c:213` at 4ba3bc82) closed only the open protocol's port. A CAT key-up over Bluetooth comes in through `Pmr171Cat_BtFeed` (glue :987-991, `CAT_IF_BT`) to `glue_set_ptt`, where the review placed it; the FT-817 driver gets no Bluetooth bytes.

## The fix
- a545e931: `glue_set_ptt` notes the link of our key-up (`cat_ptt_iface = ctx.active`); USB's disconnected edge in `cat_usb_service` drops a USB key-up, in the pass that then runs `Pmr171Oproto_Poll(false)`, where the link drops its own.
- a784ba41 (review-162):
  - Finding 1: the FT-817 path tested `ft817_port`, the last link any byte came on, so a serial byte after a USB key-up kept the key-up through an unplug. New `ft817_service()` runs the driver's loop and notes `ft817_ptt_iface` when its flag goes from off to on; the drop tests that.
  - Finding 2, Bluetooth: `cat_usb_gone()` became `cat_link_gone(iface)`; the module's DISCONNECT now also calls `Pmr171Cat_BtGone()` (bt_glue:215), which drops a key-up that came on Bluetooth.
  - Each drop is that driver's own unkey: ours `glue_set_ptt(false)`, the FT-817's `Ft817Cat_DropPtt()` and `RadioManagement_Request_TxOff()` as its `CatDriver_CatEnableTX(false)`. The release then runs as usual; no new TX path; `cat_driver.c` (upstream) unchanged.
- Unchanged by choice: a serial key-up stays (no line state to watch, and no CAT silence timeout); Bluetooth line errors still end only the module's own PTT; mic, link, VOX and tune PTT untouched.
- f5974172 (the race a784ba41 left): `ft817_port` was the link of the last byte, so a serial byte queued after a USB PTT-on but before the driver's pass noted the key-up as serial. Now `pmr171_ft817.c` tags each byte of the driver's shared buffer with its link when it is queued (`Ft817Cat_AddDataOn`, from the glue's `ft817_put`), and the driver's key-up, renamed there to `Ft817Cat_TxOnCat` before `cat_driver.c` is included, takes the tag of the last byte the driver took: the end of the command that keyed. `ft817_service` reads it (`Ft817Cat_KeyPort`). `cat_driver.c` is still unchanged.
- Left: a key-up by the FT-817 driver's virtual RTS loop takes the tag of the last command byte, not the link of the RTS line; on a USB loss `rtsrule_close` makes that loop unkey anyway (review-162). Two writers share the driver's buffer (USB interrupt, serial poll), as before this change; the tag goes in before the byte, so an interrupt between the two can mislabel one byte. The tag ring itself is checked by the firmware build only; the host test models it in its stub.

## Tests
- `firmware/test/test_catptt_glue.c` (`build/test_catptt_glue`, in `make test`); the Makefile takes `glue_set_ptt`, `ft817_service`, `Pmr171Cat_BtGone`, `cat_link_gone` and `cat_usb_service` from the glue as written. Cases: USB key-up then unplug, then suspend, releases once on both paths, and a reconnect keys nothing; no CAT PTT, nothing called; serial and Bluetooth key-ups stay on a USB loss; another link's bytes after a USB key-up (both paths) don't stop the drop; a serial FT-817 key-up then a USB byte stays; Bluetooth DISCONNECT ends a Bluetooth key-up once and leaves USB and serial ones (both paths); a refused key-up leaves nothing.
- Race cases (f5974172): a serial byte, and a whole serial command, queued between a USB PTT-on and the pass: the key-up stays USB and an unplug ends it; a serial PTT-on then a USB byte stays serial. With `ft817_service` reading `ft817_port` again the test fails 6 checks; on f5974172 it passes (0 failed).
- Before the fixes: the base glue (4ba3bc82) fails 9 checks. The a784ba41 test, with the drop testing `ft817_port` again, fails 3; with `Pmr171Cat_BtGone` emptied, fails 2. On a784ba41: 0 failed. `test_catfreq_glue` ok on a545e931 (not touched since). No full suite (brief).

## Overlap with open pull requests
IU1WXY's #122, #125 and #144 change `pmr171_cat_glue.c` at lines 22, 509, 563-613 and 713 (their hunks); this branch's hunks are at 74-81, 284-290, 990-1002, 1011-1026, 1047-1073 and 1080-1086 (new numbering). No shared lines; a merge with them was not tried.

## Stock behaviour
What the stock firmware does when the USB cable is pulled, or Bluetooth drops, while a CAT program holds it keyed is not recorded in our docs (`docs/stock-firmware.md` and `docs/reports/` searched). Not known; a stock bench run into a dummy load would settle it (Aram has one).

## Docs made out of date
None found.

## Builds (`tools/build-uhsdr.sh`, no merge check running)
- a545e931: `firmware-pmr171` rc=0, 0 errors, flash guard 59 checks 0 failed; `firmware-pmr171-rx` rc=0, 0 errors.
- a784ba41 and f5974172: `firmware-pmr171` and `firmware-pmr171-rx` rc=0, 0 errors, flash guard 59 checks 0 failed, on each.

## Next
The coordinator's merge check. A device check needs a key-up, so it waits for the owner: a CAT key-up at the lowest power with the owner watching, then the USB cable pulled (or Bluetooth turned off on the phone), noting when TX ends.
