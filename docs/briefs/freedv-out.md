# Brief: freedv-out (Opus high; about 90 calls)
Decided 27 Dec 2026 (@picocryptfan): "You can remove freedv as it will never be on the radio." FreeDV's stations have moved to RADE, which FreeDV 3.0 has alone; FreeDV goes in the companion app later. Rules: `CLAUDE.md`, `docs/working.md`, `docs/project-rules.md`.

Goal: no FreeDV on the radio, receive or send, and its flash and RAM back, with every other mode exactly as it was.
1. **What uses it.** Before cutting: who else links codec2 or `uhsdr/mchf-eclipse/drivers/freedv` (the datac modem, `fsk`, its FFT or tables, the tests). Anything another mode needs stays, and the report names it.
2. **The build**: `USE_FREEDV` and the `FREEDV_*`, `CODEC2_*` and `FDV_*` flags off for the PMR-171 images; `pmr171_fdv700.c`, `pmr171_fdv_cb.c` and the codebooks out; then the sources nothing links any more, in a commit of their own (history keeps them). Give flash and RAM before and after from the layout check.
3. **Numbers that others hold don't move**: `enum uk_mode`, `arena_owner`, settings ids, refusal codes, CAT and link mode values and capability bits keep their places. FreeDV's own places stay reserved, with a comment, and are never offered. Settings ids of FreeDV are never used again.
4. **A radio that was left in FreeDV**, a channel stored in it, a CAT or link request for it: a channel or a start-up comes back in plain USB (or LSB, the side it had) with nothing keyed; a request is refused the way an unknown mode is. Tests for each.
5. **The screens**: the MODE list, the MODE-hold panel, DIGI's list, the settings rows, help words and the T9 list without it. `tools/panelsim` stand-ins to match. A line in `development/hidden-settings.md`.
6. **The app**: with a radio that says it has no FreeDV, it isn't offered; with an older radio it still works.
7. **Words**: manual, README, known issues, protocol, roadmap (item: RADE in the companion app). Old release notes stay as they were.
TX: the FreeDV path leaves the TX processor and the key-up checks. No other mode's level, delay, refusal or unkey may change: show it with the host tests and a comparison of the objects that hold them. A TX review (xhigh) before the merge.
Report `docs/reports/freedv-out.md`, at most 80 lines. Draft pull request; no merge.
