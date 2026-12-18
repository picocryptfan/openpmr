# store-assess: where PR #6, the channel store, stands against 1.0

Written 17 Dec 2026 (UTC) by the store-assess job: read only, no radio, no code changed. Master is `origin/master` 244994ff (it holds 8f0c153e). #6 is `fix-store-v3` at df2193be (15 Dec), merge base 5615580f: 80 commits master lacks, and master has 341 since the base.

The brief says flash-room-3 (#64) moved the stores. It didn't: #64 changed only `uhsdr/mchf-eclipse/Makefile` (`-Os` on cold code, bank 1 +46,620 B) and its report. On master, settings stay in sectors 10-11 and channels in 12-13 (`uhsdr_flash.c:706`, `pmr171_flash_guard.h`).

## 1. What #6 adds
`git diff origin/master...origin/fix-store-v3`: 85 files, +5,020 and -852 lines. The parts that matter:
- CHS2 (`firmware/chanstore/chs2.[ch]`, 884 lines; `test_chs2.c`, 754): one store for settings, keys, channels and exts in sectors 12-13, layout byte 0x83. At the first start it migrates the settings page in 10-11 and a CHS1 log of layout 2 or 3. The CHS1 copy stays for a downgrade until a copy erases it.
- The flash guard narrows from sectors 10-13 to 12-13 (`PMR171_FLASH_WRITABLE_START` 0x08140000 to 0x08180000), so 10-11 are read once and never written. This is the first option in STATUS line 128 (both stores in 12-13, the image grows into 10-11); the 1.0 list's flash-room item reads "the store move, then `layout-11`" (roadmap line 46).
- `uhsdr_flash.c` (350 lines), the channel glue (183) and the fault code: TX refused with reason 17 (`TXR_STORE`) when no settings load, since TX lock is then not known; the note "STORE READ ONLY, TX OFF"; a watchdog-reset count that reads `RCC->RSR` or its saved copy.
- Reset store, the second row of System; HELLO_ACK caps bit 30 (CHS2) in the firmware, the web app and `pmr171`.
- Radio tooling: `tools/swd/storedump.c` (decodes a store dump with the firmware's own readers, and compares two), `tools/swd/store-run.sh` (steps 0-5), the `store-fault` row (#6's `device-runs.md` line 85), and 310 lines of `test_run.py`.
- Docs: 17 briefs and 5 reports, store-v2 to store-v3.

What master covers another way: CHS1, the append-only channel log in 12-13 copied once from the stock's sector 14 (`channels-store.md`), with chanstore-fix 1 to 3 and chanstore-reread's go for a first flash (29 Nov); the H7 settings store in 10-11 (`store-h7.md`, `store-grow.md`, `store-16.md`). Master's `device-runs.md` already lists `save-store --span 10-13`, `restore-store --from` and `flash-boot-test --from` (lines 92, 95, 102); whether master's `run.py` code for them matches #6's was not compared. Master has no `storedump` and no `store-run.sh`.

## 2. Does #6 still apply
Yes, as text. `git merge --no-commit origin/fix-store-v3` on a scratch branch from 244994ff gives 3 files in conflict, one hunk each. In each, both sides added lines at the same place, so both are right:
1. `firmware/Makefile`, the `test:` line: master adds `build/test_pwrtab`, #6 adds `build/test_chs2`. Keep both.
2. `tools/panelsim/main/stubs.c`: master adds the `Pmr171TxProtect_DriveOn` stub; #6 makes `Pmr171TxProtect_Tick` return a scene's note and adds the store stubs. Take #6's side plus master's `DriveOn` line.
3. `tools/swd/test_run.py`, at the end: master's J-Link probe tests, #6's store row tests. Keep both; no test name repeats.

Numbers checked for clashes in the merged tree: Reset store's key `ST_KEY_NONE + 50` is used once (master took +48, +49 and +54 to +57); wire 17 sits in the policy range (protection starts at 32), with `TXP_REFUSED_STORE` right after `TXP_REFUSED_NO_CALIB`; caps bit 30 is free on master (bit 29 is SETTAB).

Host tests on that merge (resolved as above, never committed or pushed, scratch branch deleted): the 11 test builds exit 0; test_flash_store 49/49, test_chan_glue 11/11, test_fault 8/8, test_oproto 0 failed, test_settings 6,433,159 checks and test_uiapps 68,379 checks with 0 failed; test_txpolicy, test_txp_glue, test_txrefuse and test_menuwalk pass. test_chs2 is not known: stopped at 60 s, then at 280 s, with nothing in its output file both times; #6's reports give no run time. Not run: the two images and bank 1, panelsim, `pytest tools/swd`, the web tests, the full suite.

## 3. The 1.0 line
"Settings and channels kept through power-off, with the storage reviewed" (`docs/release-1-roadmap.md` on `roadmap-1-0`, line 37). Master's two stores are a complete pair without #6; #6 is what frees 10-11 for `layout-11`, and it adds TX off when no settings load. The roadmap holds store-v2 out "until its device run passes (the owner's OK)" (line 67). Which store 1.0 ships on is the owner's call.

Code left, as jobs:
1. `store-v3-update` (Opus high, about 35 calls): merge master into `fix-store-v3` with the three resolutions above; time test_chs2 on df2193be alone and on the merge; build both images through `tools/build-uhsdr.sh` for bank 1 (#6 had 60,592 B free before `-Os`; flash-room-3 §3 puts it 41,676 B over the 64 KB floor after, not built); panelsim, `pytest tools/swd`, `node --test web/test/`. The full suite then runs in the merge-check queue.
2. `store-review-1-0` (Opus xhigh, about 30 calls): the storage review the 1.0 line asks for, on whichever store ships. #6 has had no review as a pull request; `store-v3.md` lists no review after store-v3-fix-3 (the read-only store with TX off, the watchdog count, caps at each HELLO).
3. Only if 1.0 ships on master's stores: port `storedump` alone (Opus high, about 20 calls), since no master row can compare a store before and after.

Radio rows. On #6: `store-run.sh` (`store-v2.md` § Device run script: 0 `verify-protected`; 1 `save-store --span 10-13`; 2 `flash-boot-test NEW --write`; 3 `save-store` again and `storedump compare`; 4 `store-fault`; 5 the downgrade, `flash-boot-test OLD --from`), the owner's OK for the writes. On master: `verify-store` and `save-store --span 10-13` (`device-runs.md` 88, 92); steps 8-9 at lines 223-224, a Power hold and our image's first start from power-off, inside another plan; `save-poll --power-off` (86) watches the stock's save (line 153), not ours. Missing: a row that sets settings and channels on our image, has the owner turn it off with Power and on again, then runs `save-store --span 10-13` and `storedump compare` against the copy taken before. In the store-run.sh steps as read, restarts go through SWD, and no step names a power-off with the Power key.

## 4. Update, split or close
Update, don't split. Its parts depend on each other: CHS2, then the narrower guard, then the migration, then reason 17 and Reset store for a store it can't open, then the rows that test it. Today's merge is three hunks. Close it only if 1.0 ships on master's two stores and the store move is dropped: the owner's call.

## Next
Done: this report. Left: the owner picks the store for 1.0; then job 1 (or 3), job 2, and the power-off row.
