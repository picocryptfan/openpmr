# dial-fix

Brief `docs/briefs/dial-fix.md`. Branch `dial-fix` in both repositories, based on merge 21 (main ce36c819, fork 0920cabd).

1. **TX and RF choices by `ts.band`**: none reachable on the PMR-171 picks a TX or RF value from a stale `ts.band`. Filters: `RadioManagement_SetHWFiltersForFrequency(freq)` (`radio_management.c` ~1795), by frequency. TX range: `Pmr171TxPolicy_KeyUp(tune_new, ...)` (`:1445`), `Pmr171TxPolicy_Check(df.tune_new, ...)` (`:1275`), `Pmr171TxSwitch_KeyUpRefused(tune_new)` (`:1506`); SWR trip `Pmr171TxProtect_KeyUp()` (`:1450`), no band input. Power: the key-up sets it by `RadioManagement_GetBand(tune_new)` (`:1648`); HF power by `RadioManagement_GetTXDialFrequency()` (`:510`), general coverage by the TX frequency (`:537`). Latent: the VHF/UHF branch takes `ts.pwr_adj[..][band->band_mode]` (`:595`) from the band passed, and power set while keyed passes `ts.band` (`pmr171_oproto_glue.c:425`, `pmr171_cat_glue.c:589`, `:592`, `radio_management.c:374`); VHF/UHF key-up is refused on the PMR-171 today (`:518`-`:519`), so it is not reachable; other models would reach it. Split TX takes the other VFO's dial in `ts.band`'s memory (`:1178`); the checks above then hold on that frequency. No code change for item 1.
2. **The quarter**: (pending)
3. **STATE_SET and the band**: (pending)
4. **BAND key by the link**: (pending)

Next: item 2 commit, then item 3.
