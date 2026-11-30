# tx-move-fix: no filter relay switched under power, and every PTT source ended by the backstop and the take-back

Agent: pmr171-dev, Opus high. Call budget 45, hard: about 8 for the relay rule, 6 for the CAT PTT drop, 6 for the idle close, 6 for the notes, the last 19 for the builds, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 00:34 UTC by the coordinator. Owner's rules: each TX key-up needs the owner there and their OK; TX stays inside what the filters and PA cover, and that bound is not a setting (`CLAUDE.md`). Roadmap 21, 51, 75.

## Why

`oproto-fix-review` (`docs/reports/oproto-fix-review.md`) found a link key-up with the owner there safe, but three things to fix before a release, and one of them reaches every TX: a frequency move in TX that stays inside the bound (the encoder, a spectrum click, either CAT) still switches the filter relays under power. A key-up held by a CAT program also outlives the backstop and the take-back, and with HUPCL off a closed port is never seen.

## Read only

- `docs/reports/oproto-fix-review.md` (all), `docs/reports/oproto-fix.md`, `docs/reports/rf-switch.md` (the filter paths and their edges), `docs/reports/tx-fixes.md` (the unkey order).
- `firmware/opctl/`, `firmware/txpolicy/`, `firmware/rtsrule/`.
- Fork, branch `pmr171`: `RadioManagement_ChangeFrequency` and the backstop, `take_back`, `RadioManagement_HandlePttOnOff`, `CatDriver_CatPttActive`, the rfpath code that picks a filter, the link's session close; open by function.

## What to change

Worktree `~/Work/pmr171-wt/tx-move-fix`, branch `tx-move-fix` here, the fork at its `uhsdr/` on branch `tx-move-fix` from `origin/pmr171` (the coordinator makes both and sets the commit identity). Fork changes under `PMR171_BOARD`.

1. Finding 2, the relay rule: in TX, a move that would make rfpath pick a different filter (or band relay, or PA path) is refused: the frequency stays, TX goes on, and the dial goes back to where it was; a move inside the same filter goes on as now. Say which paths move the frequency in TX and that each meets the rule. If a pure function can say "same filter or not" from the tables, put it in `firmware/` with a test across every filter edge in the model's table.
2. Finding 1: the backstop and the take-back also end a key-up held by a CAT program (one `CatDriver_DropPtt()`, or what the code calls it), so no PTT source outlives them; a CAT program's next PTT on keys again only through the TX check.
3. Finding 3: a link session with no frame for 5 s closes, as a DTR drop does, so a CAT program opened next gets its replies.
4. The notes: after a refusal the dial shows where TX really is (`docs/protocol.md` §6.7 holds for the dial too); a take-back starts the 10 s refusal window; the CW offset goes into the TX check (roadmap 21); `opctl`'s test gets the 499/500 ms and 999/1000 ms keep-alive edges if they're missing.
5. `docs/reports/oproto-fix.md`'s device step 2 is replaced by the review's step 3 (region lock on, two 1 kHz steps inside a band's top edge), so no device step switches relays under power.

## Tests

`make -C firmware test` with the new cases: the filter-edge function if it exists, `opctl`'s new cases, and the CW offset in `txpolicy`'s check through its caller (`txpolicy` itself is left alone unless the offset belongs there: say why). Items 1-3 in the fork: say for each what a device run would show.

## Leave alone

No device, no `openocd`, no flashing. The bound itself and its table rows. `firmware/chanstore` and the channel glue (another job has them). The protocol's frame and message layouts. The stock CAT's wire formats. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`, no stock disassembly or byte dumps, no values from this unit.

## Checks

- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `node --test web/test/`; `tools/pinmap/check.py` after the builds (keep the build folder until it has run); `~/Work/.venv/bin/python -I tools/panelsim/check.py`.
- `tools/build-uhsdr.sh both` unchanged (5 and 38 warnings). `firmware-pmr171` passes the layout, EEPROM and full pin checks with no more warnings than at the merge base, each new one seen and named in the report. `firmware-pmr171-negtest` fails its pin check on all 5 cases. `firmware-pmr171-boot` passes with 4. Start builds only through `tools/build-uhsdr.sh`; if one gives up (exit 3), run it once more, then report it. Waiting for a build: one call that returns when it ends; past 10 minutes, hand back with the run's pid and log.
- Never commit build files (`.d`, `.Td`, `.o`, anything a build writes); if a build deletes a tracked file, say so and leave it.
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin tx-move-fix` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/tx-move-fix.md` at your first commit and keep it current (items done with their commits, the warnings, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/tx-move-fix.md` (at most 50 lines): commits in both repositories, each finding with its fix and its test, the paths that move the frequency in TX, the flash and RAM the image grew by, the device steps in order, Next.

## After

The coordinator merges `tx-move-fix` (fork first); then the link key-up is put to the owner with the review's steps 1-4.
