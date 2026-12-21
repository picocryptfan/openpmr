# first-turn report (21 Dec 2026, job 5g of the USB control plan, #237)

Result: no change needed. On master 642cfbdf the first dial turn from the app is not lost in the code, and the 130-150 ms first answer has a fix on master that a radio row passed on 11 Dec. No open pull request covers it (`gh pr list`, 21 Dec 15:4x UTC); none was needed.

## What happened, in order
1. link-keys-2 (rows A-E, 11 Dec 03:14 UTC, merge 24) and encoder-first (03:39 UTC): the first turn moved 0 and its KEY_DONE took 130-150 ms. Cause, from encoder-first's counters (`drop_take` 1, `take_why` 1): the linked view, opened once per link session by `ua_linked_poll` (`firmware/uiapps/uiapps.c:80-90`), made `Pmr171UiKeys_TakeTurn` take the steps off the dial; the view closed and passed the key on, but nothing tuned.
2. encoder-fix 6ba88c1d (merged 2969de85, 11 Dec 03:59 UTC): `uk_turn_taken` (`firmware/uikeys/uikeys.c:510-513`, `apps_up && !linked`) called from `Pmr171UiKeys_TakeTurn` (`uhsdr/.../pmr171_uikeys_glue.c:159`). Host test `test_turn_taken` (`firmware/test/test_uikeys.c:1067-1070`).
3. radio-check-12 (11 Dec 04:19 UTC, ELF merge25, master 17b9e87d): its image was after the fix (`git merge-base --is-ancestor 6ba88c1d 17b9e87d` true). Every turn moved, `drop_take` 0. It failed on timing only: the first KEY_DONE took 141 and 137 ms, with `max_uikeys_ms` 131. So a different cause from step 1: the turn closes the linked view, and the close redrew the whole main screen inside one `Pmr171UiKeys_Poll` pass (linked-off's static trace: `home()`, a full-screen rect, then `Pmr171UiKeys_Uncover()`).
4. linked-off (11 Dec 13:55 UTC): the linked view's default became "never" (setting 550, `firmware/settings/settings.c:10`, 106), and its page and close are drawn one 40-row band a main-loop pass (`ua_stage_start`/`ua_stage_step`). Rows: "never" first KEY_DONE 11 ms; "when linked" 6 ms. linked-off-2 staged the uncover (`uk_uncover_start`/`uk_uncover_step`, `firmware/uikeys/uikeys.c`): "when linked" 7 ms, `max_pass_ms` 53 (was 95). linked-off-3 (15 Dec) split the uncover further; it is on master (`uc_scale_ms` in `pmr171_keys_glue.h:74`).
5. radio-check-14 (11 Dec 15:31 UTC, merge 27): 550 read "never"; link open, 0.3 s, turns 4 4 1 1 moved 4 4 1 1, KEY_DONE 18, 15, 18, 11 ms. PASS.

So radio-check-12's failure was not the cause encoder-fix fixed: that fix held there. It was the linked view's one-pass close redraw, fixed by linked-off and linked-off-2. Not the runner's timing and not the page's.

## The page and the app
- The panel's knob (`web/settings-ui.js:166-169`) refuses a turn without control and sends KEY ENCODER through `Panel.turn` (`web/settings.js:196`); `Session.request` waits for KEY_DONE up to `replyMs` 1000 ms (`web/link.js:35`, 96-110), so even 150 ms never timed out.
- The app's own up/down and arrow keys tune by STATE_SET (`web/app.js:292-297`), not by a KEY turn, so the linked view never took them.

## Docs out of date
- `docs/public/release-notes-test11.md:67` still lists "in radio-check-12 the first turn failed on its timing" as a known issue. The tag `v1.0-beta1-test.11` (6e0d073b) holds 6ba88c1d and the linked-off code. Not changed here (published notes): the next release's notes can drop the line once the row below passes on that image.

## Tests
No code changed, so no host test was run: a merge check (pid 3981705) and a coordinator build were running, and the brief leaves the full suite to the merge-check queue. `test_turn_taken` and linked-off's `test_linked_off` are on master.

## Not known, and the radio rows that settle it
No radio row has checked the first turn with 550 set to "when linked" since linked-off-3's split (15 Dec), nor on any image after merge 27. Receive only, rx image of the next merge:
1. `tools/swd/run.py flash-boot-test --write` of the rx image, then `diag` (reads `pmr171_linkdiag`). Pass: problems none.
2. Row off (550 "never"): link HELLO and control, 0.3 s, then KEY ENCODER turns 4 4 1 1, 2 s apart, STATE_GET after each (linked-off-2's `lo2.py ELF off`, in the coordinator's job folder, not committed). Pass: moved 4 4 1 1, STATE = `df.tune_new`, each KEY_DONE under 30 ms, `drop_take` 0. Fail: any 0, or a first KEY_DONE of 100 ms or more.
3. Row on (550 set 1 over the link): the same turns (`lo2.py ELF on`). Pass: as row 2, and the linked view closes on the first turn. Then set 550 back to 0.
4. The same turns from the page's knob buttons with control held. Pass: "Turned the tuning knob" each time, never "did not answer".

Next: the coordinator runs rows 1-4 at the next merge's radio check; nothing else is owed by this job.
