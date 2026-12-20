# hf-rows-hz (job hf-rows-5): a frequency the person picks, 60 m and 30 m CW only (20 Dec 2026)

Brief `~/.local/state/openpmr/briefs/hf-rows-5.md`. Branch `hf-rows-hz` from `hf-rows` at 18735df9 (#196, stacked on it). No radio: host tests and `--dry-run` only. The brief names `docs/reports/hf-tx-plan.md`; that file is not on 18735df9 (it is in commits 265bf991 and f341aa1f elsewhere), so I read `docs/reports/hf-rows.md` and `docs/reports/tx-plan.md` instead.

## Commits
- 37bb9d05: `--hz`, the edges table, 60 m and 30 m CW only, and 11 tests.

## What it does
- `run.py tx-row hf BAND MODE ELF --hz N`: the row keys at N Hz, the clear frequency the person picked after listening. N must be above the band's lower edge and below its upper edge; else one line, `refused: --hz N: 40m rows take above 7000000 and below 7300000 Hz (the band's edges)`, and nothing is sent.
- Edges (`hfrows.EDGES`), from the firmware's Region 2 band table, `uhsdr/mchf-eclipse/drivers/ui/radio_management.c` lines 127-139 (tune to tune + size), as `bandInfo_region2` (line 203) lists them: 160 m 1.810-2.000, 80 m 3.500-4.000, 40 m 7.000-7.300, 30 m 10.100-10.150, 20 m 14.000-14.350, 17 m 18.068-18.168, 15 m 21.000-21.450, 12 m 24.890-24.990, 10 m 28.000-29.700 MHz. 60 m: only 5358500 Hz (the firmware's 60 m entry, 5.250-5.450 MHz, is not used).
- With no `--hz`, the defaults are unchanged. The brief's list matches the runner's `HZ` exactly (no difference found); a test holds both.
- The frequency used goes into the dial guard (it accepts the band's test frequencies plus the row's `--hz`), the record's `hz` column, and `word_stops`' frequency check. The stop lines name it: "(that row at N Hz)" when a stopped band refuses, "(at N Hz)" on the record line, "(step S at N Hz)" after the owner's readings.
- 60 m and 30 m: an FM row is refused with one line, `refused: 60m FM: CW rows only on 60 m and 30 m; an FM carrier row there waits on the owner's word`, before any other check.

## Defaults chosen (not in the brief)
- The edges themselves are refused (strictly inside), so a carrier is never set on an edge.
- `--hz` with the owner's readings or `--owner-stop` is ignored: those attach to the band's last record, whose `hz` was set at its key-up.

## Tests
- New, in `tools/swd/test_hfrows.py`: the edges against the C table (parsed from the file) and the defaults; a keyed 40 m row at `--hz 7012345` and its record; the dial guard and a stop line with the `--hz` used; six refusals (40 m both edges and below, 60 m off-channel, 30 m upper edge, 10 m FM upper edge), dry run and keyed; 60 m and 30 m FM refused, CW still dry-runs. On 18735df9's `hfrows.py` (put in place, then `git checkout --`): 11 failed, 59 deselected. txrows.py is unchanged.
- On the uncommitted tree that became 37bb9d05: test_hfrows.py 70 passed.

- On the committed head e5d36e6f: not run. A merge check was running (5 `tools/merge-check.sh` processes in `~/Work/pmr171-wt/check-172`, seen at 07:55 UTC) when I started `test_run.py -k tx_row`; I stopped it (its group checked empty) without a result. Counts on the head are owed.

## Not done: stopped at the call budget (29 of 35 used)
- Item 3: `tools/build-uhsdr.sh firmware-pmr171` started 07:52 UTC and was still in the guard's wait ("waiting: CPU 55% in use (at most 20 min)") at 07:59. My first stop took only the setsid wrapper: the script (its own group, pid 463374) went on waiting until about 08:00, when I stopped it too, its group and session checked empty; nothing waits on the lock. No ELF was built, so no dry runs: the one-line-per-band table is owed.
- Item 4's last part: test_hfrows.py and `test_run.py -k tx_row` on the committed head.

## Next
- Once no merge check runs: in this worktree (submodules are in place), `tools/build-uhsdr.sh firmware-pmr171`; then `run.py tx-row hf BAND MODE ELF --dry-run` for 160, 80, 40, 20, 17, 15, 12 and 10 m in CW and FM (60 m and 30 m CW only; bands outside COORD_ALONE and the unmeasured ones need `--owner-watching`, and the unmeasured ones `--gate-step`), plus 40 m CW `--hz 7012345` and `--hz 7300000`; one line per band here. Then the two pytest runs on the head, with their counts and commit.

