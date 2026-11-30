# settings-review: can the link key TX, change a TX setting without control, or write what it mustn't

Agent: pmr171-dev, Opus xhigh (a review of key and TX-setting paths before an image with them is flashed). Call budget 30, hard: about 22 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 06:45 UTC by the coordinator. Read only, both repositories.

## Why

`settings-link` (`docs/reports/settings-link.md`) lets a phone or laptop on our protocol list and change every menu setting and press the radio's keys, and lets CAT 0x54 set the region. The owner wants full control from the phone or laptop; the radio must still never key TX, or change a TX setting, past the rules in `docs/reports/tx-policy.md` and the control rules in `docs/protocol.md`.

## Read

- `docs/reports/settings-link.md`, and what the merge brought in: here `git diff 8fc7b99^1 8fc7b99`, in `uhsdr/` `git diff 540c88b0^1 540c88b0`.
- Whatever code those reach: UHSDR's menu handlers (`drivers/ui/menu/`), the keys glue, the TX entry, `pmr171_txpolicy_glue.c`, `firmware/oproto/` (control and the accept prompt).
- An ELF only if you need one: `tools/build-uhsdr.sh firmware-pmr171` once in your worktree, after `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`.

## Questions, each answered yes or no with the evidence

1. **Keys:** can a key from the link start TX (PTT, tune, a long press the stock reads as a TX app, a held key) without control, or without passing the TX check? Does a dropped link release a held key at once?
2. **TX settings:** which menu items change what TX can do (TX lock, region lock, the TX range, power, the SWR trip)? Does each need control, and can any change one in a way the TX check then misses?
3. **Reads:** can listing the menu or reading a value run a handler's side effect (a save, a reset, a calibration step, a mode change)?
4. **Writes:** can anything the link reaches erase or write flash sectors 0, 14 or 15 or the serial EEPROM, or reset the config store? Is the refused list complete?
5. **0x54:** with region lock off, does a region change alter anything TX can do? Do the region numbers it maps (4 refused; Canada and US read back as 2) leave the radio in a state the menu can't show?
6. **Load:** can pushes or a flood of link messages stall the main loop?
7. **Receive-only image:** with `-DPMR171_RX_ONLY`, are link keys and settings still refused for TX?

## Report

`docs/reports/settings-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, and its evidence (file and line). End with a one-line verdict.

## Leave alone

No code changes, no device calls. `boot-fixes` is running in the fork's fault and flash code: read it if needed, don't wait on it.

## Done when

The report is pushed on branch `settings-review` (worktree `~/Work/pmr171-wt/settings-review` from local `master` `8fc7b99` or later; the fork, read only, at its `uhsdr/`). Hand back at most 8 lines.
