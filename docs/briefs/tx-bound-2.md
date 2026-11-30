# tx-bound-2: tie the TX check to the filter and PA it will actually use

Agent: pmr171-dev, Opus high (TX safety). Call budget 55, hard: about 12 for reading, 33 for code and tests, 5 for builds, the last 5 for the report. Written 30 Nov 2026 01:45 UTC by the coordinator. Building lane, after `tx-move-fix` (both touch the fork's TX path: start from the fork with tx-move-fix merged). Roadmap item 20. Owner's rule since 30 Nov 2026 (`CLAUDE.md`): the TX range is a setting, "regional, what's covered by the filters, and wide open", filters by default.

## Why

`tx-bound` (`docs/reports/tx-bound.md`) narrowed the bound to 10 rows tied to the TX filter bank, and added a DMR bound. Its Next: the row check alone trusts that the filter and PA switched in for a frequency are the ones the row was derived from. Nothing yet checks that, and some model and region settings change which band-pass table the stock uses.

## Read only

- `docs/reports/tx-bound.md` (all of it: 75 lines), `docs/reports/rf-switch.md` (the switch points, by section), `firmware/txpolicy/` and its tests, the fork's `drivers/pmr171/pmr171_txpolicy_glue.c` and the filter-switch code it calls (search for it).
- The stock-ram record `~/Work/pmr171-re/swd/runs/20261130T012721Z-stock-ram.txt` for the table and region bytes (tx-bound's device step 2 is already in it). Write in the report only which table and region this unit uses, never other values.

## What to do

1. Filter agreement: for every row, the low-pass and band-pass entries our switch code selects for each frequency in the row are the ones the row was derived from (tx-bound's § How the stock picks the TX filters). A host test walks each row's edges and a fine grid inside it against our switch tables. At run time, a key-up whose selected entries don't match its row is refused with its own reason. Tables stay keyed by model id and board variant (`CLAUDE.md`, other models).
2. The band-pass override: where the model, region or override flag picks another band-pass table, the check uses the table actually selected. A selection we haven't tied to the labels refuses TX in the affected rows, with a clear reason, rather than guessing.
3. PA from the row: each row names its PA (HF, or VHF/UHF), and the glue keys the PA the row names, not one picked by a separate frequency compare. A host test checks every row's PA against tx-bound's § PA.
3b. The expanders: `docs/reports/device-run-1.md` (step 2 and Facts) found TX-side expander bits set while receiving (exp 1 bits 2 and 7, exp 2 bit 3, exp 5 and 6 bit 14), so `expander_set`'s mask, which assumes the start-up level, is likely too tight for band switching. Check it against the per-band `tune` records in `~/Work/pmr171-re/swd/runs/*-tune-*.txt` (as many bands as exist when you start); fix the mask from what they show, never wider than they show, with a host test; list bands not yet read.
4. DMR: any path that keys the DMR module goes through `txp_check_dmr()`. Nothing keys it yet: add the gate where the PTT would go, with a host test, and leave keying the module itself for the DMR job. Replace `txp_dmr_bound`'s two fixed ham rows (the coordinator's narrowing, which the owner questioned on 30 Nov 2026): DMR gets every row of the hardware bound on the path the module's output takes, the same as any other mode there. That path isn't traced (tx-bound § DMR TX), so until it is, `txp_check_dmr()` refuses every frequency with the reason "DMR TX path not traced"; the DMR job fills in the rows once a device step shows the path.
5. The TX range setting (the owner, 30 Nov 2026): region lock's on and off become TX range: Regional (the region's allocations inside the bound, as region lock on does now), Filters (the bound alone, the default) and Wide open. Wide open keys anywhere inside `TXP_WIDE_LO`-`TXP_WIDE_HI` (1-520 MHz to start, the owner's choice on 30 Nov 2026; keep them build-time constants, so a test image can raise them for the range test, roadmap 30), takes the PA from the stock's ALL table (tx-bound § PA: HF below 74 MHz, VHF/UHF from 74) and the filter the switch picks, and skips items 1-2's refusals; TX lock, the SWR trip, the relay rule and every other protection stay. DMR stays refused in all three until its path is traced. The region select stays. A saved region lock "on" reads back as Regional. One new config id (the next free), the menu entry, and the setting in the protocol's settings list (`docs/protocol.md`). Host tests for each choice at the edges, and a refusal reason naming the choice.
6. From `docs/reports/tx-move-fix.md` § Next, in this order and only if calls are left after 1-5: the CW offset in the TX check (roadmap 21), a web test for the link's 2 s PING (`web/link.js`), and the review finding 6 it names.
7. Report `docs/reports/tx-bound-2.md` (at most 60 lines): what each check refuses, the reasons' text, and the commits the checks ran on in both repositories.

## Leave alone

Widening only as the owner decided on 30 Nov 2026 ("Figure it out", on the coordinator's recommendation; `STATUS.md` Decisions): 330-480 MHz as one row (adding 400-420 and 450-480) and 118-174 MHz in place of 144-148, each through items 1-3's filter and PA checks with a host test at its edges; 54-70 MHz stays out until the TX-drive job sets its power there. No other change to the row ends. No device runs.

## Checks

On the final commits of both repositories: `make -C firmware check test`; `tools/build-uhsdr.sh firmware-pmr171` and `firmware-pmr171-negtest` (one at a time; the warning counts stay 37 and 37, or the report says why); the flash guard and pin checks the build runs.

## Done when

Both branches are pushed with the checks above passing, and the report says which commits they ran on. Hand back at most 12 lines.

## After

The coordinator runs the merge check, then an Opus xhigh read of the fork diff joins the TX-drive job's review before any image with it keys the PA.
