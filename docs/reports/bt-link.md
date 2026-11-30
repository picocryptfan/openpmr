# bt-link: our protocol and the Bluetooth settings over the radio's Bluetooth link

Branches `bt-link`: here from 2ab8195, fork from 540c88b0. No device calls.

## Items
1. Menu entries (fork 2913d8a5). A "Bluetooth" group (`MENU_BLUETOOTH`, groups[11], last so earlier group numbers stay) in the top menu, just before System Info: "Module Family" (MENU_INFO `INFO_PMR171_BT_FAMILY`, `Pmr171Bt_Family()`: Probing, A, B, Moved, None; not stored), "BT Volume", "BT Mic Level", "BT MUSIC Volume" (`CONFIG_PMR171_BT_VOL`, `_MIC`, `_MUSIC_VOL` on the existing variables of config ids 492-494, 0-15, the glue's defaults). The new menu numbers and the info number go last in their enums, so every menu-walk id before them is unchanged. All under `PMR171_BOARD && PMR171_CAT`, as the Bluetooth glue is. No new config ids.
2. Our protocol on USART1.
   - Pure part (here 0608478): `opctl_share` and `opctl_engaged`: ports that share control see each other; a CONTROL while another port holds control, waits on the prompt or keys gets ERROR 7 (busy) and changes nothing (docs/protocol.md §2 already says so). Host test `test_opports` (new, in `make test`): USB and Bluetooth HELLOs interleaved byte by byte, each acked, no bad CRC; A5 CAT and our frames interleaved on USART1 through the real btmod split, each whole; control held by USB (waiting and accepted) refused to Bluetooth, PTT from Bluetooth keys nothing, then the other way round; Bluetooth keyed, DISCONNECT, the port closed: unkeyed, listen-only, a new HELLO needed, USB may ask. With the rule stubbed out the test fails 4 checks.
   - Glue (fork 467eb89a): `pmr171_oproto_glue.c` keeps one `struct op_port` per port (link and decoder, opctl, client name, streams, settings flag); `P` is the port being served, set at each main-loop entry; the USB interrupt uses `ports[0]` by name. Bluetooth bytes come from btmod's `feed_oproto` (`Pmr171Oproto_BtFeed`), replies go to `Pmr171Bt_Send` (whole or not at all), streams and menu items wait for room in the 1024-byte transmit ring (`Pmr171Bt_TxFree`), SUBSCRIBE is clamped to the link's own budget (it was always USB's). The prompt and notice name the port ("on Bluetooth"). A Bluetooth drop: the module's link flag falling (DISCONNECT, or a line error while the mic keys) or no frame of ours for 5 s (`RTSRULE_IDLE_MS`, as USB) closes the port: PTT off, its held key let go, listen-only, new HELLO. The link's keys are let go when no port holds control. Setting pushes go to every port that read settings, in one pass (one hash).
3. Web app: see below; no code change (out of calls).

## Warnings
- The module's CONNECT and DISCONNECT lines are a guess (bt-fw); without them a drop is seen only by the 5 s idle rule, so a Bluetooth client must send a frame at least every 5 s, as on USB.
- A HELLO on either port resets the shared push hash (`Pmr171Menu_PushReset`), so the other port's session can get a burst of pushes.
- Item 1's menu place and labels are mine.

## Web app and phones
- Web Serial over Bluetooth RFCOMM (SPP): Chrome and Edge on Windows, macOS, Linux and ChromeOS (Chrome 117 and later list paired SPP ports in `requestPort`). Chrome on Android: Web Serial for Bluetooth RFCOMM is newer (guess: Chrome 138 or later, to be checked on a phone). Safari and every iOS browser: neither Web Serial nor Web Bluetooth.
- The module's BLE side (family A's FFF0 service, FFF1/FFF2 characteristics set at start-up) could carry our frames through Web Bluetooth GATT on Chrome for Android and desktop, if the module bridges it to the UART: not known, a device check.
- Small next step, testable without the radio: in `web/link.js` `SerialTransport.open`, skip `setSignals` on a port whose `getInfo()` has `bluetoothServiceClassId` (the RTS rule is USB's only; an RFCOMM port may refuse line signals), label it "Bluetooth serial", with a test on a fake port.

## A device run would confirm
1. The Bluetooth menu lists and steps the four entries; the walk lists them.
2. A paired laptop's Web Serial session over Bluetooth: HELLO, STATE, streams at the Bluetooth budget.
3. CONTROL from Bluetooth while USB holds it: ERROR 7; the prompt reads "on Bluetooth".
4. Pairing dropped while keyed: TX ends, the key goes.

## Checks
On here 0608478 (report commits after it docs only) and fork 467eb89a:
- `make -C firmware check test`: exit 0, 0 FAIL lines (test_opports new); `make -C firmware hamlib`: exit 0; web tests (`node --test test/`): 30 of 30 pass, no web change.
- `tools/build-uhsdr.sh firmware-pmr171`: rc 0, 37 warnings, 0 errors, flash guard 59 of 59, layout ok, EEPROM check ok. `firmware-pmr171-negtest`: rc 0, 37 warnings, 0 errors; its checks: see the log. Logs in `~/Work/pmr171-wt/bt-link-job/`.

## Next
- Opus xhigh read of the second control path (the glue's `P` switching, the drop paths), then device rows 1-4 above.
- The web step above; a MUSIC screen; flash and RAM numbers against the base.
