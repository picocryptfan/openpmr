# usbctl-gaps: the receive-only gaps of the remote control plan (22 Dec 2026)

Branch `usbctl-gaps`, stacked on `usb-run` (#215, head 105c2522). Brief: `~/.local/state/openpmr/briefs/usbctl-gaps.md`. Plan: #268, `docs/reports/remote-ctl-plan.md` on `remote-ctl-plan`, "Gaps and what each runner needs". Radio: receive only, nothing keyed, image sitting-22dec.

## The brief against the code
The plan was written against an older `usb-run-2`; `usb-run` at 105c2522 already holds rows R10-R19 (from `usbctl-levels`, `docs/reports/usbctl-levels.md`) for gaps 1, 3, 4 and a runtime check for gap 6. So no runner row was added: the job ran those rows on the radio, added the gap 6 host check and a guard test, and traced gap 5.
- Gap 1: R10 (`l` STRENGTH, RAWSTR, RFPOWER_METER, SWR, `L RFPOWER` 0.05, 0.5, 1.0 read back by `l RFPOWER`), R15 (`G TOGGLE`). These are every level the driver reads (`has_get_level` in `rigs/guohetec/pmr171.c` at Hamlib 08f351a5d: RFPOWER, RAWSTR, STRENGTH, RFPOWER_METER, SWR). `U TUNER 0/1` and `u TUNER` are R11, which the code makes a TX row (`PRESS_ROWS`: a short press may key until a K2 run shows it doesn't), so R11 was not run here: the brief's "receive only" and the code disagree, and the code was followed.
- Gap 3: R12 (0x0F-0x12, 0x18-0x1A, 0x27, 0x53, 0x66, 0xF0, 0x02-0x05), R13 (0x1D), R14 (0x22), R16 (0x39). None keys or writes calibration, the region or the model.
- Gap 4: R17 (MENU_READ, SET_DESC, SET_STEP), R18 (TUNER_STATE, HOP_STATE, CRYPT_STATE pushes, TIME_SET), R19 (MEM_SET, CHAN_SET on a spare channel, emptied after). The plan's TUNER_MEM and TUNER_MEM_CLEAR are not in `docs/protocol.md` or `firmware/oproto/oproto.h` (only TUNER_STATE 0xA8, a push), and the link has no HOP or CRYPT set message (those states are pushes; hop and crypt are settings rows): nothing more to send.

## Gap 5: scan
`app/src` is `main.rs` and `serial.rs` (336 lines): it finds the radio's serial port and sends no link message, scan or other. `docs/protocol.md` has no scan message (scan appears only as the skip flag of MEM and channel tag 0x0C). The firmware starts a scan from the channel UI (`pmr171_chanui_glue.c` `scan_begin`, actions `CUI_A_SCAN_MEM`, `CUI_A_SCAN_BAND`), reached by holding LEFT or RIGHT on the panel (`docs/app-review.md` row Scan; its settings rows 554-556 and 491). What the plan should check: the scan settings rows by SET_GET and SET_VALUE with restore (an R5-style row), and scan start and stop by the link's KEY message (a hold of LEFT or RIGHT, then a press to stop), read by STATE's frequency moving and then holding. Whether a KEY hold over the link starts the scan as the panel does is not known until a row runs it.

## Gap 6: G TOGGLE on the host
`tools/catsim/hamlib.sh` row `vfo-toggle` (`make -C firmware hamlib`): `G TOGGLE` then `v`; fails if any frame but 0x0B and 0xF0 reaches the harness. By hand on catsim (22 Dec), Hamlib 4.7.2 (stock, 40f63488f) and the patched 5.0.0~git (08f351a5d) both answer "Feature not available" and send no frame. So the driver lists RIG_OP_TOGGLE in its caps with no `vfo_op`: the caps entry is the thing to change, or a `vfo_op` added; which is the driver's owner's choice, not made here.

## Commits
- d0e8ff93: `tools/catsim/hamlib.sh` row `vfo-toggle`; `test_gap_rows_cannot_key` in `tools/usbctl/test_usbctl.py` (R10, R12-R19: not TX rows, and without `--tx` the guards refuse CAT 0x00, 0x07 d0 0, 0x21 d0 0/1/2, link PTT 1, TEXT_SEND with text, rigctl `T 1`, `U TUNER` 0/1/2, `G TUNE`; R11 stays a TX row). No runner code changed: `usbctl.py` is 105c2522's.
- Host runs on d0e8ff93: `pytest -k gap_rows_cannot_key` 9 passed. `make -C firmware hamlib` (stock rigctl 4.7.2 on PATH): 34 passed, 0 failed, 7 answers differ (as before; `vfo-toggle` passes, its answer is rigctl's trace text). The pattern was checked to catch 0x1B, 0x07 and 0x21 frames and pass 0x0B and 0xF0. The whole file and the full host suite: not run (the merge-check queue).
- Finding, not fixed: `make hamlib` with `~/.local/hamlib-openpmr/bin` first on PATH: 4 passed, 30 failed; after the first row the harness logs no frame at all, so that run's `vfo-toggle` pass proves nothing. Cause not known; the target uses the stock rigctl by default.

## Radio run (22 Dec 2026, 10:18-10:31 UTC, receive only, nothing keyed)
Folder `~/Work/pmr171-re/swd/runs/usbctl/20261222T101851Z-gaps/` (`progress.txt`, one `.out` and folder per row). Script and state reader: `~/Work/pmr171-wt/usbctl-gaps-job/rows.sh`, `snapshot.py` (not committed). Runner `usbctl.py` at 105c2522 with `--elf` the sitting-22dec ELF (`~/Work/pmr171-wt/sitting-22dec/build/uhsdr/fw-i40h7-pmr171.elf`, sha256 e88d4c23...); that this ELF is the flashed image was taken from the coordinator's earlier row script, not checked against flash here. Idle before each row (no run.py, rigctl, rigctld or openocd), no merge check, and `t` read 0 after every row.

| Row | rigctl | Result | Values read |
|---|---|---|---|
| R10 levels | patched 5.0.0~git 08f351a5d | pass 6/6 | STRENGTH 0, RAWSTR 18, 0x2D d0 18 (no TX bit), RFPOWER_METER 0.0, SWR 0.0, `t` 0, probe txrx 0, three times; `L RFPOWER` 0.05, 0.5, 1.0 read back as steps 1, 12, 25 by STATE and the probe; start step back |
| R10 levels | stock 4.7.2 40f63488f | FAIL (runner error) | `ValueError: 'error'`: by hand, stock rigctl answers "Invalid parameter" to `l` STRENGTH, RAWSTR, RFPOWER_METER, SWR and RFPOWER: Hamlib 4.7.2's driver reads no levels. The runner should report that as not supported instead of crashing (not changed here) |
| R15 G TOGGLE | patched | pass | exit 0, "Feature not available", 0x0B VFO A, A and B unchanged |
| R15 G TOGGLE | stock | pass | the same |
| R12 CAT gap commands | none (CAT) | pass 94/94 | on 14.074 MHz USB, set for the row (NR needs a USB frequency); restored |
| R13 band 0x1D | none | pass 16/16 | wires 1-13 and 0, 14, 255; frequency and mode back |
| R14 span 0x22 | none | pass 8/8 | 0x0B d16 5, 4, 3, 2, 1, 0, then 0, 0 for 6 and 9; code 0 back |
| R16 spectrum 0x39 | none | pass 5/5 | 512 points (8-28), CRC good, one frame each |
| R17 menu, SET_STEP | none | pass 6/6 | handset volume back |
| R18 pushes, TIME_SET | none | pass 8/8 | TUNER_STATE 00 05 ffff 0000 00, HOP_STATE off, CRYPT_STATE off; TIME_SET listen-only ERROR 4, in control no ERROR. TIME_SET is not undone: the radio holds the host's UTC |
| R19 channels | none | FAIL 3/4 | spare channel 999, cleared after. CHAN_SET tag 0x0C 0x02 (TX off) read back 0x00: the known gap that waits on #251 (chan-txoff) |
| R11 tuner | not run | | a TX row in the code (above) |

Radio state, before and after (rigctl patched; probe): 7.130 MHz FM, VFO A, `t` 0, probe txrx 0, power step 29, split 0, dial 7130000, dmod 5, both times. Tuner: not known: the patched driver answers `u TUNER` "Feature not available" (no tuner bit on this image), and the probe read no tuner symbol. `l RFPOWER` read alone answers "not set through this driver yet" (the patched driver reports it only after an `L RFPOWER` in the same session). Changed and not put back: the clock (R18 TIME_SET).

Totals: 10 of 12 runs pass; 2 fail (R10 on stock Hamlib: runner parse error; R19: firmware, #251). Nothing keyed; no TX read.

## Follow-ups (coordinator, 22 Dec 2026)
- f7a586be: the patched-Hamlib `make hamlib` failure was the check, not the driver. Hamlib master (since 4b39d3cd6, Sep 2026) sets TIOCEXCL on the port; catsim keeps its pty slave open, so the flag outlived the first rigctl and every later open failed with EBUSY (row 2's trace: "Device or resource busy"). `hamlib.sh` also took rigctl's exit from PIPESTATUS after `got=$(a | b)`, which is the substitution's last command, so those failed opens passed as exit 0. Fixes: catsim clears TIOCEXCL each pass and hamlib.sh reads rigctl's own exit (both as on `hamlib-drv` d647aee8f, which is not merged; the exit fix is new); the split rows expect 0x1C on a driver that lists the levels (the patched one sends it, 4.7.2 sends 0x07 0x1C), as `hamlib-drv` has. The model number, version and library path were right (`ldd`: `~/.local/hamlib-openpmr/lib/libhamlib.so.5`). radio-hamlib-1's 45/45 ran on `hamlib-drv`'s check, which has these harness fixes and more rows. On f7a586be: stock rigctl 34/34, patched 34/34. `~/Work/hamlib` unchanged.
- 40dcf53e: R10 asks `l STRENGTH` first; "Invalid parameter" (4.7.2 prints it on stdout with exit 0) skips the row (exit 4) with that reason, before anything is set. Test `test_R10_skips_a_hamlib_with_no_levels`. On 40dcf53e's code: it and 22 R10, R15, gap and level tests passed (23). Before the fix: not shown. A copy of `tools/` with the old `usbctl.py` failed at collection, outside the worktree, so the test never ran on the old code. The test asserts exit 4, while the old code crashed with exit 1 on the radio. R10 not re-run on the radio (no radio in this round).

## Next
- R10 on the stock rigctl on the radio, to see the skip.
- R11 and `U TUNER` once a K2 run shows a short press never keys, on an image that answers 0xF0.
- Gap 5: a KEY-hold scan row, if the plan takes it.
