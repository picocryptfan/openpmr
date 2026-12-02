# freedv-screen report (stopped at the call budget: code written, not yet built or run in panelsim)

Branch `freedv-screen` in both repositories, pushed. Main: 8fe24a7 (host), f77d4c7 (panelsim). Fork: 6eff3da5.

1. Modes list (8fe24a7, fork 6eff3da5): `UK_MD_FDV` after FM, so MODE steps LSB, USB, CW, AM, FM, FreeDV, RTTY, PSK31, FT8, JS8. The mask (id 553, uint16) has room: bit 5, all-on 0x3FF. Bits for RTTY to JS8 move up one, so a mask stored by an older image reads shifted (no migration; the store's layout is unchanged). ▶ on its row opens `UK_P_M_FDV`. `Pmr171ModeKey_Set/Now` map it to DEMOD_DIGI + DigitalMode_FreeDV (returns 0 in an image without USE_FREEDV). Presets left as they were (FreeDV not in the digital preset).
2. FreeDV screen (fork 6eff3da5, `pmr171_uimodes_glue.c` draw_fdv): home `UM_H_FDV`; strip VFO, "FreeDV", submode amber, SYNC (mockup GRN) / "no sync" dim / TX red, clock; big frequency, S label, spectrum band; status "SNR n dB  BER 0.nn  700D" (faint with no sync), "TX  700D  mic" when sending; heard list 5 rows (time, callsign, SNR, newest on top, ▲▼ scrolls, "▲ n back" at the status line's right, not at y 109 as the mockup, which overlaps the status line); latest message wrapped in two lines at 192-224. Key bar: the text screen's, already "knob tune  ▲▼ scroll  MENU hold: apps". The heard list parses the text channel (`um_fdv_put`, CR/LF ends a message; first callsign-like word; the same callsign again on top updates its line). UHSDR's own FreeDv_DisplayUpdate is skipped while the screen is up.
   Values: sync, SNR (smoothed), BER (total since TX), sending (ts.txrx_mode) from `Pmr171Fdv_Get` in freedv_uhsdr.c. Not given by UHSDR: a per-sender SNR (the list takes the modem's SNR when the message ends), the sender's callsign (parsed from the free text), the time (the main view's clock; no RTC: whatever ClockText gives).
3. Settings (`MFDV`): Submode 1600/700D -> FreeDV_SetMode (700E: not in the fork's codec2, FREEDV_MODE up to 700D); Squelch on/off and Squelch level -2 to 10 dB -> freedv_conf.squelch_snr_thresh (level kept while off). No setting behind: Text sent (UHSDR sends its fixed FREEDV_TX_MESSAGE), Clip (no clip in this codec2). Both drawn with the star.
4. JS8 loose ends: not done.

Tests on 8fe24a7: test_uikeys 9110 checks, test_uimodes 133 checks (new test_fdv: callsign parse, heard list order and update, cap, long message, keys, bar), 0 failed. Before the fix, test_uikeys' list asserted 9 modes; changed to the new list (spec change).
Not run: panelsim check.py (my run sat on the merge-check lock until the budget ran out; I waited on the wrong pid, the merge check's check.py), the full `make check test`, both ARM builds. So no free-byte figures, no scene PNGs checked, and the fork code has not compiled yet.

Next:
1. `flock` on the merge-check lock, then `python3 -I tools/panelsim/check.py`: fix compile errors (likely spots: `text()`'s arguments, `freedv_modes_num`/`FreeDV_*` declarations in freedv_uhsdr.c's PMR171 block, panelsim needing stubs for FreeDV_SetMode or digital_mode FreeDV), then check fdv, fdvns, fdvtx against the mockup's PNGs and the 10-row modes scene.
2. `tools/build-uhsdr.sh firmware-pmr171-rx` and `firmware-pmr171`, layout lines; `make -s -C firmware check test`.
3. Item 4 (JS8 scene on a clipped row; a list redraw over a glue message).
