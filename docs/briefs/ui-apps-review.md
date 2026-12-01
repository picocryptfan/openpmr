# ui-apps-review: are the TX rows and the link's accept key safe to flash

Agent: pmr171-dev, Opus xhigh (a review of TX settings and a remote-control accept path, before image M goes to the radio). Call budget 14, hard: about 10 for reading, the last 4 for the report. Written 1 Dec 2026 20:45 UTC by the coordinator. Review only, in the worktree `~/Work/pmr171-wt/ui-apps` (branch `ui-apps` in both repositories, its own job finished): commit only your report there and push. No builds, no device calls.

## Why

`ui-apps` (`docs/reports/ui-apps.md`) added the SET screen's TX lock and TX range rows and a new way for a panel key to answer a link's accept prompt (`Pmr171Oproto_PanelKey`), which passes each press as 2000 ms old so the link code's hold check always passes on a short press. The owner's rules (`CLAUDE.md`): TX lock off by default, each user's choice; TX range three choices (regional, filters, wide open), filters the default, the SWR trip and every other protection held in all three.

## Read only

The report. The main diff `git diff 1d2a095..dbfed0d -- firmware/uiapps` and the fork diff `git -C uhsdr diff ed82f250..48fcf76e`. Then by search only: `Pmr171TxPolicy_Set*` and what they bound, `tx_disable` and every reader, the oproto link code's accept prompt (`Pmr171Oproto_Key`, its hold check, its timeout), config ids 549-552 and `EEPROM_FIRST_UNUSED` against the store's capacity (`NB_OF_VAR`).

## What to judge

1. TX lock: the row writes only `tx_disable`, saved and restored, default off; nothing else keys or unkeys.
2. TX range and region: values bounded (a stored value out of range falls back to filters), the protections and the SWR trip untouched in all three, the change reaches the policy the TX path reads.
3. The accept key: why the link code had a hold check (an accidental or remote-caused accept?), whether faking the age defeats it, whether a press can answer a prompt that isn't showing or one the link itself raised by its own traffic. Fix needed or not, with the line.
4. The new ids: inside the store, defaults sane, no id reused.
5. VSWR: the sweep calls nothing that transmits.
6. Verdict: safe to flash as it is, or the fixes needed first, each with its file and line.

## Report

`docs/reports/ui-apps-review.md`, at most 25 lines: each item with its evidence, the verdict. Commit it to `ui-apps` and push. Hand back at most 5 lines.
