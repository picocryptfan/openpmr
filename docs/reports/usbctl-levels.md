# usbctl-levels: runner rows R10-R19 and where every row stands (22 Dec 2026)

Branch `usbctl-levels` (#271, draft), stacked on `usb-run` (#215, draft, head ef8408ae). Head tested: 51ba2353. No radio, no firmware build, nothing keyed in this round (brief: `~/.local/state/openpmr/briefs/usb-run-ready.md`). Radio reviews: `~/.local/state/openpmr/reviews/radio-rx-N.md`, N as in the table; run folders under `~/Work/pmr171-re/swd/runs/usbctl/`.

## Tests: whole `tools/usbctl/test_usbctl.py` on 51ba2353 (catsim built, `make -C firmware build/catsim` up to date; under `nice`, load about 15 from merge checks)
- 147 passed, 2 failed, 0 skipped (the catsim cases run twice gave the same two failures). `-k 'not catsim'`: 141 passed.
- `test_catsim_cat_rows[R2]` FAILS: 4 failed checks, "mode read by cat" for CAT modes 3 (CW-L), 5 (WFM), 8 (PKT), 9 (DMR). The firmware maps them as `cat_rsel_from_cat` says (CW-L reads CW, the others keep the mode); the `op_mode` stub in `tools/catsim/catsim.c` keeps the raw value. Cause: 352195a1 made R2 expect the firmware's map (the radio passes R2: rx-3, rx-5) and the catsim case was not updated. A fixture mismatch, not a firmware or runner fault; not fixed here.
- `test_catsim_cat_rows[L6]` FAILS: "LinkLost: no 0x0B reply; 6 failed checks". The finding already in #215's body (a CAT header with LEN 255: the parser waits for 260 bytes with no idle drop). No fix to `firmware/cat` is on this branch.
- Older counts: ef8408ae 98 passed, 8 skipped; 0741f6a8 124/8; f82c879d 131 (not catsim); 3c50366b 141 (not catsim).

## Finding: the radio passes are on code #215 does not have
`usb-run-2` (527d05a3: d7aa7ef8 R8, d58fb02d R4 steps from the ELF and a lost 0x0B asked again, the 0x24 clamp) has no pull request. It reached a branch only through the merge b0c28b7e into #271, and rx-3 and rx-5 ran it. #215 at ef8408ae lacks it: on that head rx-2 had R1, R2 (LinkLost), R4, R6, R8 failing and R3, R5, R7, R9 passing. 352195a1 (R2, R7) is in #215. So #271 should merge with #215, or usb-run-2 goes into #215 first.

## Rows on the radio (latest result)
| Row | Latest result | Recorded | Still owed |
|---|---|---|---|
| R1 freq | pass 126/126, on usb-run-2 | rx-3, rx-5 | none |
| R2 modes | pass 27/27 (352195a1 in both runs) | rx-3, rx-5 | none: #215's "R2 re-run" is done |
| R3 VFO, split | pass 50/50 | rx-3 | none |
| R4 steps | pass 56/56, steps 26-30 too (#214) | rx-5 | none; fails on ef8408ae without usb-run-2 |
| R5 levels | pass, CAT 177/177, link 115/115 | rx-3 | none |
| R6 CAT levels | FAIL 233/234: 0x24 speed, set 32 reads 31, wanted 30 (0x23 passes) | rx-5 | cause not known (firmware read-back or the row); rx-5 says what would settle it |
| R7 TX settings | pass 51/51 | rx-3 | none: #215's "R7 re-run" is done (not repeated in rx-5) |
| R8 log, replies | pass 36/36 (LOG_GET ERROR 1 accepted) | rx-3 | none |
| R9 meters 600 s | pass, longest gap 0.57 s | rx-3 | the "S-meter moves with a known signal" check was not looked at |
| R10 Hamlib levels | FAIL 3/6: runner `STEPS` 25, image 30 | rx-6 | fixed in b0c28b7e (STEPS from the ELF); re-run `R10 --elf` |
| R11 tuner | not run: the gate got no 0xF0 answer | rx-6 | 0741f6a8: no answer now exits 4 "skipped". Owed on an image with the tuner bit and 0xF0 (#261). The CAT side of the bit was read by hand in rx-5 (it follows each press); the symbol read was refused (byte symbol) |
| R12 CAT extras | FAIL 88/93: mic gain ends, NR in FM, 0x18 | rx-6 | runner fixed in 0741f6a8, not re-run; run on a USB frequency for NR; whether the stock reads mic gain 0 and 100 is not known |
| R13 band 0x1D | FAIL 15/16: wire 12 read 225 MHz (VFO A's stored 2 m memory) | rx-7 | fix 3c50366b accepts the stored memory with `--elf`; re-run `R13 --elf` |
| R14 span 0x22 | pass 8/8 | rx-7 | 0x2E byte 14 read-back not known |
| R15 G TOGGLE | pass: "Feature not available", nothing moved | rx-7 | none |
| R16 spectrum 0x39 | pass 5/5 | rx-8 | none |
| R17 menu, SET_STEP | pass 6/6 | rx-8 | none |
| R18 pushes, TIME_SET | pass 8/8 | rx-8 | none |
| R19 channel store | FAIL 3/4: CHAN_SET flags 0x02 (TX off) reads back 0x00 | rx-8 | waits on #251 (chan-txoff, open): master stores only the skip bit (`memmap.c:246`) |

Tally of the latest results: 13 pass (R1-R5, R7-R9, R14-R18), 5 FAIL (R6, R10, R12, R13, R19), R11 not run. R10, R12 and R13 have runner fixes not yet run on the radio; R6 and R19 are not fixed. L1-L8 and T1-T4 are outside this report (see `usb-run.md`).

## #215's owed items
1. "catsim cases not run on 0c66037e": run on 51ba2353, 2 fail (above).
2. "R2 and R7 re-run owed after 352195a1": both passed in rx-3.
3. "Not yet: R5, R6": out of date; both exist and ran (rx-2, rx-3, rx-5).

## Design notes from earlier rounds (details in the commits)
- `4d430e3c` R10-R12 with guards (`l` levels, `L RFPOWER`, `u`/`U TUNER`, CAT 0x0F-0x12, 0x18-0x1A, 0x27, 0x53, 0x66, 0xF0, broadcast FM 0x02-0x05; 0x21 d0 2 stays `--tx`). `b0c28b7e` merge of usb-run-2 (one conflict, the fake's 0x28 step: kept `cat_power_step`). `0741f6a8` R11 skip, R12 wanted values. `f82c879d` R13-R15 (G TOGGLE sends no frame on Hamlib 08f351a5d). `3c50366b` R13 stored-memory fix (assumes VFO A is the active VFO). `27b5affd` R16-R19 (R19's channel holds STATE's RX frequency and mode, name "R19", TX off where CHAN_INFO lists tag 0x0C; R18 sends host UTC and doesn't undo it).
- The tuner inversion of radio-hamlib-1 row 8 was the Hamlib driver of that run (a blind toggle), fixed in the driver (ac831395f, 08f351a5d); R11's first step catches it (`blind_tuner`).
- Mic gain: the firmware clamps to 2-99 on purpose (UHSDR's Mic gain row, `uhsdr_board.h:113-114`).
- Not rows: TUNER_MEM, TUNER_MEM_CLEAR and scan (no link or CAT message). `docs/reports/remote-ctl-plan.md` is a copy from #268 and will conflict with it: take this copy's rows.

## Next
- Radio, receive only: `R10 --elf`, `R12` on a USB frequency, `R13 --elf`, `R6` (cause first), R11 on a tuner-bit image; each puts back what it changed.
- Decide: usb-run-2 into #215 or merge the pair together; catsim's mode stub for R2; the LEN 255 parser in `firmware/cat` for L6.
- Slip, round 12: one empty heredoc command (a no-op guard check), against the rule that a scripted edit is a script file, never a heredoc.

## Round 17: review-keyed-6's three lows (usbctl-lows, 22 Dec 2026; round 16 in the history file)
Branch `usbctl-lows` from `usb-run` 105c2522 (#215's head). Tests 90968e2d, code 1e62ba20 (`tools/usbctl/usbctl.py`, `tools/usbctl/test_usbctl.py`). No radio, nothing keyed.
- Low 1: `prot_on` takes the reply's flags and needs bit 0 (OPROTO_SF_NUMBER); `prot_seen` records a reply without it as "(no value: ...)". It runs in `pre_key`, `x_tx_path`, R7, and the TX rows' SWR trip check at setup, which ignored the flag too (its text is now "SWR trip on, in 2-10: 0 (off or out)"). Test: `test_a_protection_reply_with_no_value_refuses_every_keyed_row` (X, K1-K4, R11, T1-T3, each of the four protections; the fake replies flags 0 and 0, 0, 0, as look_row does). On 105c2522 all 36 fail: with the TX range's reply empty every row passed (X, K1, T2 keyed on the fake); the other three protections were refused, but the text didn't say no value.
- Low 2: R7 on a cut record (`restored: false`) of a protection off or out of range fails the item and says what is wrong (the file, its value, a run cut short, setting the radio alone doesn't clear it) and how to clear it: set it on and in range, then `R7 --r7-redo`. The new `--r7-redo` replaces only such a record, with the radio's value when that is on and in range; else nothing is recorded or changed. A cut record on and in range is restored as before. Tests: `test_r7_cut_record_off_says_what_is_wrong_and_how_to_clear_it`, `test_r7_redo_replaces_a_cut_record_off_with_the_radio_value`, `test_r7_redo_never_records_an_off_value` (SWR trip 0, watt protection 0, PA limit 90 each), `test_r7_redo_keeps_a_cut_record_on_and_in_range`. On 105c2522 all 10 fail (no clear step in the text; the option unknown).
- Low 3: `test_each_protection_off_or_out_refuses_every_keyed_row` (the same 9 rows and 4 protections; refused, no key-up, no press at the fake's `key()`). On 105c2522: 30 pass, 6 fail (SWR trip 0 on X, K1-K4, R11: refused by the setup check, whose text lacked "SWR trip on"; a text gap, not a safety one). The fake's `key()` does not see K2's and R11's presses; their check is the refusal and no key-up.
- Default chosen: `--r7-redo` records the radio's value as found. Not known: whether that value is the operator's or one left by the cut run's sweep (an end of the range passes); R7's text says to set it first. A review may prefer the firmware default.
- Round 2 (the coordinator's): the TX lock's and TX timer's replies with no value fail too (`valued`, in `pre_key`, `x_tx_path`, the TX rows' setup and X's timer set): a lock with no value never reads as off. `--r7-redo` records the radio's value, not the firmware default: the reviewer may choose. Test `test_a_lock_or_timer_reply_with_no_value_refuses_every_keyed_row` (9 rows, lock and timer): on 1e62ba20's code 18 failed, 499 deselected in 198.46s (0:03:18); on 3d440a27, the round's `-k` plus `lock or timer`: 256 passed, 261 deselected in 227.43s (0:03:47).
- Runs (under `nice`, load about 37 from merge checks): 105c2522's code with 90968e2d's tests, `-k 'every_keyed_row or r7_cut or r7_redo'`: 52 failed, 54 passed. On 1e62ba20, `-k 'every_keyed_row or r7 or swr or guard or prot or tx_range'`: 220 passed, 279 deselected. The whole file: not run (the merge-check queue).
- Next: a review of this round; #215 merges as it is, then this pull request moves to master.
