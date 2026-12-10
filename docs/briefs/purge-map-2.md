# purge-map-2: every piece of UHSDR code the PMR-171 build still links and doesn't use, and the jobs to remove it

Agent: pmr171-dev, Opus xhigh (design: the plan for the rest of the purge). Call budget 60, hard: 40 for reading and measuring, 12 for writing, 8 for checks and the report. Static only, plus `arm-none-eabi-nm` and `objdump` on existing ELFs. Never guess (a hard rule since 8 Dec 2026): every item with its evidence (symbol and size from the ELF, file:line, its callers). Written 10 Dec 2026 by the coordinator.

## Why
The owner, 10 Dec 2026: "Remember we said remove all uhsdr code we aren't using." `docs/legacy-purge-plan.md` jobs 1-7 are done; job 8 (the settings store shell, E1) was left unplanned. tx-current (branch `tx-current`, `docs/reports/tx-current.md` § "The PA BIAS is 0 message") found UHSDR's PA bias setting still loads and drives nothing, and its message is compiled out. The purge serves bank 1's free space (floor 65,536 B) and keeps old paths from confusing TX work.

## Start
Worktree `/home/user/Work/pmr171-wt/purge-map-2`, branch `purge-map-2` (main), fork at `uhsdr/` (0829f4cd, read only). The ELF the radio runs: `/home/user/Work/pmr171-open-source/build/flash/store-16-9de6ba87.elf`. Read `docs/legacy-purge-plan.md` whole (75 lines), `tools/legacy-symbols.txt`, `tools/check-legacy-symbols.sh`, and the purge jobs' reports by search (`docs/reports/legacy-*.md`, `menu-out*.md`).

## What to do
1. **The map, again**: every UHSDR function, table, setting and file still linked into the PMR-171 image, with its size (`nm -S`, largest first), whether anything on the PMR-171 reaches it (callers traced to a key, a screen, the link, CAT, a timer, start-up), and a verdict: keep (in use, say by what), replace (ours does the job), remove (nothing reaches it). Include UHSDR settings that load but drive nothing (the PA bias first), menu ids no row shows, RX-only leftovers (T3), and E1's state now.
2. **The jobs**: purge jobs 9 onward, each one build with host tests first, ordered by what is safest and largest; each with its files, symbols for the guard list, risk, the tests that prove nothing used went with it, and bytes saved. Anything near TX, the PA temperature protection or the calibration read gets an xhigh review in its job.
3. **Update the plan**: `docs/legacy-purge-plan.md` gains § 4 (the new map's items not already in § 1, and jobs 9 onward), at most 40 new lines.

## Leave alone
Code, `uhsdr/` (read only), `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`. No device, no build (existing ELFs only). Scratch under `$CLAUDE_JOB_DIR/tmp/pm2-*`.

## Report
`docs/reports/purge-map-2.md`, at most 25 lines: totals (bytes keep, replace, remove), the jobs in order with sizes, what's left. Commit and push branch `purge-map-2`. Hand back at most 4 lines.
