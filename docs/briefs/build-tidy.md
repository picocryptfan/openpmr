# build-tidy: the LTO type mismatch in the PTT path, and no objects among our sources

Agent: pmr171-dev, Opus high (a declaration the PTT handler reads). Call budget 30, hard: about 5 for reading, 10 for the changes, 8 for the builds, the last 7 for the checks and the report. Items are in priority order. Written 30 Nov 2026 12:04 UTC by the coordinator. Building lane, both repositories.

## Why

- The full image gives a 38th warning, `-Wlto-type-mismatch` on `Pmr171Vox_Holding` (`drivers/pmr171/pmr171_vox_glue.h:17`): its return type differs between the glue and its caller, and the PTT handler reads it every 10 ms. UHSDR's `bool` is an int, not C99's `_Bool` (`ft8-tx` met the same clash). `send-hold` (`docs/reports/send-hold.md`) found it; the merge checks missed it because they didn't compare warning counts (they do now: `tools/merge-check.sh`, `tools/warnings-baseline`).
- The fork's build writes `.o` and `.d` files next to this repository's sources under `firmware/` (97 of them deleted by hand today), where a stray one could be linked stale or committed.

## Read only

`docs/reports/send-hold.md` § Warnings if it has one; the fork's `drivers/pmr171/*.h` (which include `stdbool.h` or use `bool` across the boundary), the callers in `drivers/ui/ui_driver.c`; the fork's `mchf-eclipse/Makefile` where it adds `firmware/` sources; `tools/build-uhsdr.sh`.

## What to change

Worktree `~/Work/pmr171-wt/build-tidy`, branch `build-tidy` here from local `master` (`6f8f946` or later), the fork at its `uhsdr/` on branch `build-tidy` from local `pmr171` (`ab611ebb` or later) (the coordinator makes both and sets the commit identity).

1. **The mismatch:** one declaration both sides see, with the type UHSDR's callers use, for `Pmr171Vox_Holding` and any other function or variable crossing between our glue and UHSDR whose type differs (search every build log for `-Wlto-type-mismatch` and `-Wbuiltin-declaration-mismatch`). No behaviour change; say in the report what each caller read before and after.
2. **Objects:** the fork's build puts the objects of `firmware/` sources under its own build directory. After each build, `find firmware -path firmware/third_party -prune -o -path firmware/build -prune -o -type f \( -name '*.o' -o -name '*.d' \) -print` is empty; say how the build makes sure.
3. **Baseline:** set `tools/warnings-baseline` to the counts the builds now give, and name in the report each warning that went.
4. **Report** `docs/reports/build-tidy.md`, at most 30 lines: each item with its commits, the warnings before and after, Next.

## Leave alone

- No device calls. No behaviour change in the PTT handler, VOX, the TX check or the send.
- `aprs-rx` runs meanwhile in the fork's decoder glue, menu and protocol glue, and may add `firmware/` sources to the fork's Makefile: keep your Makefile change small, so the coordinator's merge is easy.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -I tools/panelsim/check.py`.
- `tools/build-uhsdr.sh both`, then `firmware-pmr171`, `firmware-pmr171-boot`, `firmware-pmr171-rx`, `firmware-pmr171-negtest`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null` (others build too). The layout, EEPROM and pin checks pass.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin build-tidy` the first time). Report committed and pushed inside a command you run anyway.

## Done when

Branch `build-tidy` is pushed in both repositories with the checks passing. Hand back at most 6 lines.
