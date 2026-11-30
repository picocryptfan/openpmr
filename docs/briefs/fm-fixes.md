# fm-fixes: broadcast FM and Bluetooth MUSIC never share the audio route, the FM hold has an owner

Agent: pmr171-dev, Opus high (expander lines beside TX-side ones, on the radio). Call budget 35, hard: about 6 for reading, 16 for code and tests, 6 for builds, the last 7 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 08:45 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/fm-review.md` found nothing blocking a flash, and four items: F1 (fix before release) and notes N1-N3. Read its § Findings first (about 10 lines).

## Read only

- `docs/reports/fm-review.md`, `docs/reports/broadcast-fm.md` § Items 3, `docs/reports/bt-fw.md` (the MUSIC route).
- `firmware/fmchip/`, `firmware/expander/`, `firmware/btmod/` (`btmod.c` near 16 and 109-111); the fork's `pmr171_fm_glue.c` and `pmr171_bt_glue.c`, open by function.

## What to do

1. **F1, one audio route at a time.** Exp 0 bit 14 is switched by both FM and MUSIC. Opening either one closes the other first, and the open waits until that close has put its lines back (the FM close can take passes while it retries). The second's close then restores the receiver's route, not a level saved while the first was open. Say in the report what a user sees (the other app closes, with a notice). Host tests: FM over MUSIC, MUSIC over FM, each closed in both orders, and a close during the other's pending close; each ends with exp 0 at the receiver's levels.
2. **N1, the hold has an owner.** While FM holds exp 5 bits 9 and 13, `expander_set` from any other caller can't move them (refused and counted), so the close always finds its own bits and the hold always releases. Host test: another writer tries during the hold.
3. **N2, power-off retried.** A failed 02h = 0 write in `fmchip_stop` is retried on the next ticks, within the 20-failure rule, and the chip is marked off only once it is written. Host test with a failing bus.
4. **N3, doc:** `docs/reports/store-grow.md` line 11: the fault path starts the IWDG and the next boot stretches it to about 32 s (fm-review N3); a page transfer is estimated well inside it, not measured.
5. **Report** `docs/reports/fm-fixes.md`, at most 40 lines: each item with its tests and commits, the warnings, what a device run would confirm (FM, then MUSIC, then FM: audio from the right source each time, and the receiver's audio after each close), Next.

## Leave alone

- No device calls, no config ids, no change to the TX check or to what refuses TX while FM is open.
- `settings-fork` runs meanwhile in the fork's settings, menu and lights files: keep out of them.
- fm-review N4 (FM moves two TX-side lines in the receive-only image, TX refused) stays as it is.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; the web tests (`web/test`).
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time: the script holds a machine-wide lock, so never start a second build while one of yours runs. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass.

## Done when

Branch `fm-fixes` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/fm-fixes` from local `master` (the brief's commit or later), the fork's at `~/Work/pmr171-wt/fm-fixes/uhsdr` from local `pmr171` (`14f82dea` or later). Hand back at most 10 lines.
