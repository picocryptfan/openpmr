# cat-unkey: a USB CAT key-up ends when the PC program lets go of the port

Job report, 21 Dec 2026. Brief: `cat-unkey` (the owner's yes, 21 Dec 2026, to "Make the radio unkey when the PC program closes the port or drops?"). Branch `cat-unkey`, from master cd4fa612. No radio.

## What the radio sees when a program closes the port
- Our USB stack: every CDC `SET_CONTROL_LINE_STATE` request reaches `CDC_Control_FS` (`uhsdr/mchf-eclipse/drivers/usb/app/usbd_cdc_if.c:276-286`), bit 0 DTR, bit 1 RTS. It already fed the RTS rule (`Pmr171Oproto_UsbLines`, `pmr171_oproto_glue.c:168`); it now also feeds `Pmr171Cat_UsbLines` (`usbd_cdc_if.c:284`). Nothing else tells the device a program closed the port.
- Linux (kernel master 64d0b2eb8742, read 21 Dec 2026): on the last close, `tty_port_shutdown_locked` lowers DTR and RTS only when HUPCL is set (`drivers/tty/tty_port.c:358-359`); cdc-acm sends that as `SET_CONTROL_LINE_STATE` 0 (`drivers/usb/class/cdc-acm.c:681-695`). HUPCL is on in the default termios (`drivers/tty/tty_io.c:127`). A process that dies has its files closed by the kernel, so the same path runs.
- Hamlib (master 814b01163819): `serial_setup` clears HUPCL, "close doesn't change modem signals" (`src/serial.c:598-601`). So on Linux a Hamlib program (rigctl, rigctld, WSJT-X, anything built on it) leaves DTR high when it closes or dies, and this change does not see it close. A program that keeps HUPCL on (the default) is seen.
- Windows: what usbser.sys sends on `CloseHandle` is not known: no Microsoft document was checked. A USB capture (USBPcap) of a program closing the port would settle it. Hamlib's Windows termios layer sets `fDtrControl = DTR_CONTROL_DISABLE` in its `tcsetattr` (`lib/termios.c:2621`, :2727), so a Hamlib program there runs with DTR low unless set otherwise (dtr_state); with DTR already low there is no fall to see.
- So: the fix ends a key-up for programs that drop DTR on close (HUPCL on, on Linux; Windows not known). For Hamlib-based programs on Linux, the TX timer stays the only backstop for a CAT key-up after a close or crash.

## The change
- 87b5296a, 780dd5f2. `Pmr171Cat_UsbLines` (`pmr171_cat_glue.c:1107`), in the USB interrupt, notes a DTR fall (high to low): how many bytes each CAT path had been given then (`rx_in` for our CAT's ring, `Ft817Cat_PutCount()` for the FT-817 driver's buffer).
- A USB key-up keeps where its bytes had got to: ours `cat_ptt_at` in `glue_set_ptt`, the FT-817 driver's `Ft817Cat_KeyAt()` (`pmr171_ft817.c`, from the count of bytes put less those still queued, read with interrupts masked; a PTT-on again from the same link while keyed moves it on).
- `cat_dtr_gone` (`pmr171_cat_glue.c:1121`) ends a USB key-up whose bytes were all given before the last fall, as that driver's own unkey does (as `cat_link_gone`): ours after its ring's drain, the FT-817 one after the driver's pass. A key-up asked for after the fall stays, so a program that opens with DTR low, or lowers it at once, keys as before: the rule acts on the edge, not the level. The drain cuts its chunk at the fall, so a PTT-on and later bytes in one pass are told apart.
- Left alone: the virtual RTS PTT key-up (the RTS rule already unkeys on DTR falling, `rtsrule.h`), noted as `Ft817Cat_KeyRts()` when it keys; our link's 1 s timeout; Bluetooth; the serial port; the unplug path (`cat_link_gone`).
- Not in CW (default I chose): UHSDR keys CW from DTR while a CAT PTT is held (`cw_gen.c:699`, :773), so a DTR fall there is a key-up of the CW key, not a close. In CW the TX timer stays the backstop, as before.

## Programs that move DTR while keyed
- Hamlib, CAT PTT: no DTR change after open; `ser_set_dtr` in `rig.c` is used only when the PTT type is DTR (`rig_set_ptt`, `rig.c:4458`; `rig_open_with_thread_start`, :1892, :1921). With PTT on DTR there is no CAT key-up to end.
- WSJT-X (master 967c85a61191, `Transceiver/HamlibTransceiver.cpp`): DTR set once at open when "Force control lines" is on (:503-505), or used as the PTT line (:433-446, :547-564). Through Hamlib, so no fall on close on Linux (above).
- fldigi: source not read (the GitHub path tried was not there): not known. Its CW keying on DTR, and other CW keyers on DTR, toggle DTR while keyed; in CW mode this change leaves them as they were. In another mode, a program toggling DTR while CAT holds PTT would now unkey: none known.

## Tests
- `firmware/test/test_catptt_glue.c` (`build/test_catptt_glue`); the Makefile now also takes `pmr_ring_put`, `Pmr171Cat_UsbLines`, `cat_dtr_gone`, `Ft817Cat_PutCount`, `Ft817Cat_KeyAt`, `Ft817Cat_KeyRts` as written. The `cat_rx` model keys on a byte EE.
- New cases: 10 close while keyed ends ours once; 10b the FT-817 path; 10c PTT-on queued before the fall, driver's pass after; 10d PTT-on, fall, more bytes in one pass; 10e closed and reopened, PTT asked again before the pass: stays; 11 DTR low all along keys and stays; 11b opened, DTR lowered, then PTT-ons: stay; 11c byte, fall, PTT-on: stays; 11d next program keys after a close: stays; 12 USB fall leaves serial and Bluetooth key-ups, Bluetooth's DISCONNECT as before; 13 RTS key-up left to the RTS rule; 14 CW: falls end nothing; 15 unplug still ends it.
- Each part checked by undoing it on a copy (`CATG_SRC`, `FT817_SRC`): `cat_dtr_gone` empty, 6 failed; no chunk cut, 1 (10d); level instead of edge, 4; RTS exemption gone, 1 (13); CW skip gone, 1 (14); link check gone, 1 (12); FT-817 re-ask not counted, 1 (10e). The base glue has no `Pmr171Cat_UsbLines`, so the new test doesn't build on it.
- On 780dd5f2: `test_catptt_glue` ok (0 failed), `test_catfreq_glue` ok. No full suite (brief).

## Builds
- `tools/build-uhsdr.sh firmware-pmr171` on 780dd5f2 (started 06:56 UTC, waited on the lock behind a merge check): rc=0, errors=0, warnings=36 (not split by file: the log wasn't found in the worktree), flash guard 59 checks 0 failed, saicheck 15 of 15, bool order check 207 files 0 failing. `firmware-pmr171-rx` not built (brief names one target).

## Docs made out of date
- `docs/test-plan-usb.md` (PR #212, not on master): row T3 and the CAT keep-alive gap say closing the port is not known to unkey; after this, it unkeys when DTR falls (Hamlib on Linux: not).
- `docs/reports/cat-ptt-unplug.md`, Known limits, first item: now holds only for programs that keep DTR high on close.

## Device steps (need the owner, a key-up)
1. A CAT key-up at the lowest power, owner watching, from a program that drops DTR on close (for example a Python script with pyserial left at its defaults; whether pyserial keeps HUPCL on is not checked), then close it: TX ends within one main-loop pass.
2. The same with rigctl on Linux: expected to stay keyed until the TX timer (HUPCL off).

## Next
The coordinator: merge check, then review (safety box ticked). A device check needs a key-up with the owner watching (Device steps).
