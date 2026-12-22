# Tuner record write: retried, and a note when it keeps failing

Job `tuner-write-retry` (21 Dec 2026), branch `tuner-write-retry` from master 1e030df4. Follows finding 1 of #230 (`docs/reports/tuner-save-trace.md` on `origin/tuner-save-trace`): a failed flash write of the tuner record was lost without notice. No radio used.

## Done

Commit 3ff1ba3f, all in `uhsdr/mchf-eclipse/drivers/pmr171/pmr171_tuner_glue.c` unless named.

1. `write_changed` (:650) counts the writes `ConfigStorage_WriteVariable` refused (any result but 0, HAL_OK) and returns that count. `Pmr171Tuner_LoadMatches` ignores it as before; the start-up carry-over is not in this job.
2. `save_record` (:662) hands the result to `save_after` (:352). A failed try marks the record to save again (`rec_dirty`), so it is tried on a later receive tick. The TX check is unchanged (:667): during TX nothing is written and the record stays marked, and the tick asks only in its receive branch (:535).
3. `save_due` (:340) spaces the tries: the gap starts on the first tick after the failed write returned, so a write that blocked for a page move's erases does not eat into it.
4. After `TUN_SAVE_TRIES` failed tries, `save_after` returns the note "Tune: match not saved to flash" once and leaves the record unmarked: no more tries until a tune ends with a match or bypass (`end_tune`, :375) or a slot is cleared (`Pmr171Tuner_ClearMemory`, :694). Both call `rec_changed` (:333), which marks the record and starts a fresh set of tries.
5. The note shows the way the tuner's other results do: `Pmr171Tuner_Tick` returns it and the UI tick shows it with `UiDriver_ShowTxProtect` (`drivers/ui/ui_driver.c:8343-8347`, red text over the scope, held 1 s, `:3068-3087`). When another note is due on the same tick, the save waits one tick (:535), so neither is lost. The note is 30 characters, inside the 32 a line holds there.

## Choices

- `TUN_SAVE_TRIES` 4 (the first try and 3 more), `TUN_SAVE_GAP_MS` 5000 (:328-329).
- Why a gap: a write that finds the store's page full moves it, with sector erases the code says take seconds (`misc/v_eprom/uhsdr_flash.c:294`, per #230; not measured). The write blocks the UI tick that long. Tries back to back could hold the radio over and over; 5 s from the end of the last try leaves the radio running between them.
- Why a limit: each try programs one flash word per changed id (3 ids per changed slot) and can start a page move. Four tries bound what a write that keeps failing can use to 4 times one save's slots and moves. The flash's erase endurance is not in the repository and was not checked here.
- Why 4: a cause that clears in seconds gets about 15 s to clear; one that doesn't is shown after that. How often a write fails on this radio, and why, is not known (#230, finding 1).

## Tests (on 3ff1ba3f)

- `test_tune_glue`: 0 failed, with the new `test_save` (`firmware/test/test_tune_glue.c:127`). The Makefile cuts the glue's own block, from `#define TUN_SAVE_TRIES` to the end of `save_after`, into the test (`build/tuneglue_save.c`), and fails the build if the tick's `if (!say && save_due(ms))` line is gone from the glue. Covered: a write that works is tried once; one failure then a retry after 5 s and no sooner; a store that keeps failing gets 4 tries and exactly one note, then nothing more; a changed record is tried at once with fresh tries, also in the middle of a gap; a failed write that blocked 3 s gets its gap from its end; during TX nothing is written and the record stays marked.
- Not reachable from a host test: `save_record` itself and the tick around it (the glue needs the fork's headers); the test copies their shape (`rx_save`, `ticks`).
- The test catches the fault: three edits of the glue each made it fail (gap counted from the try's start: 4 failures; no limit: 3; tries not reset by a new record: 1). Before this change there was no retry to test.
- `test_tuner`: 1312 checks, 0 failed.
- `firmware-pmr171`: not built. A merge check (worktree `check-222`) was running from before this job's first commit and, at about 7 of a usual 46 minutes, would have outlasted the job's budget; heavy runs wait for it. Left for the coordinator. Panelsim, which also compiles the glue, was not run for the same reason.
- Master merged in (89dff294, 21 Dec 2026), two conflicts: in the glue's `Pmr171Tuner_ClearWhy`, master's `tun_mem_clear_why` refusals kept, with this branch's `rec_changed()` in place of `rec_dirty = 1`, so a clear still starts a fresh set of tries; in `test_tune_glue.c`, both sides kept (`test_save` and master's `test_rly_begin`, both run from `main`). Master has no save retry of its own. On 89dff294: `test_tune_glue` 0 failed, `test_tuner` 1349 checks, 0 failed; firmware and panelsim not built (the merge check runs both).

## Docs

None out of date that this job found. `docs/reports/tuner-save-trace.md` (not on master yet) still describes the gap as open.

## Next

- Coordinator: `tools/build-uhsdr.sh firmware-pmr171` and panelsim on this branch, or the merge check, which runs both.
