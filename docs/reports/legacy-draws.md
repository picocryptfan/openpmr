# legacy-draws: purge job 4 (D2, D7, A3, A5)

Fork branch `legacy-draws` from fbcfbe0b, main from f0e7d73a. Running record; final numbers below once the checks run.

- D2 (fork 527d7104): the old main-screen draws are compiled out under `PMR171_BOARD` (text line, left boxes, encoder boxes, F-button bar, split marks, memory, band, filter, mode, step, TCXO); `UiDriver_EncoderDisplay` still hands its values to `Pmr171MainView_Encoder`, and filter, mode and step still refresh the main view.
- Plan vs code: `firmware/rxpanel/` is the receive-control table, not a spectrum renderer, so D7's "replace: rxpanel" can't take the scope's own drawing (`UiSpectrum_DrawLine`, `ScopeStandard_UpdateVerticalDataLine`, which draw the PMR-171's scope); those stay, Next.

Next: D7 (filter bar, kHz bar off the main view, CW snap box), A3, A5, then the guard list and the checks chain.
