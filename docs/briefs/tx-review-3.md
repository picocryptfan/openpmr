# tx-review-3: the DAC values, the power limit and the TX state before the first key-up on our build

Agent: pmr171-dev, Opus xhigh (the PA, the owner's radio, a key-up into a real antenna: there is no dummy load). Call budget 50, hard: 42 for the review, 8 for the report. Review only: no code changes; fixes go to a fix job. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 8 Dec 2026 19:47 UTC by the coordinator.

## Why

master has the TX path (tx-path, tx-drive, tx-split, tx-fix; reviewed in `docs/reports/tx-review-2.md`), refusing every key-up. integ-13 adds tx-power and tx-cal (the stock's DAC formula and its inputs from the serial EEPROM), tx-cal-2 (the check struct `pmr171_txcal_check`) and power-limit (the watt limit, PTT_STATE 47, store ids 672-674, TX_STATE 0x34). A device read showed our band index 5 where the stock's is 3 at 14.2 MHz; `tx-cal-3` is fixing that beside you, so `PMR171_DAC_HF` stays 0 here. Once it's 1, the coordinator keys 14.200 MHz at the lowest power into the owner's antenna through an ATU. Reports: `docs/reports/tx-power.md`, `tx-cal.md`, `tx-cal-import.md`, `tx-cal-2.md`, `power-limit.md`.

## Read

Worktree `/home/user/Work/pmr171-wt/integ-13`, branch `integ-13` (main 0c932961, fork 0922fb0d), read only. The change: `git diff b91d53fe HEAD -- firmware tools web` and `git -C uhsdr diff ef91c982 HEAD`. Read by search and ranges, never whole long files.

## Review hardest

1. The DAC values: every path to DHR8R1/DHR8R2 while keyed; the cap at 250 holds on every path; with any input not read, not valid, or out of range, nothing keys (refused with its reason), never a default value. With `PMR171_DAC_HF` 1 and `PMR171_VU_CONFIRM` 0, only HF can key.
2. The EEPROM import: reads only, never a write to the serial EEPROM or sectors 0, 14, 15; a bad or short read refuses TX.
3. The watt limit: trips while keyed and unkeys fully (DACs 0 first) as the SWR trip does; its off setting only skips the watt check, every other protection holds; the store ids don't collide (672-674); PTT_STATE 47 and TX_STATE 0x34 match `docs/protocol.md` and the web app.
4. Every end of TX still unkeys fully with the new code in (tx-review-2's list), and nothing new keys or drives a TX pin before every check passes.
5. TX Lock's default and the TX range's default unchanged.

## Report

`docs/reports/tx-review-3.md`, at most 40 lines: findings ranked by harm, each with file:line, the failure in concrete steps and the fix; a verdict (key-up at the lowest power safe once tx-cal-3's index is in, fix first, or redesign). Commit it on `integ-13` and push. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. No device, no `openocd`, no builds. Hand back at most 4 lines. The coordinator may then send you tx-cal-3's diff to check as well: keep your notes short so that fits.
