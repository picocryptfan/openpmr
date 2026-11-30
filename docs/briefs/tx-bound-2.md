# tx-bound-2: tie the TX check to the filter and PA it will actually use

Agent: pmr171-dev, Opus high (TX safety). Call budget 40, hard: about 12 for reading, 18 for code and tests, 5 for builds, the last 5 for the report. Written 30 Nov 2026 01:45 UTC by the coordinator. Building lane, after `tx-move-fix` (both touch the fork's TX path: start from the fork with tx-move-fix merged). Roadmap item 20. Owner's rule: "TX always stays inside what the filters and PA cover; that bound is not a setting."

## Why

`tx-bound` (`docs/reports/tx-bound.md`) narrowed the bound to 10 rows tied to the TX filter bank, and added a DMR bound. Its Next: the row check alone trusts that the filter and PA switched in for a frequency are the ones the row was derived from. Nothing yet checks that, and some model and region settings change which band-pass table the stock uses.

## Read only

- `docs/reports/tx-bound.md` (all of it: 75 lines), `docs/reports/rf-switch.md` (the switch points, by section), `firmware/txpolicy/` and its tests, the fork's `drivers/pmr171/pmr171_txpolicy_glue.c` and the filter-switch code it calls (search for it).
- The stock-ram record `~/Work/pmr171-re/swd/runs/20261130T012721Z-stock-ram.txt` for the table and region bytes (tx-bound's device step 2 is already in it). Write in the report only which table and region this unit uses, never other values.

## What to do

1. Filter agreement: for every row, the low-pass and band-pass entries our switch code selects for each frequency in the row are the ones the row was derived from (tx-bound's § How the stock picks the TX filters). A host test walks each row's edges and a fine grid inside it against our switch tables. At run time, a key-up whose selected entries don't match its row is refused with its own reason. Tables stay keyed by model id and board variant (`CLAUDE.md`, other models).
2. The band-pass override: where the model, region or override flag picks another band-pass table, the check uses the table actually selected. A selection we haven't tied to the labels refuses TX in the affected rows, with a clear reason, rather than guessing.
3. PA from the row: each row names its PA (HF, or VHF/UHF), and the glue keys the PA the row names, not one picked by a separate frequency compare. A host test checks every row's PA against tx-bound's § PA.
4. DMR: any path that keys the DMR module goes through `txp_check_dmr()`. Nothing keys it yet: add the gate where the PTT would go, with a host test, and leave keying the module itself for the DMR job. Replace `txp_dmr_bound`'s two fixed ham rows (the coordinator's narrowing, which the owner questioned on 30 Nov 2026): DMR gets every row of the hardware bound on the path the module's output takes, the same as any other mode there. That path isn't traced (tx-bound § DMR TX), so until it is, `txp_check_dmr()` refuses every frequency with the reason "DMR TX path not traced"; the DMR job fills in the rows once a device step shows the path.
5. Report `docs/reports/tx-bound-2.md` (at most 60 lines): what each check refuses, the reasons' text, and the commits the checks ran on in both repositories.

## Leave alone

No widening (the owner's call is pending: `STATUS.md` Waiting item 14). No device runs. No change to the row ends.

## Checks

On the final commits of both repositories: `make -C firmware check test`; `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-negtest` (one at a time; the warning counts stay 37 and 37, or the report says why); the flash guard and pin checks the build runs.

## Done when

Both branches are pushed with the checks above passing, and the report says which commits they ran on. Hand back at most 12 lines.

## After

The coordinator runs the merge check, then an Opus xhigh read of the fork diff joins the TX-drive job's review before any image with it keys the PA.
