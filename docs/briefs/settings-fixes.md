# settings-fixes: the settings-review's six fixes before release

Agent: pmr171-dev, Opus high (key, control and TX-setting paths). Call budget 45, hard: about 8 for reading, 22 for code and tests, 6 for builds, the last 9 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 06:52 UTC by the coordinator. Building lane, both repositories. No new config ids.

## Why

`docs/reports/settings-review.md` found nothing that blocks a bench flash, and six fixes before release in what `settings-link` added: the operator can't always take control back, the link can turn the SWR trip off, two TX-changing items and three actions are missing from the refused lists, and a flood of link messages can stall the main loop during TX. `bt-link` (merged before you start) changed the same glue: per-port control and the drop.

## Read only

- `docs/reports/settings-review.md` (39 lines; each fix has its file and line), `docs/reports/bt-link.md`, `docs/protocol.md` § control.
- `firmware/keys/`, `firmware/menuwalk/`, `firmware/txprotect/`, `firmware/oproto/`; the fork's `drivers/pmr171/pmr171_menu_glue.c`, `pmr171_oproto_glue.c`, the keys glue, `ui_menu.c` by case, open by function.

## What to do

1. **Take-back, both ways:** the operator's LEFT on the panel always takes control back, even while the link holds a key or keeps re-sending a hold; a link's own LEFT never takes control back from the link. Keep panel keys and link keys apart in `firmware/keys` (it tracks one key at a time today). Host tests: a link holding a key and re-sending the hold while the panel's LEFT is pressed; a link's short LEFT press and release.
2. **SWR trip never off:** the threshold's lowest setting is 2, from the panel and the link alike; 1 is no longer offered, a stored 1 loads as the default 3, and `txprotect` never treats any value as off. Host tests for each. The owner may still say otherwise: if the coordinator changes this item before you start, follow the change.
3. **TX items:** add `CONFIG_FREQUENCY_CALIBRATE` and `CONFIG_PMR171_RFPATH_MODEL` to `tx_ids`. Sweep the CW keyer, FM and digital-mode items, which the review didn't, for any other item that changes the TX frequency, the filter wiring or the TX path, and read `radio_management.c` around 1536 and 1576. Add what you find, with a host test that each is refused during TX.
4. **Actions:** add `CONFIG_RTC_START`, `MENU_DEBUG_CLONEOUT` and `MENU_DEBUG_CLONEIN` to `action_ids`. Find `CatDriver_CloneInStart`'s body and say in the report what clone-in writes.
5. **Load cap:** one poll does a bounded amount of link work (a frame count or a handler-step count, your call, with the number in the report), and SET_VALUE's steps are capped while TX is on; the rest waits for the next main-loop pass. Nothing is dropped. Host test: a flood of SET_VALUEs is spread over passes and each pass stays under the cap.
6. **Report** `docs/reports/settings-fixes.md`, at most 50 lines: each item with its tests and commits, the warnings, what a device run would confirm, Next.

## Leave alone

- No device calls. No new config ids. No change to `firmware/txpolicy` or the receive-only image's TX refusal.
- `boot-review` reads the fault and flash code: keep out of the fault, flash and boot-stage files.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `node --test web/test`.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass.

## Done when

Branch `settings-fixes` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/settings-fixes` from local `master` after the `bt-link` merge, the fork's at `~/Work/pmr171-wt/settings-fixes/uhsdr` from local `pmr171` after it. Hand back at most 10 lines.

## After

The coordinator merges; the Opus xhigh read of the second control path (after `bt-link`) covers these changes too.
