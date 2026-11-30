# vox-fixes: VOX stays off after a TOT or a trip, a usable default threshold, the receive-only test

Agent: pmr171-dev, Opus high (a path that keys TX with no hand on the radio). Call budget 32, hard: about 6 for reading, 14 for code and tests, 6 for builds, the last 6 for docs and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 09:53 UTC by the coordinator. Building lane, both repositories.

## Why

`docs/reports/image-review.md` (on branch `image-review`, `git show origin/image-review:docs/reports/image-review.md`) found two fix-before-release items in `settings-tx`'s VOX and one gap: after a TOT or a protection trip, VOX re-keys as soon as the level drops for one 10 ms tick and comes back (`firmware/vox/vox.c:76`), with a fresh full TOT, so the TOT never stops a stuck audio source; the default threshold 50 (about -6 dBFS peak) is likely above a PC's usual digital-mode level; and no host test builds the VOX glue with `-DPMR171_RX_ONLY`.

## Read only

- The image-review report (items 1, 2 and 6), `docs/reports/settings-tx.md`.
- `firmware/vox/`, its tests; the fork's `drivers/pmr171/pmr171_vox_glue.[ch]`, the VOX ids in `ui_configuration.c`; how `firmware/test` builds the other glue tests (the txp and chan glue tests).

## What to do

1. **Lockout:** after a TOT, a protection trip or a refused key-up, VOX stays locked until the operator turns VOX off and on again (from the panel or the link), however the audio comes and goes. The radio's screen shows it's locked if UHSDR has a place for it (a status line or the menu value); say where. Host tests: a stuck source keyed into the TOT stays off with gaps of 10 ms, 1 s and 10 s in its audio; a trip and a refused key-up do the same; off and on again keys normally.
2. **Default threshold 10** (about -20 dBFS peak) instead of 50, id 507's default only; no other id or default changes. `docs/stock-firmware.md`'s VOX line updated.
3. **Receive-only test:** a host test that builds the VOX glue with `-DPMR171_RX_ONLY` and shows a VOX request is refused and never keys, as the other glue tests do.
4. **Report** `docs/reports/vox-fixes.md`, at most 30 lines: each item with its tests and commits, the warnings, what a device run would confirm (with the owner at the radio and their OK: the threshold against their PC program's level; the lockout after a TOT), Next.

## Leave alone

No device calls. `firmware/txpolicy`, the protection paths, the TX check's order. The band-pull rule. `ft8-rx` runs meanwhile in the fork's audio interrupt, linker script, main loop, `firmware/arena`, `firmware/ft8`, `firmware/oproto` and the web app: keep out of them; if you must touch `ui_configuration.[ch]`, change only id 507's line.

## Checks

- `make -C firmware check test`, the new tests included; `make -C firmware hamlib`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` passes.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time: the script holds a machine-wide lock, so never start a second build while one of yours runs. The warning counts stay 37, or the report names each new one; the layout, EEPROM and pin checks pass. Give each run a `timeout` that covers waiting for the lock as well as the run (900 s or more), so it isn't cut off while another job builds.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin vox-fixes` the first time).
- Running record: write `docs/reports/vox-fixes.md` at your first commit and keep it current, with a Next line holding the exact next step. Commit it docs-only and push it in the same command as each commit.

## Done when

All checks pass on the final commits. Branch `vox-fixes` is pushed in both repositories: worktree `~/Work/pmr171-wt/vox-fixes` from local `master` (`7a6dfca` or later), the fork's at `~/Work/pmr171-wt/vox-fixes/uhsdr` from local `pmr171` (`942c56dc` or later). Hand back at most 8 lines.

## After

The coordinator merges `vox-fixes` (fork first), then reads its diff against the review's items before an image with VOX is flashed.
