# tx-review-6: review the TX changes going into 1.0-beta1-test.9 (txif-import and tx-vu)

Agent: pmr171-dev, Opus xhigh (review: the TX path and the PA; keying goes into a real antenna, there is no dummy load). Call budget 60, hard: 52 for reading and checking, 8 for the report. Read only: no code changes, no builds, no device. You may run host tests through `tools/capped.sh` (wait on the pid; a `timeout` around `capped.sh` doesn't stop its run). Never guess (a hard rule since 8 Dec 2026): a finding names file:line and the input that breaks it; what you can't settle, say is not known. Written 9 Dec 2026 by the coordinator.

## What
1. `txif-import` (merged on master: main 6789d2ba..330fd456, fork 7a9a124a..57df68e6; report `docs/reports/txif-import.md`): the TX IF from the unit's store, its refusal, this radio's I/Q path row.
2. `tx-vu` (worktree `/home/user/Work/pmr171-wt/tx-vu`, branch `tx-vu`: main 32af0985..HEAD, fork 6b2686b0..e15ba728; brief `docs/briefs/tx-vu.md`, report `docs/reports/tx-vu.md`): UHSDR's 1.8-32 MHz range out, the oscillator check, the new refusals 57 and 58, the CAT mode set fix (UHSDR's auto sideband rule).

## Look for
1. Any key-up that can now reach the PA with a value not known (a DAC level, a drive factor, a TX IF, a coupling factor, a filter or path), on any band, mode, source (VFO, CAT, link, channel, apps, tune) or model; any refusal that can be skipped; any path where the TX range's three choices (`CLAUDE.md`), TX lock, the watt limit or the SWR trip don't hold.
2. The SWR trip and forward power on 6 m, 2 m and 70 cm: where the coupling factors come from, whether a key-up there is protected; if not, whether it is refused.
3. 6 m USB on 50.125 MHz: what it keys with on this radio, and whether every value it uses comes from the unit's store.
4. The CAT mode fix: any mode or band where the new rule sends the wrong sideband or keys a mode the radio refused before.
5. The TX IF import: the valid range, a missing or corrupt store, a model or variant whose row is not known.
6. Tests: would they catch the faults they name?

## Report
`docs/reports/tx-review-6.md` on branch `tx-vu`, at most 30 lines: findings ranked (must fix before release, should fix, note), each with file:line and the breaking input. Commit and push (pull first). Hand back at most 4 lines.
