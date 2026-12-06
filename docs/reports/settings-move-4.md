# settings-move-4

Branch `settings-move-4` in both repositories. Running record; final at the end of the job.

- Receive part 2 (fork 47b1e18a, here fdddc023): SSB edges (656-657), CW edges (658-659), band pull (505), keep out-of-band frequency (UHSDR's flags2 bit, key ST_KEY_NONE + 3: no store id of its own), RX filter model (434; 0-7 and 8 for "not set", the store's 0xFF; a TX row, as the link's tx_ids had it). Setters as UHSDR's cases: the edges call Pmr171Afx_SetEdges for the mode's filter; the rest set the value or flag alone. Menu items and handler cases removed for all seven; none kept (no other caller). tx_ids keeps CONFIG_PMR171_RFPATH_MODEL (test_menuwalk pins it; now dead, for the review).
- Next: firmware-pmr171 build and layout check on this commit, panelsim, throwaway fail-before runs.
