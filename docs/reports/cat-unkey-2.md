# cat-unkey-2: Aram's notes on #216

Branch `cat-unkey-2`, from `cat-unkey` at 2dc2db72 (#216, approved there; nothing pushed to `cat-unkey`). Started 22 Dec 2026 09:12 UTC. No radio, no TX.

## Fixed (commit 5ed65a77)

| Note | Fix | Test (`test_catptt_glue`) failing before |
|---|---|---|
| 2: `usb_dtr` kept over an unplug | cleared on the disconnect edge, masked, as the open protocol's `op_dtr` | 16: the next host's first line state (DTR low) after a PTT-on read as a fall and unkeyed both paths |
| 3: ring reset with interrupts on | `rx_tail`, `rx_out`, `pmr_open`, `usb_dtr` set with the interrupt masked | 17: a packet landing between the two stores left `rx_out` 3 ahead; a later fall then failed to unkey |
| 4: `UINT32_MAX` sentinel, signed compare | no sentinel: a fall is live (`cat_fell`, `ft817_fell`) until the main loop has taken every byte before it and checked, then retired | 18 (counts run across 2^31 and 2^32), 18c (a fall then more than 2^31 bytes): key-ups dropped in the same pass |
| 5a: `Ft817Cat_DropPort` skews the count | the dropped bytes count as never put: `ft817_put_n` and the fall's count renumbered under the same mask | 19: PTT-on, fall, 2 cut bytes dropped: the key-up counted after the fall and stayed |

Before the fix the new cases gave 7 failures (lines 549, 560, 567, 578, 607, 620, 628); after, 0. The FT-817 fall moved into `pmr171_ft817.c` (`Ft817Cat_NoteFall`, `Ft817Cat_TakeFall`) so the drop can renumber it. `Ft817Cat_PutCount` is now unused by the firmware (left in place).

Default chosen: in CW the check returns before reading the fall, as before, so a fall in CW stays live until the mode leaves CW (unchanged behaviour).

## Note 5b: a PTT-on queued in usbq before the fall: fixed (usbq-fall, commit e95d7c2f)

From the code: packets behind a BYE wait in usbq (`usbq.h:9-15`); the drain hands a CAT packet on later through `opq_cat` → `Pmr171Cat_UsbHandOff` → `cat_take`, and only then does it count (`rx_in`, `ft817_put_n`). A fall noted in between counts those bytes as after it, so their key-up stays until the TX timer. Not run; no test. A fix needs the fall placed in usbq's own order: usbq already marks a close at its head (`closed[]`, `usbq_close`), but that mark is also set by a DTR rise and the idle close, so the CAT side needs its own fall mark there, read by the drain when it reaches it. Left for a next job: it changes `firmware/oproto/usbq.c`.

Fixed that way (usbq-fall, 22 Dec 2026). usbq has its own fall mark (`fell[]`), set by `usbq_fall` from `Pmr171Oproto_UsbLines` when DTR falls with the queue open (with nothing queued the CAT's own note is exact). The drain takes it when it reaches that slot, before the packet there, or at the queue's settle when it is the last; `io->fall` calls `Pmr171Cat_UsbFall`, which notes the fall again, masked, at `rx_in` and (`Ft817Cat_NoteFall`) the FT-817 count. Every byte handed before the mark was queued before the fall, so the check after the next pass ends a key-up they make; bytes after it count as later, as before. The interrupt's earlier note stays: it only ends less. Such a PTT-on is parsed after the hand-over's note, so the call that parses it withdraws its TX request before the PTT handler reads it, as in case 10c (below); dropping it at the fall instead would need the CAT's bytes known at the fall, which only the drain's gate decides.

Test: test_usbq `fall_5b` (commit 02e218a4), through the glue's real `Pmr171Oproto_UsbLines`, `Pmr171Cat_UsbLines`, `usb_pass`, the hand-off, `cat_fall_take`, `Ft817Cat_TakeFall` and `cat_dtr_gone` (cut out by the Makefile): an FT-817 PTT-on and a stock frame, each queued behind a BYE before the fall and handed after it, then keyed: both stayed keyed on 8aa8c23a (4 checks failed, at t=1000 and across the tick wrap); a PTT-on queued after the fall keys and stays. The settle path: test_usbq `fall_settle` (commit 558ff703): DTR falls between `usbq_pass` and `usbq_settle`, the PTT-on before it already handed; its key-up ends, and a new program's PTT-on, routed straight to the CAT once the queue closed, stays keyed when its HELLO later reopens the queue at the old head. It can't fail on 8aa8c23a's code: there all bytes were handed before the fall, so the interrupt's own note is exact, and there is no mark to go stale. With the settle's take of the mark removed from e95d7c2f's usbq.c (a copy outside the tree), 2 of its checks fail: the stale mark ends the new key-up.

Aram's follow-up on #307: case 10c of test_catptt_glue ends `CHECK(!Ft817Cat_CatPttActive() && tx_on == 1 && tx_off == 1);`: in one `ft817_service` call the driver requests TX (`RadioManagement_Request_TxOnCat` sets `ts.ptt_req`) and withdraws it (`RadioManagement_Request_TxOff` clears it) before `RadioManagement_HandlePttOnOff` reads it, so the radio never switches to TX. The fix already notes the fall at the usbq hand-over (the drain calls `Pmr171Cat_UsbFall` before the CAT parses the bytes), so 5b does the same; my earlier "keys for one pass" was wrong, and no firmware code moved. Commit 4217adf8 has fall_5b and fall_settle run the FT-817 driver's real pass (`ft817_service`, `Ft817Cat_TxOnCat`, a 5-byte command loop as test_catptt_glue's): no TX request left, no key-up held; a PTT-on after the fall keys and stays. With the hand-over's note taken out of usbq.c (a copy outside the tree), 4 checks fail. As in 10c and 10d, the request's own steps before the PTT handler still run (our CAT's `glue_set_ptt` calls `Pmr171Ptt_Press`, which stops an automatic send), and our CAT's parse (`cat_rx`) is modelled, not run.

## Note 6: a note only, no change. Note 7: docs updated (see below)

## Note 1: what Hamlib programs do with DTR

Hamlib (our tree at 08f351a5d): `src/serial.c:601` clears HUPCL ("close doesn't change modem signals"), so on Linux and macOS closing the port or a crash leaves DTR as it was. On Windows `lib/termios.c:2727` sets `DTR_CONTROL_DISABLE` on each settings write. DTR is set only when the rig's `dtr_state` option is on or off (`src/iofunc.c:292-295`). So no Hamlib program (WSJT-X, JS8Call, fldigi through Hamlib, rigctld and its clients) makes the DTR fall cat-unkey watches; a crash with an FT-817 USB key-up holds it until the TX timer (40-60 s, or off). What Windows' USB serial driver does with DTR when a crashed program's handle closes is not known.

How they poll while keyed (sources fetched 22 Dec 2026):

| Program | Poll | While keyed |
|---|---|---|
| WSJT-X (`Transceiver/PollingTransceiver.cpp:16-37`, `HamlibTransceiver.cpp:1093-1200`, `Configuration.ui` poll box minimum 1 s) | every 1 s or more, as set; the stored default is 0 (`Configuration.cpp:1733`), and what a fresh install polls at is not known from this reading | the timer keeps running; each poll reads VFO, split, frequency (skipped with PTT and split on), mode and PTT (`rig_get_ptt`) |
| JS8Call (`PollingTransceiver.cpp`, `HamlibTransceiver.cpp:1026`, `Configuration.ui` minimum 1) | the same code as WSJT-X | the same, with `rig_get_ptt` |
| fldigi (`src/rigcontrol/hamlib.cxx:485-530`; `configuration.h:1391-1393`) | 250 ms default; the dialog allows 100-2000 ms (`src/dialogs/confdialog.fl:9389`) | `hamlib_bypass` is never set true in that file, so frequency and mode polls go on through TX |
| rigctld | sends what its clients ask | its clients' polls; Hamlib's own poll routine (`src/rig.c:1195`, 1000 ms) publishes state over multicast, and whether it queries the radio is not known |

Hamlib's cache can answer a poll without sending anything to the radio; its timeout was not checked, so how often a poll reaches the radio is not known.

## The idle rule (designed, not built)

A USB FT-817 CAT key-up with no CAT byte from the PC for N seconds ends, as the open protocol's idle close does. N = 30 s: 15 times fldigi's slowest poll, and 30 polls of WSJT-X or JS8Call at their usual 1 s. The risk: a program polling slower than N (WSJT-X allows up to Qt's default maximum, 99 s) or one that sends nothing while keyed would be cut mid-transmission; the TX timer, when set to 40-60 s, already ends those. Question for the owner:

1. Should a USB FT-817 CAT key-up end after 30 s with no CAT bytes from the PC, so a crashed WSJT-X, JS8Call, fldigi or rigctld stops transmitting before the TX timer? Yes (recommended): build it, with a host test, and say so in the docs; a program set to poll slower than 30 s would be cut. No: the TX timer stays the only backstop. With no answer, nothing changes.

## Tests (commit e95d7c2f, host binaries only, under nice)

On 4217adf8: usbq 168 checks, 0 failed; catptt glue ok (0 failed); cat passed; catmode 1680 pairs, 64751 checks, 0 failed; oproto 0 failed; rtsrule 0 failed. Earlier: usbq 168 checks, 0 failed on 558ff703 (with fall_settle). catptt glue ok (0 failed); usbq 150 checks, 0 failed (on 02e218a4, the new test over 8aa8c23a's code: 150 checks, 4 failed); cat self-tests passed; catmode 1680 pairs, 64751 checks, 0 failed; oproto 0 failed; rtsrule 0 failed.

Earlier, on 5ed65a77:

catptt glue ok (0 failed); catfreq glue ok; usbq 130 checks, 0 failed; cat self-tests passed; catmode 1680 pairs, 64751 checks, 0 failed; modekey glue ok (0 failed); oproto 0 failed; rtsrule 0 failed. Full host suite not run (the merge-check queue runs it).

## Build

`tools/build-uhsdr.sh firmware-pmr171` on 4217adf8: rc=0, 194 s, errors 0, warnings 36; flash guard 59 checks, 0 failed; saicheck pass; layout ok; bool order check 209 files, 0 failing (no firmware code changed since e95d7c2f).

`tools/build-uhsdr.sh firmware-pmr171` on e95d7c2f (usbq-fall): rc=0, 167 s, errors 0, warnings 36 (as on 5ed65a77); flash guard 59 checks, 0 failed; layout, legacy and EEPROM checks ok; bool order check 209 files, 0 failing. Earlier, on 5ed65a77:

`tools/build-uhsdr.sh firmware-pmr171` on 5ed65a77: rc=0, 160 s, errors 0, warnings 36 (not compared with the base's count); saicheck pass, bool order check 209 files, 0 failing.

## Docs made out of date, and updated

`docs/test-plan-usb.md` T3 and `docs/reports/cat-ptt-unplug.md` Known limits (first item).

## Next

The owner's answer to question 1. Note 5b is fixed (above).
- Merge (22 Dec 2026, head e5135207): merged #215 105c2522 (conflict in docs/test-plan-usb.md T3, both texts joined).
