# scope-latch: the spectrum and waterfall freeze may be a held alert line, not a drawing fault (#121)

Branch `report-scope-latch`, docs only, no code. A static read of `master` (the #584 tree), nothing run on a radio. Companion to `scope-blank.md`, which covers a different cause of the same photo — an FFT NaN latch that fills the pane. This one is about the pane freezing with a live radio still under it.

## What the gate actually is
`UiSpectrum_Redraw()` (`ui_spectrum.c:2223`) has two real early returns — `Pmr171UiKeys_Covers() || Pmr171UiKeys_Uncovering()` (`:2225`) and `Pmr171Dec_Covers()` (`:2230`, the SSTV picture) — then the RX block at `:2232`, whose `ts.menu_mode`, `ts.mem_disp`, `sd.enabled` and `ts.SpectrumResize_flag` tests are all commented out (`//&&`). So `sd.enabled` isn't checked at this gate at all, and the two suspects named in the issue — the cover gate and `sd.enabled` — both need a key press to latch, which doesn't fit a freeze a few seconds into an untouched RX.

## The draw suppression nobody had looked at
`pmr171_data_only` (`:2226`) is set every pass to `Pmr171UiModes_Up() || Pmr171MainView_Covered() || Pmr171UiKeys_TripUp()`. When it's true the state machine keeps running — FFT, S-meter, the waterfall line advance — but `SPECTRUM_DRAWS` (`:272`, `!pmr171_data_only`) is false, so the scope and the waterfall both stop while the radio carries on. There's no early return here, so a diagnostic that only reads the early-return bits sees a healthy machine.

## The best fit: a held alert
`Pmr171UiKeys_TripUp()` (`pmr171_uikeys_glue.c:1215`) is `al.main || words_up`, and it feeds `data_only`. `al.main` is the red alert line (`firmware/uikeys/alertline.h`): a protection trip, a refused key-up, or the boot "settings/keys lost" note. Its rule has no timeout — it holds until a key is pressed after it's been up `UK_ALERT_SEEN_MS` (300 ms), or until the next key-up. That matches the unexplained parts of #121: both panes stop together, the radio stays alive (the S-meter still updates), and it "recovers" with no recorded fix because any key clears it. A line count taken without watching the screen can't tell a held display from a live one.

What it doesn't prove is an alert firing during a bare hands-off RX with no key pressed — that's the gap. So this is the strongest fit from the source, not a confirmed cause.

## Not proposing a code fix
The until-a-key latch is the intended behaviour for a real trip: "make alerts not latch" would break the trip display. Two things move it forward instead:

1. Extend the SWD diag to capture `data_only` and its inputs — pure observation, no behaviour change: `pmr171_data_only`, `Pmr171UiModes_Up`, `Pmr171MainView_Covered`, `Pmr171UiKeys_TripUp`, `al.main`, `words_up`.
2. On the radio, when it's frozen: is there a red trip / refusal / "settings lost" line where the spectrum should be? If yes, press any key and confirm it un-freezes — that's the `al.main` latch. If no, read the extended gate word, then fall back to `scope-blank.md`'s reads 1-4.
