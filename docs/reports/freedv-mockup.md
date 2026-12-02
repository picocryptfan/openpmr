# freedv-mockup report (done; not merged into master)

Branch `freedv-mockup`, pushed. Only `docs/screen-mockup.html`, `tools/mockup-shot.js` and this report changed.

1. Merge of master (8d1f9ce) into the branch: one conflict, the `BAR` line; kept mine (with `fdv`, new `ft8`) once. `grep -c 'function vBoot\|function alertLine'` = 2, no markers left. Master's `alertLine` and `KM[S.view]||{}` fixes kept.
2. `width()`: it reads `FL[mode()]`; `FL` had no FreeDV entry. Added `FreeDV:[1800,2400,2700,3000]` (same as USB; FDEF 2 gives 2700). `vFdv` now draws with no error.
3. `tools/mockup-shot.js`: FT8 and JS8 scenes use modes 8 and 9; new scenes `mockup_fdv`, `mockup_fdvns`, `mockup_fdvtx`, `mockup_fdvset` (the FreeDV settings panel).
4. Render `timeout 200 node tools/mockup-shot.js $CLAUDE_JOB_DIR/tmp/fdm-shot`: rc 0, 24 scenes, all ok, none FAIL. Looked at fdv and ft8 PNGs: both draw as specified; the FT8 key bar fits (ends at the right edge, "apps" last).
5. Widths at 14 px (page canvas, Plex Mono): strip "VFO A FreeDV 700D SYNC" = 42+7+50.4+7+33.6+7+33.6 = 180.6 px from x 4, the clock "04:49" 42 px, so the parts may reach 267 px: fits with 82 px to spare ("no sync" instead of SYNC: 209.8 px, fits). Status line "SNR 6 dB  BER 0.02  700D" 201.6 px plus 4: 205.6 of 320, fits. "TX  700D  mic" 109 px.
6. Text sent: its single choice now reads "from phone or laptop" (callsign itself not shown there; the panel row has room for only about 20 characters beside the label). Left open by the spec: this wording, and FreeDV's filter widths (copied from USB).

Note: `mockup_modes` scene still has mk 0x1FB (older mask); not changed.

Next (code job): the radio needs a FreeDV mode (700D/700E/1600 modem via the phone or laptop or on board), the FreeDV screen with SYNC/no sync, SNR and BER, a heard list from the text channel, the TX status line, FreeDV's settings (submode, squelch, level, clip), and the key bar "knob tune  ▲▼ scroll  MENU hold: apps". No press or hold changes elsewhere.

Coordinator, after the hand-back: the no-sync and sending scenes drew as the sync one (the page reset `S.fdv` and other keys after the scene had set them); the reset now keeps a scene's keys, the FreeDV scenes tune 14.236 MHz and `mockup_modes` uses mask 0x3FB. Rendered: 24 scenes ok; no sync shows "no sync" and a dim status line, sending shows TX in red.
