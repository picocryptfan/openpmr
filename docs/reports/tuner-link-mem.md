# tuner-link-mem: the tuner memory over the link (17 Dec 2026)

Brief: `~/.local/state/openpmr/briefs/tuner-link-mem.md` (tuner-gap J3). Branch `tuner-link-mem`, stacked on `tuner-memory-build` (#83).

## Done
1. Firmware, 18db75f9.
   - Core (`firmware/tuner`): `tun_mem_row()` (a slot as the link lists it: stored and carried-over flags, band, side, inductor and capacitor bits, Hz, SWR) and `tun_mem_clear_why()` (the clear with its reason: keyed first, then a tune running or starting, then no tuner; it calls `tun_mem_clear`).
   - Codec (`firmware/oproto`): TUNER_MEM 0xA7 (both ways: an empty ask, the radio's list of 24 slots, 11 bytes each) and TUNER_MEM_CLEAR 0xAF (client, needs control; u8 slot or 0xFF all).
   - Glue: `Pmr171Tuner_ClearWhy()` holds the clear; `Pmr171Tuner_ClearMemory()` (the radio's "Clear tuner memory" row) now calls it, so the row and the link share one path. `Pmr171Tuner_MemEntry()` (no callers before) fills the link's slot from `tun_mem_row()`. The oproto glue answers both with TUNER_MEM, or a refused clear with ERROR 7 and the reason as detail (1 TX, 2 a tune, 3 no tuner).
2. Web app, df6e4730: `web/tuner-mem-ui.js`, a "Tuner memory" section in the radio's settings view (#35's tuner panel is not on master: checked with `git grep -i tuner origin/master -- web/`), shown with the tuner cap. It lists the saved matches and offers clear one and clear all, each asking for a confirm, and shows the radio's reason for a refusal. `web/oproto.js` gains the two ids, layouts and the clear in its control list.
3. `docs/protocol.md`: rows for 0xA7 and 0xAF, and a line under Versioning (this commit).

## Tests (on df6e4730; this report's commit changes docs only)
- `test_tuner`: 1027 checks, 0 failed; new `test_mem_link`: list after saves, the carried-over row, clear one, clear all, refused while keyed and while a tune starts or runs, no tuner.
- `test_oproto`: 0 failed; new `t_tuner_mem`: the bytes, round trip, short, bad flags, bad band, 25 slots, clear all, 23, 24, long, sides and control.
- `node --test web/test/`: 309 tests, 309 passed; new `web/test/tuner-mem-ui.test.js` (7 tests).
- Before the change, the new host tests and the web test don't build or load: the functions, ids and file they call did not exist.
- Not run: the full host suite (the merge-check queue runs it), pytest, cargo.

## Defaults chosen
- Ids 0xA7 and 0xAF: the free ones next to TUNER_STATE (0xA3 is held for the sealed link).
- Frequency as u32 Hz, not kHz: `tun_mem_hz()` gives Hz, and 4 m (70 MHz) does not fit a u16 kHz. The app shows kHz.
- The list also carries the SWR each match was saved at (u16 x100), as each slot's last field, since a slot's row can't gain fields later.
- The list always holds all 24 slots, as SAT_LIST does.
- Refusals use ERROR 7 (busy) with a detail, not a new code.
- The side shows as its index: what each index means on the board is in the layout table, not checked here.

## Not changed
- Python client (`pmr171/pmr171/oproto.py`) and `firmware/oproto/vectors.json`: no vectors added. The Python client ignores the two types, as the protocol allows. Adding them (and vectors) is a follow-up.
- Rust app (`app/`): it keeps no protocol id table (no SAT or KEY ids in `app/`), so nothing to match.
- The radio row's message is unchanged (done or busy); it could show the reason later.

## Build
- `tools/build-uhsdr.sh firmware-pmr171`: owed. A merge check held the build machine at hand-back (11:1x UTC), so it was not started (no build left waiting on the lock). The glue changes are not compiled yet.

## Docs made out of date
- None found. `docs/reports/tuner-memory.md` "The app and the radio" said the id and frame were for this job; they are set now.

## Next
- Draft PR #115, base `tuner-memory-build`; retarget to master after #83 merges. Next step: run `tools/build-uhsdr.sh firmware-pmr171` in this worktree once no merge check runs.
