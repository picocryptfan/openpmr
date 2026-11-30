# link-review: can a second link, or a settings fix, key TX or change a TX setting past the rules

Agent: pmr171-dev, Opus xhigh (a review of key, TX-setting and control paths before an image with them is flashed). Call budget 30, hard: about 22 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 07:52 UTC by the coordinator. Read only, both repositories.

## Why

`bt-link` (`docs/reports/bt-link.md`) puts our protocol on Bluetooth as well as USB, with control held by one port at a time; `settings-fixes` (`docs/reports/settings-fixes.md`) changed the take-back, the SWR trip's lowest value, the TX and action id lists and the link's load cap. The owner wants full control from a phone or laptop; the radio must still never key TX, or change a TX setting, past `docs/reports/tx-policy.md` and the control rules in `docs/protocol.md`.

## Read

- Both reports, `docs/reports/settings-review.md` (what was found before these fixes).
- The diffs: here `git diff cf78677 origin/settings-fixes`, in `uhsdr/` `git diff a33b0fde origin/settings-fixes` (both start before the `bt-link` merge, so they hold both jobs).
- Whatever code those reach: `firmware/oproto/`, `firmware/btmod/`, `firmware/keys/`, `firmware/txprotect/`, the fork's `pmr171_oproto_glue.c`, `pmr171_bt_glue.c`, `pmr171_menu_glue.c`, `pmr171_txpolicy_glue.c`, `radio_management.c` (`RadioManagement_SwitchTxRx` and the TX entry points).
- An ELF only if you need one: `tools/build-uhsdr.sh firmware-pmr171` once in your worktree (it waits on the machine's build lock by itself).

## Questions, each answered yes or no with the evidence

1. **Two ports:** can the port without control press a key, start TX, or change a setting? Can both hold control at once (a race between the accept prompt on each)? Does a dropped Bluetooth link (with the CONNECT and DISCONNECT lines guessed, and the 5 s silence rule) release held keys and unkey anything it keyed, at once?
2. **TX Lock:** with TX Lock on, can any path reach TX? `docs/reports/settings-fixes.md` says CW mode still reaches the TX switch (`radio_management.c` near 1576): does `RadioManagement_SwitchTxRx`'s TX check hold there, and on every other path that calls it?
3. **The id lists:** with `tx_ids` and `action_ids` as fixed, is any item left that changes what TX can do, or runs an action, without control?
4. **The SWR trip:** can any path (panel, link, CAT, the EEPROM import, a store from before the fix) set it below 2 or off?
5. **Keys:** can the take-back, or the link's key presses, make a long press or a key the stock reads as a TX app (`docs/hardware-reference.md`, stock single-key TX actions)?
6. **Load:** with 8 frames per pass per port and SET_VALUE spread over passes during TX, can a flood from either port stall the main loop, delay the SWR trip, or drop a release?
7. **Writes:** can clone-in, or anything else the links reach, erase or write flash sectors 0, 14 or 15 or the serial EEPROM?
8. **Bluetooth mic PTT:** do the `04 00 00`/`04 00 01` frames go through the TX check like USB's, and are they refused in the `-DPMR171_RX_ONLY` image?

## Report

`docs/reports/link-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, with its evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls. `store-grow` and `runner-fixes` are running: don't wait on them.

## Done when

The report is pushed on branch `link-review` (worktree `~/Work/pmr171-wt/link-review` from `origin/settings-fixes`; the fork, read only, detached at `origin/settings-fixes` in `~/Work/pmr171-wt/link-review/uhsdr`). Hand back at most 8 lines.
