# radio-check-11 report (11 Dec 2026, 03:01-03:07 UTC, receive only)

Brief `docs/briefs/radio-check-11.md`. ELF merge24-87f8933b (master 101adbc9, fork 87f8933b). Script `rc11.py` (on rc10.py, rc5.py, rc5lib.py) runs master 101adbc9's `tools/` and `pmr171/`, extracted to `$CLAUDE_JOB_DIR/tmp/rc11/tree`: this branch's base (9662b595) lacks link-keys' `symbol --offset`, and origin/master was still 9662b595. Evidence `r1-row.json`, `r2.json` (`r2-first.json`), `r2b.json`, `r3.json`, `r56.json`, `sym-*`, `sc-*` there (not committed). Link STATE modes 0 LSB, 1 USB; `vfo[]` 0 USB, 1 LSB.

1. **Install**: PASS. Port and `openocd` free; `flash-boot-test --write` rc 0, sectors 1-7 and 8-9 read back ok; `pmr171_calib_imported` 1; `diag` "problems: none"; `store-check` valid (layout 3). STATE 3 503 000 LSB before and after; A 80 m 3 503 000 LSB, 40 m 7 003 000 LSB, 20 m 14 003 000 USB after.
2. **Encoder steps**: FAIL (one case). The brief's step read is the wrong field: `ts`+0x190 is `uint8_t tune_step` (gdb `ptype/o ts`), read 0; the step in Hz is `df.tuning_step` (`df`+8): 500 on 20 m USB. From 14 200 000: +1 moved 1 step (14 200 500), **+4 moved 0**, +53 moved 53 (14 227 000), -4 moved -4 (14 225 000); the same on the run before. Near the limit (100 kHz, `rfp_tune.c`): from 101 000, -4 stopped at 100 000 (2 steps). Diagnostic r2b, one link: 4, 4, 1, 1, 2, 4, 3 moved 4, **0**, 1, 1, 2, 4, 3. In all three link sessions the second turn (seq 7) moved nothing and its KEY_DONE came after 147-153 ms (the others 9-30 ms); the cause is not known.
3. **KEY_DONE**: PASS. Every turn's KEY_DONE (0x33, `2003`) carried its KEY's seq, and the STATE_GET sent after it showed the move (the dropped second turn showed none, matching `tune_new`). KEY MODE: press seq 4, KEY_DONE seq 4 (`1000`) at 197 ms; release seq 5, KEY_DONE seq 5 (`1002`) at 3 ms.
4. **symbol past 64 words**: PASS. `--sym ts --offset 0x160 --words 2` read; `ts.digital_mode` (+0x162, offset 354 by `ptype/o`) 0 with STATE USB, before and after the MODE press. Only USB was seen: no digital mode was set against it.
5. **Stored dials**: PASS. `settings-read --dials` (settings-check 7802abff) rc 0: sector 10 valid, 11 blank; A band 0 3 503 000 LSB, band 2 7 003 000 LSB, band 4 14 003 000 USB, the same as `vfo[]` in RAM after the save (5 -> 6, 12 s). Key slots: 1, 3, 4 "empty (never set)", 2 "empty (cleared)". Dump files of 256 KB left after the row: 0 (searched `/tmp`, the runs folder, the settings-check worktree, the job folder).
6. **End state**: PASS. 40 m 7 003 000 LSB, 20 m 14 003 000 USB, end 3 503 000 LSB, RX = TX, STATE 15 bytes (RIT/XIT absent), Hop off (setting 0, state 0), VFO (chanui 0), "USB control" Allow; `store-check` valid (layout 3); `diag` "problems: none".

Findings: (a) the second link turn of a session is dropped (row 2). (b) The MODE press opened panel 12 (`st.panel` 12) and left the mode at USB; a second MODE press closed it (panel 0) before row 6. (c) The brief's and link-keys' "tune step at `ts`+0x190" names `ts.tune_step`, not the step in Hz.

No PTT, TUNE, long 1-4, hold or key-up. Link frames: STATE_GET/SET (one receive tune to 101 000), KEY (ENCODER turns, MODE press and release). No CAT. Flash write: the install. No SWD write.

## Next
The coordinator: a job for finding (a); the brief template's step read for (c).
