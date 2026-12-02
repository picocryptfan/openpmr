# keys-plan: report

Brief `docs/briefs/keys-plan.md`. Docs only, branch `keys-plan`. Code read on this branch (base f41a0ff) and the fork's `origin/pmr171` 7e56d997. No build, no device.

## 1. What the code does today (read, not seen on the radio; high unless marked)
- ◀ ▶ do nothing on the main view: codes 7 (LEFT) and 6 (RIGHT), named likely in `firmware/keys/keys_map.c`, route to our map (`uk_route`, UK_S_MAIN), where `map_main` gives UK_LR the action TUNE for press and hold. The fork's `apply` (`pmr171_uikeys_glue.c`) treats TUNE as nothing ("the knob tunes through UHSDR's own dial path"), and `uk_uhsdr_mask` passes UHSDR no keys on the main view, so its step keys never see them either. Only a link's accept or refusal prompt uses a ◀ ▶ press (`Pmr171Oproto_PanelKey`).
- ▲ ▼ hold: `keys_step` sends one long event at 1.5 s (`keys_default_timing` {20, 1500}, `long_sent`) and never repeats; `map_main` gives it TUNE100, 100 times the step: 10 kHz once at a 100 Hz step, as the owner saw.
- Scan and channels are reachable only in channel mode: AF hold enters it (`uk_route`); there ▲ ▼ ◀ ▶ and MENU go to chanui (`uk_chan_codes`): ▲ ▼ hold scans the channels, ◀ ▶ hold picks a channel to store. In VFO mode ▲ ▼ hold goes to our map (TUNE100), so the band scan (`scan_begin(false)`) has no key. This settles keys-review's open finding: in VFO mode the map wins.
- Dial lock: UHSDR's `ts.frequency_lock`, toggled by holding its STEP- and STEP+ together (`ui_driver.c`); unreachable now, since the main view passes UHSDR no keys.
- Display: NR hold calls UHSDR's `UiAction_ToggleWaterfallScopeDisplay`; where UHSDR keeps that choice was not traced (calls).

## 2. The plan
`docs/keys-plan.md`: every key with press, hold and double press, each hold with why it fits; dial lock on the knob hold; scanning on ◀ ▶ with its settings and defaults (the scan engine's: carrier resume, 2 s hang, 5 s time, S5, priority every 3 s); channels on BAND hold through a new list view built on channels-ui; ▲ ▼ repeat; split in two sentences; the five screen layouts on BW hold (the owner's addition, kept in the config store, default a third); what moves and what the web app keeps. Holds that didn't fit their key (CW keyer, CTCSS, USB audio, repeater offset) go to a mode's settings, opened from the Modes list.

## Questions for the owner
1. Dial lock on holding the knob? The knob press and MENU are one key to the radio, so the apps move to a double press and a step press comes about 0.3 s late. Recommend yes. With no answer: yes. The other way is UHSDR's own: hold ◀ and ▶ together, nothing else moves.
2. ◀ ▶: a press starts the scan (hold opens its settings), or a press tunes one step as on the stock and a hold scans? Recommend a press scans (one press, and any key stops it). With no answer: a press scans.
3. Channels on BAND hold, and AF hold becomes mute? Recommend yes (bands and channels are both places to go; mute is audio). With no answer: yes.

## Cost
Job 1 keys and scan, Opus high, about 50 calls. Job 2 channels list and screen layouts, Opus high, about 45 calls (the layouts are the riskier part: UHSDR's scope and waterfall sizes are fixed). Mockup, Sonnet, about 25 calls after ui-finish merges: scan settings, channels list, a mode's settings, the five layouts, key lines. Then one device run.

## Defaults I chose
The double press wait as MODE's; repeat as 10 steps each time; save opens on the first empty channel; quick split 1 kHz (CW, data) and 5 kHz (SSB), as keys-review.

Next: the owner answers the three questions; the coordinator briefs job 1, then job 2, then the mockup.
