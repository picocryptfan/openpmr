# link-fixes: the Bluetooth mic PTT needs the owner's accept and ends when the link goes, and link steps keep to the pass's cap

Agent: pmr171-dev, Opus high (TX key paths from a radio link). Call budget 40, hard: about 6 for reading, 20 for code and tests, 7 for builds, the last 7 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 08:01 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/link-review.md` found no path past TX Lock, the TX range or the SWR trip, but three fixes before release (A to C) and two small notes (D, E). The owner wants full control from a phone or laptop, and nothing else that reaches the radio by Bluetooth may key it.

## Read only

- `docs/reports/link-review.md` (all), `docs/reports/bt-fw.md` § PTT, `docs/reports/bt-link.md`, `docs/protocol.md` § control.
- `firmware/btmod/`, `firmware/oproto/` (control and the accept prompt), `docs/pin-map.md` (search for a Bluetooth module link or state pin); the fork's `pmr171_bt_glue.c`, `pmr171_oproto_glue.c`, `pmr171_menu_glue.c`, open by function.

## What to do

1. **A, the mic PTT needs an accept:** the module passes a paired phone's bytes through, so `04 00 00` can come from any sender. The first mic PTT after each Bluetooth connection shows the radio's accept prompt, as our protocol's control does, and keys nothing until the owner accepts on the radio; a refusal or a new connection resets it. Say in the report which device check would tell the mic's frames from a phone's (the module's own mic channel, a status line), so the prompt can later be dropped for the real mic. Host tests: no key before the accept; key after it; reset on reconnect; refused in `-DPMR171_RX_ONLY`.
2. **B, the mic PTT ends with the link:** it unkeys at once on any sign the link is gone: the module's DISCONNECT line, its reset or loss, line errors, the 5 s silence rule closing the Bluetooth port, and the module's link or state pin if `docs/pin-map.md` has one (read it only; the pin check must stay as it is). The TOT stays the backstop. Host tests for each.
3. **C, SET_STEP keeps to the cap:** each encoder step a link frame asks for counts against the pass's step cap, and during TX it is held to the same 16 steps per pass as SET_VALUE, the rest carried over. Host tests: a 127-step frame during TX takes several passes; the SWR trip's pass is never skipped.
4. **D and E:** a take-back cancels a SET_VALUE in progress; a refused key-up clears the Bluetooth PTT state. A host test each.
5. **Report** `docs/reports/link-fixes.md`, at most 40 lines: each item with its tests and commits, the warnings, the device rows that would confirm A to C (`link-review.md` § Next), Next.

## Leave alone

- No device calls. No new config ids (ids 495 on belong to queued jobs). The TX check, `firmware/txpolicy` and the receive-only image's TX refusal stay as they are.
- `store-grow` runs in the fork's config store and the FM settings, and `runner-fixes` in `tools/swd`: keep out of those files.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; the web tests (`web/test`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time: the script holds a machine-wide lock, so never start a second build while one of yours runs. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass.

## Done when

Branch `link-fixes` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/link-fixes` from `origin/link-review` (the settings-fixes work and the review), the fork's at `~/Work/pmr171-wt/link-fixes/uhsdr` from `origin/settings-fixes` (`cd4da284`). Hand back at most 10 lines.

## After

The coordinator merges, then the device rows in `link-review.md` § Next, with the owner at the radio.
