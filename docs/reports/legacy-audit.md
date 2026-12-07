# legacy-audit: report (7 Dec 2026)

- Plan: `docs/legacy-purge-plan.md` (commit 31575aa0, 75 lines). Read only: no code changed, no build, no tests run.
- Map: 34 parts. Keep 14, replace 13, remove 7. From `nm -S -l` on the dsp-fix worktree's last `firmware-pmr171` ELF (fork aa94a1d9 per its report) and source reads at fork 04e75e15. LTO inlining makes the byte figures approximate.
- Guard: a link check (`tools/check-legacy-symbols.sh` with a symbol list, plus a negative-test image), run by `build-uhsdr.sh` beside the layout check. It checks the shipped image, whatever route old code comes back by.
- First three jobs: `legacy-guard` (the check, then delete the meter stubs, touch, Si570, HMC1023 and the unused display defines, about 7 KB); `legacy-keys` (one key map through `uikeys`, about 3-5 KB); `legacy-startup` (start-up checks, PA bias and the EEPROM type from a table keyed by model id, about 1-2 KB).
- Not traced, a guess or open: which UHSDR encoder the knob feeds; whether `ValidateFrequencyForTX` defers to the TX policy; the temperature path under `PMR171_BOARD`; the two 40 KB `codes0`/`codes1` tables (a guess: FreeDV's LDPC).
- Next: the coordinator picks job 1's brief from the plan's §3.
