# rx-diag: why receive rows R6, R8 and the SPI NOR read failed (21 Dec 2026)

Work from the run records of the receive-only radio job of 21 Dec (image `sitting-cw` 5c2ec4a2, runner `usb-run` ef8408ae) and the source. No radio, no build. Stopped at the call budget: findings 1-4 traced, finding 5 (NOR) not started, no fix committed yet. Line numbers are `sitting-cw` unless named.

## Findings

1. R6 0x23 reference level read 0 for every set. Firmware, on `sitting-cw`: the image has no reference level. `glue_set_level` (`pmr171_cat_glue.c:571`) passes 0x23 to `cat_ctl_map` (`firmware/cat/cat_dispatch.c:562-580`), which has no case for it, so nothing is set; `glue_fill_params` leaves byte 15 at 0 (comment at `pmr171_cat_glue.c:710`). The restore passed because the start value was 0 too. High confidence.
   - On `sitting-22dec` and `master` (68c7a0ff) the answer changes: commit 2cb7c1ea wires 0x23 (`pmr171_ref_level`, master `pmr171_cat_glue.c:579`, `:628`) but reports byte 15 as `0x15 - level` (master `:737`) while storing the level as sent. A set of d then reads back 21 - d, so every value fails (21 - d never equals d), and the restore sends the start byte 16 back as a level, leaving REF at 16 instead of 5. Firmware bug on master, high confidence from the code. The stock reports byte 15 as 21 minus a stored value (`docs/reports/bw-cat-trace.md:32`), but its 0x23 setter is untraced, so whether the stock stores 21 - d is not known; the glue's own rule (`:709-710`, "each the byte its level command takes") and 0x24's pair (store 31 - d, report 31 - stored) both say byte 15 should read back d. Fix: report `pmr171_ref_level` itself, with a host test.
2. R6 0x24 spectrum speed: set 31 and 32 read 0. Firmware. 31 maps to `CAT_CTL_SPEC_SPEED 31 - 31 = 0` (`cat_dispatch.c:569`), the Settings row is kept in 0-30 (`pmr171_cat_glue.c:517`), and the fill reports 0 for any `ts.scope_speed` outside 1-30 (`:721`; master `:738`, unchanged on `sitting-22dec`). The stock reports 31 - stored (bw-cat-trace.md:32), which gives 31 for 0. Fix: `ts.scope_speed <= 30 ? 31 - ts.scope_speed : 0`, moved into a pure function under `firmware/cat/` so a host test can fail before it. Not checked: that `Pmr171UiApps_RowSet(ST_R_SPEC_SPEED, 0)` stores 0 rather than refusing it (either way the read is 0 today).
3. R6 RIT 0x29 and XIT 0x2A "none" at d0 0. Most likely the runner, not confirmed. In both, d0 0 is the first CAT frame of a port session opened straight after `link_state()` closed a link session (`tools/usbctl/usbctl.py:883-890`); every later frame in the same session echoed. The link's BYE is sent without waiting for anything and the port closed at once (`tools/rx-trial.py:294-300`, `usbctl.py` `link()`). In the firmware, USB bytes go to the link while `op_open` is set (`pmr171_oproto_glue.c:150`), which only the main loop clears, after the link decoder is idle (`:1566-1571`); a CAT frame that lands before that pass would go to the link decoder and get no echo. Against it: the CTCSS check opens its CAT sessions the same way after a link session and all passed, so a timing difference would have to explain it; not known. The value itself is not the cause by the code: 0x29 and 0x2A at d0 0 take the same path as every other value (`cat_dispatch.c:290-295`). Unchanged on `sitting-22dec` (its oproto glue diff is 2 lines, not this path).
4. R8 LOG_GET 0, 5 answered ERROR 1 to 0x68. Expected: this image has no log. The glue has no LOG_GET case and answers unknown types with ERROR 1 (`pmr171_oproto_glue.c:1291`). Its HELLO_ACK caps are 0x3F9FFE7F (R8 frames, first type 2), bit 7 clear; pull request #224 documents "A radio without a log (cap bit 7 clear) answers ERROR 1". The runner (`usbctl.py:701-710`) takes any ERROR as a fail. Runner fix: pass ERROR 1 when cap bit 7 is clear, fail it when set. The same on `sitting-22dec` and master (no LOG_GET handler found in the glue there either: not re-checked line by line).
5. NOR JEDEC ID 00 00 00: not started (budget). Nothing found or ruled out.

## Done
- Branch `usb-run-2` from `origin/usb-run` (ef8408ae): this report only. No `rx-fixes` branch yet.

## Next
1. `rx-fixes` from `origin/master`: byte 15 reports `pmr171_ref_level`; byte 16 reports 31 for `scope_speed` 0; both through pure functions in `firmware/cat/` with host tests in `firmware/test/test_cat.c` that fail first; draft pull request.
2. `usb-run-2`: R8 LOG_GET passes ERROR 1 when HELLO_ACK cap bit 7 is clear; for RIT/XIT, open each CAT session after a link session with a 0x2E read retried (capped) until answered, so a lost first frame can't count as a fail, and log when a retry was needed (that settles finding 3 on the next run).
3. NOR: read `docs/reports/nor-flash.md`, `firmware/norflash/`, `tools/swd/run.py` nor-read and the record `20261221T170730Z-nor-read.txt`; check what clock, pins and chip select the running image sets up for the NOR's SPI.
4. A radio re-run on `sitting-22dec` with today's runner should show: 0x23 every value read as 21 - d and the restore failing with REF left at level 16 (0x23 with d0 5 puts it back); 0x24 31 and 32 still read 0; LOG_GET still ERROR 1.

## usb-run-3: R1 and R2 link losses, R4's power steps (21 Dec 2026)
From radio-rx-2's run folder (local only) and the runner at ef8408ae; no radio.

R1 and R2, known:
- Both ended in `Cat.status()` (`tools/usbctl/usbctl.py:271` before d58fb02d): one CAT 0x0B unanswered in 1 s.
- Both came in the CAT session opened straight after a link session that changed the radio by STATE_SET: R1 at its first link point, 1.8 MHz set from 450 MHz (the run's only UHF to HF jump; the CSV's last rows are the CAT path's 450 MHz reads), R2 at its third link step (mode 2; modes 0 and 1 by the same path were followed by CAT answers). Those link sessions lasted 0.136 s and 0.040 s and ended with BYE (frames logs), and a CAT session holds no HELLO, so the radio's 5 s idle close (`RTSRULE_IDLE_MS`) is ruled out.
- The 0x2E settle read before the 0x0B answered on its first try (no "0x2E after a link session" row in either CSV).
- R2 took 1.05 s from its last CSV row (70.751 s) to its end (71.8 s), the 1 s 0x0B wait included, so the restore's 0x0A and 0x09 after it (1 s each without a reply) were answered: the radio answered CAT again at once. R1: 1.3 s.

Not known: whether the 0x0B reached the radio, and whether its reply was lost or came after more than 1 s. The runner logged no CAT frames. The port is opened without an exclusive lock (`tools/rx-trial.py:128`), so another opener is not ruled out either. What settles it: a re-run with d58fb02d, whose frames log now holds the CAT frames (`"path": "cat"`) and the run time (`run_t`) of every frame: two 0x0B replies after the second ask mean a late reply, one means a lost one.

Done (d58fb02d, `tools/usbctl/`):
1. CAT frames in the frames log, both ways; link frames gain `run_t`.
2. A 0x0B unanswered in 1 s is asked once more (2 s) and recorded as a failed check "0x0B reply", with how the second ask went; the row goes on. A second miss still ends it (LinkLost). TX rows (T, X) never ask twice, so an unkey never waits on it. Default chosen: a failed check, not a note, so a lost reply can't pass a row.
3. R4: `STEPS` comes from the ELF, `pmr171_step_levelsInfo.count` checked against `pmr171_step_levels`' size (copied from runner-22dec's `txrows.py`; one copy once both merge). No readable count: the probe is refused ("never assumed"), and R4 without `--elf` is refused. Checked on the sitting-22dec ELF: 30. The TX rows' step labels follow it.

Tests: `test_usbctl.py` 113 passed, 8 skipped on d58fb02d. Failing before the fix (9): `test_steps_top_read_from_the_elf[25,30]`, `test_steps_top_missing_is_refused` (3 cases), `test_r4_steps_follow_the_image[30]`, `test_r4_without_the_image_is_refused`, `test_lost_0x0b_reply_recorded` (2 cases).

A re-run on sitting-22dec with d58fb02d should show: R1 and R2 pass if no 0x0B goes unanswered; if one does, a failed "0x0B reply" row with the frames to tell late from lost, and the rest of the row run. R3 pass. R4 30 STATE_SET steps and 26 0x28 points, the probe read as 30 - power_level: pass if STATE and the probe agree as on rx-2. R5, R7, R9 pass. R6: 0x23 and 0x24 still fail until an image with #254 is on the radio (item 4 above). R8 pass (LOG_GET ERROR 1 with cap bit 7 clear, d7aa7ef8).

Next: the re-run above, `--elf` given (R4 needs it).
