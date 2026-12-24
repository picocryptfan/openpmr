# stick-dialog: a native dialog before the app formats a stick (21 Dec 2026)

Branch `stick-dialog`, from `stick-maker` at 96a22e5f (#244). Follow-up to the review of #244 by Aram (21 Dec, 18:23 UTC):
a script running in the page could call both `stick_confirm` and `stick_make`, so the page's own confirm step
could be skipped. Now the confirm comes from a dialog the page can't open, answer or skip.

## What changed (code 7f0ce5c9)

- `stick_confirm` re-checks the drive (listed with that key and a "format" plan), then opens the app's own dialog
  over the main window (`tauri-plugin-dialog`, a warning-type message dialog). Title "Erase this USB drive?"; text:
  "Everything on this drive will be erased:", then model, size, serial (or "no serial number shown") and device,
  the layout it has now, and "The format deletes all of it, and that can't be undone. Then the firmware is written
  to it." Buttons "Erase and format" and "Leave it".
- Only the Erase button's own result issues the one-time token (`stick::confirm_format`). Leave, any other result, a
  closed dialog (no result) or no answer in 120 s (`ASK_SECS`): no token, and any older one is dropped first. After
  Erase the drive is listed again and must still match the key, or no token. One dialog at a time: a second call
  while one is open is refused without a dialog. The token rules in `stick_make` are as before (300 s, once, last
  issued, this key).
- The dialog sits behind a trait (`stick::Ask`), so tests answer it; `main.rs` has the plugin's version (`DialogAsk`).
- The page can't call the plugin's own commands: `capabilities/default.json` still grants only `core:default`.
- The page: the Format button now checks a firmware is chosen, shows the page's details of the drive
  (`confirmText`, what it holds) with "Answer in the window the app opened.", and goes straight to the write after
  the token. Its own "Yes, erase" and "No, leave it" buttons are gone (`index.html`, `stick-ui.js`); `yesText` in
  `stick.js` is left, still tested, unused by the page.
- On timeout the dialog may stay on screen; a click there then does nothing (the waiting channel is gone).

## Dependencies (Cargo.lock)

`tauri-plugin-dialog = "2"` (crates.io). Cargo.lock gained 5 packages, no version of an existing one changed:
tauri-plugin-dialog 2.9.0, rfd 0.18.0, tauri-plugin-fs 2.8.0, tauri-plugin 2.8.0,
objc2-uniform-type-identifiers 0.3.2 (macOS only).

## Tests

New: `only_the_erase_click_in_the_apps_dialog_gives_a_format_token` (Leave, Closed, TimedOut: no token, the older one
dropped; Erase: token once, the text names model, size, serial and device; a gone key: no dialog; a stick swapped
while the dialog was open: no token) and `one_format_dialog_at_a_time`. Before the change they don't compile
(`confirm_format`, `Ask`, `Answer` don't exist).

Results: none. Neither the cargo tests nor `node --test web/test/stick.test.js` ran, so the Rust change has not
been compiled yet. The run waited on a merge check that started about 18:21 UTC and was still going at 18:55, when
the job's call budget ran out. The run was stopped then (nothing left waiting). That the new tests fail before the
change is by reading only.

## Limits

- On the owner's machine the udisks2 password window is at the open (OpenDevice `auth_admin_keep`), and Format of a
  removable drive needs none. Other distributions' udisks2 policies may ask a separate password at the Format: not
  checked.
- The dialog was not shown on a screen in this job (no run of the app); what it looks like on the desktop is not known.

## Next

Draft pull request #257 (base `stick-maker`) is open. Left: once no merge check runs, in the worktree:
`node --test web/test/stick.test.js` and `cd app && ../tools/capped.sh 8G timeout 2400 nice cargo test --no-fail-fast`.
Then put the counts in this report and in #257's Checks. Show the dialog once on the desktop: press Format on a stick
that needs one, then Leave it, and check that nothing changed.
