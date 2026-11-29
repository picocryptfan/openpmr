# oproto-usb: the open protocol on the USB serial port, beside the stock CAT

Job of 29 Nov 2026 (brief `docs/briefs/oproto-usb.md`), branches `oproto-usb` here and in the fork. No device, no flashing.

## Commits
- here: `3a98d74` RTS rule and its host test; `7fa65f6` report started; then the hardware reference line and this report (docs only).
- fork: `b472989c` the glue (`drivers/pmr171/pmr171_oproto_glue.[ch]`) and its hooks under `PMR171_BOARD` (with `PMR171_CAT`): `usbd_cdc_if.[ch]`, `pmr171_cat_glue.c`, `pmr171_ft817.c`, `ui_driver.c`, `Makefile`.

## Items
1. Receive split (`Pmr171Cat_UsbReceive`): an open stock frame keeps its packets; else the open protocol takes a packet through `oproto_link_wants` (C3 5A, or one of its frames open) into its own 2 KB ring, which the main loop drains into the link; then A5 A5 to the stock CAT, the rest to the FT-817 driver. The interrupt reads the decoder only while no frame of ours is open, when the main loop doesn't touch it. Skipped during FT-817 clone mode (`Ft817Cat_Cloning`), whose raw image bytes can start a packet with anything.
   - 0xC3: UHSDR's driver reads 5-byte commands, opcode last. First parameters it reads: SET_FREQ (BCD, never 0xC3), MODE_SET (0x00-0x0C, 0x88), EEPROM read and write (address high byte; the FT-817's map ends at 0x1925). The rest it handles (PTT, split, VFO, state reads, 0xA7, 0x0F, 0x42) ignore their parameters, which Hamlib sends as 0. No command it reads takes 0xC3; clone mode can, and is left alone.
2. RTS rule: `firmware/rtsrule/rtsrule.[ch]`, pure; test `firmware/test/test_rtsrule.c`, 0 failed: an opening in one request and in two, a rise 499 and 500 ms after DTR, a late rise keying, RTS held, RTS and DTR falling unkeying at once, DTR low, DTR rising with RTS high, a HELLO unkeying and blocking until DTR falls, reopening, the port gone, the tick's wrap. Mutation check: five faults (> for >=, no HELLO test, no opening test, no RTS-fall test, HELLO not unkeying) gave 3, 1, 6, 1 and 2 failures. Fork: the line-state request feeds the rule in the interrupt; `pmr171_ft817.c` maps `cdcvcp_ctrllines` to `Pmr171Oproto_RtsLines()` (DTR as sent, RTS as the rule keys), so UHSDR's RTS loop, its `ts.enable_ptt_rts` setting and `CatDriver_CatEnableTX` (the TX check) are unchanged. A USB unplug now closes the rule, which upstream never did.
   - Hamlib: no Hamlib source here and `hamlib-check.md` doesn't cover it. From memory, a guess: `rig_open` lowers the PTT line when PTT is RTS or DTR, because Linux raises both on open. If so, Hamlib's RTS PTT keys on its later rise as before; if not, Hamlib users need CAT PTT. Hamlib's `src/rig.c` or a device run settles it.
3. PTT and the accept prompt: CONTROL shows "Allow <name> on USB / to control and transmit? / RIGHT: allow LEFT: refuse" at the top of the scope, redrawn every 250 ms; RIGHT (`BUTTON_STEPP`) accepts, LEFT (`BUTTON_STEPM`) refuses, other keys work as usual. Until then the link's gate answers PTT with PTT_STATE reason 2 and STATE_SET with ERROR 4, changing nothing. PTT on is refused (reason 1, with the policy's or protection's reason) when TX is disabled or `Pmr171TxPolicy_Check` or `Pmr171TxProtect_KeyUp` refuse; another source keying gives reason 4; else `RadioManagement_Request_TxOn`, which runs the TX check again. No TX within 500 ms: off, reason 1. TX ending while held (operator, a trip): off, reason 6. Dropped by the keep-alive (1000 ms), BYE, DTR falling and USB unplugged. The request counts in `CatDriver_CatPttActive`, as the watchdogs and the PTT release expect. Tested only by the build: no host test of the glue.
4. State: HELLO_ACK with caps 0x0F (state, meters, PTT, spectrum), model `pmr171_rfpath_model`, variant 0. STATE from `df.tune_new` (with the DIGIQ correction), the other VFO in split, mode, flags (TX, split, VFO B, TX disabled, region lock), filter width from `FilterInfo`, power from `ts.power`. STATE_SET: RX, TX (split only), mode (not in TX), power to the nearest UHSDR level; the filter bit is answered with the filter in use, not applied yet. SUBSCRIBE through `oproto_stream_clamp`: state (on change, at the rate), meters (`sm.dbm`, `swrm` in TX, `pwmt.voltage`, PA temperature), spectrum (`Pmr171Spectrum_Read(512)` then `oproto_reduce`); text and audio answered with rate 0; memory, log, text and audio types get ERROR 1. Sends never wait: `CDC_Tx_Free()` (new: the ring less the packet in flight); a reply that doesn't fit is not written (the ring would overwrite queued bytes); a stream frame needs its size plus 256 bytes free, else the spectrum frame is skipped and a state push waits, keeping the latest.
5. `docs/hardware-reference.md`: the USB-C entry says the CDC port carries both protocols.

## Choices and findings
- CW: UHSDR keys CW on DTR whenever CAT PTT is active, and Web Serial opens with DTR high, so the link's PTT in CW would key a steady carrier. After a HELLO, `CatDriver_CWKeyPressed` returns false: our apps send CW as text. The other side of §6.5: a program keying CW on DTR with RTS PTT unkeys at DTR's first fall.
- Defaults: the prompt refuses after 60 s unanswered. SPECTRUM floor and step are sent as 0: the bytes are the scope's pixel scale (`cat-spectrum.md`), not dB, and the protocol has no "uncalibrated" value (for a protocol follow-up).
- LEFT and RIGHT are in `pmr171_keys_glue.c`'s "likely" map, not yet seen on the device.

## Checks (fork `b472989c`, here `3a98d74`; nothing in code changed after)
- `make -C firmware check test`: exit 0, cores clean, every suite passed, rtsrule 0 failed, flash store 10/10. `make -C firmware hamlib`: 33/33 (6 answers differ, as before). `pytest -q` in `pmr171/`: 30 passed. panelsim: 5/5 scenes, 0 new warnings. `tools/pinmap/check.py` (venv python: the system one lacks capstone): 84/85 pins, IDR 4/4, pass.
- `firmware-pmr171`: rc 0, 37 warnings (37 at the base, none new); layout, EEPROM, pins 44 of 44, saicheck 15/15, flash guard 59/59. `both`: 5 and 38. `firmware-pmr171-boot`: 4 warnings, 11 of 11 pins. `firmware-pmr171-negtest`: 5 pin problems, as wanted.
- Size: text 598 012, bss 149 856, against cat-spectrum's 585 540 and 144 488 (scan-memories merged since, so an upper bound): about 12.5 KB flash and 5.4 KB RAM (2 KB ring, 2.1 KB link, 1 KB spectrum buffers). No tracked file deleted by the builds.

## Device run would confirm
1. The web app connects over USB and gets HELLO_ACK, STATE and the meters.
2. Opening the port (Web Serial raises DTR and RTS) keys nothing, with RTS PTT on in the menu.
3. CONTROL shows the prompt; RIGHT and LEFT do what they say; PTT before that changes nothing.
4. The spectrum follows the band at 30 a second, 512 points; frames skip, not stall, when the page stops reading.
5. A stock CAT program and Hamlib (FT-817, RTS PTT) still work beside it.

## Next
Filter set through UHSDR's filter paths; the operator taking control back on the radio (no key for it yet); the spectrum scale in dB; a host test of the glue's PTT path; then the xhigh review of the PTT path before any image with it is flashed.
