# freedv-mockup report (stopped at the call budget, unfinished)

Items 1-4 are in `docs/screen-mockup.html`, but the FreeDV screen does not draw yet. Not checked by the owner; do not merge as is.

1. Modes list: "FreeDV" after FM (MODES, MPOP, HOMEOF, FDEF, mk 0x3FF); FT8 and JS8 are now mode 8 and 9 in `setMode` calls. Written, not drawn.
2. `vFdv`, `FDVK` keys (UD scrolls the heard list only), view buttons "FreeDV", "FreeDV no sync", "FreeDV sending", VT/VN/crumb. Written. Draws with a TypeError: `width()` (line ~319) has no entry for the mode FreeDV in its filter table (`FILT`-style table keyed by mode). Not fixed.
3. `MFDV` settings (Submode, Squelch, Squelch level -2 to 10 dB, Text sent "Q9YOU", Clip). Text sent offers only "Q9YOU"; the "from the phone or laptop" note is not shown anywhere yet.
4. FT8 key bar: `BAR.ft8` = knob pick, A/B slot, ◀▶ sort, MENU hold: apps; `BAR.js8` as before.

Finding (needs the coordinator): commit 9369de8 on master deleted from `docs/screen-mockup.html` the whole block from `vApps` to `BAR` (vApps, vSet, vLinks, vSwr, vBoot, vSleep, vLinked, vApp, drawPop, BAR): master's page throws "vBoot is not defined" and renders blank. I restored that block from 9369de8~1 in this branch (with the new BAR entries). The FT8, JS8 and text scenes now draw with no error; the FreeDV ones fail as above.

Checks run: `node --check` on the script part (passes); a copy of `tools/mockup-shot.js` in the job folder (scenes fdv, fdv no sync, fdv sending, ft8, js8, text, main, modes, MFDV panel), reading Runtime exceptions. Text widths not measured yet (the width probe is in the copy; it ran no scene past the error).

Next: add FreeDV to the filter table `width()` reads (look at line ~319, `FDEF`'s sibling), rerun `$CLAUDE_JOB_DIR/tmp/fdm-shot.js OUT` (needs the mode numbers 5/8/9), look at fdm_fdv, fdm_fdvtx, fdm_ft8, fdm_pop PNGs, measure the strip ("VFO A FreeDV 700D SYNC" + clock) and "SNR 6 dB  BER 0.02  700D" against 320 px. `tools/mockup-shot.js` scenes still use mode 7 and 8 for FT8 and JS8: they must become 8 and 9. Code job: nothing yet.
