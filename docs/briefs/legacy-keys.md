# legacy-keys: one key map, through uikeys (purge job 2)

Agent: pmr171-dev, Opus high. Call budget 45, hard: 6 for reading, 20 for the change and its tests, 19 for the checks and the report (the full test run takes over 15 min and panelsim over 10: wait for them inside the budget; never hand back with a run going). Written 7 Dec 2026 16:31 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop.

The owner, 7 Dec 2026: "we really need to purge or rewrite every piece of the old firmware so it doesnt keep coming up and giving us problems". The plan is `docs/legacy-purge-plan.md` (on `legacy-audit`, merged into this base): read § 3 job 2 and the map rows K1, K3, K5 in § 1, by grep. The guard from job 1 is in this base (`tools/legacy-symbols.txt`): every old symbol you remove goes on its list.

Worktree `/home/user/Work/pmr171-wt/legacy-keys`, branch `legacy-keys` in both repositories: `tx-enable` with `legacy-guard` merged (main 197dfc4b, fork c7bbc856).

1. Every key code and hold goes through `firmware/uikeys/` (`map_main` and the screen maps); UHSDR's `key_sets`, its click state machine and the `UiAction_*` our rows don't call leave the PMR-171 build. Keep what `tx-enable` just made of the holds (`pmr171_uikeys_glue.c`): TX holds go through the TX policy, never around it.
2. The owner tests every button tomorrow from `docs/button-test-2026-12-07.md`: keep each key's action as that sheet expects it, and list any key whose action changes. Its line 83: MENU and the knob press share code 10, so `[UK_MENU]` is unreachable. Find from the stock's key scan (`docs/hardware-reference.md`, `docs/stock-firmware.md`) whether the two can be told apart; if they can, give MENU its own action, and if not, say why.
3. `test_uikeys` gains a check that every key and hold of `map_main` lands in our map and none falls through to old code; panelsim key scenes.

A `tx-enable-2` job is changing `pmr171_eepromcal_glue.c` and `firmware/uimodes/` now: stay out of those.

Checks: `make -C firmware check test` in full; `tools/build-uhsdr.sh firmware-pmr171` (the build lock: others build), no new warnings (41 is the base: one -Wenum-compare in `pmr171_menu_glue.c` is fixed on `pmr171` already), flash guard, layout, the legacy check; `tools/panelsim/check.py` all scenes. ELF to `/home/user/Work/pmr171-open-source/build/flash/legacy-keys-<fork hash>.elf`, checked to exist. No `openocd`, no radio, no USB serial port. Leave `STATUS.md`, `README.md`, `CHANGELOG.md`, `tools/swd/` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/lk-*`; every run through `tools/capped.sh`.

Report `docs/reports/legacy-keys.md`, at most 20 lines: what left the build with its size, every key whose action changed, MENU against the knob, the tests and whether each failed before, the checks with counts, bank 1 before and after, the ELF, what to check on the radio, Next. Hand back at most 4 lines.
