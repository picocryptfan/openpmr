# modes-set: report

Brief `docs/briefs/modes-set.md`. Main be09670, fork 5639d76b, branch `modes-set` in both.

## Brief and code
- The brief says ◀ goes back to the list "as on CW"; in the code ◀ in the CW keyer panel steps the value (test_uikeys checks it for every panel). I followed the code: in each mode panel the knob, ◀ and ▶ change the value, MENU closes, BAND closes (BAND is the CW panel's key too, so MODE still does its own job). No ◀-back test, so no key changed outside the Modes list.

## Panels (▶ on the Modes row; LSB and USB share one)
- LSB and USB: AGC (rxpanel, as the RF panel's row), Compressor (UHSDR "TX Audio Compress"), Mic gain ("Mic Input Gain").
- AM: AGC, Mic gain.
- FM: Squelch (rxpanel), Deviation 2.5/5 kHz ("FM Deviation"), TX tone ("FM Sub Tone Gen"), RX tone ("FM Sub Tone Det"), Mic gain.
- CW: the keyer, as before.
- RTTY, PSK31, FT8, JS8: one line, "none of its own yet" (UHSDR's menu has no item for RTTY baud or shift, or PSK speed).
- Left out: filter width (the BW key's job, no single setting), repeater offset and DCS (the RX-hold panel's rows are stored only), TX power and audio level (the PA and USB audio panels are stored only).
- UHSDR rows (new source `UK_SRC_MENU`) step the menu item through its own handler, one encoder step at a time, as the web app's Settings do; the radio shows the menu's own text. No change while transmitting (both are TX items).

## Items
1. Panels: main 6957868 (uikeys: `UK_P_M_*`, `uk_mode_panel`, sources `UK_SRC_MENU`, `UK_SRC_NOTE`; panelsim stubs), fork 3e9a0d9a (menu glue `Pmr171Menu_ModeGet/Set/Text`, uikeys glue load, set and draw).
2. SET and web app: the settings stay in UHSDR's menu, so SET and Settings keep them. Web app 50f446d: buttons in Settings (Mic gain, Compressor, FM) search it, as the keyer's button does. AGC and squelch have no web group of their own (they are rxpanel's).
3. Host tests: test_uikeys opens every mode panel by ▶ on its Modes row (`want` table, `open_panel`) and checks knob, ◀ and MENU in each; the old "▶ on another row moves it" check became "▶ on each row opens its panel", as the brief asks.
4. Mockup 30247ed: ▶ on any Modes row opens that mode's panel, the same rows.

## Checks, on 30247ed
- test_uikeys 9015 checks, 0 failed; test_uiapps 25497, 0 failed; test_uimodes 109, 0 failed (on 6957868's code); web settings.test.js 5 pass.
- Fork glue not built: no ARM build allowed, and the host has no board headers for a syntax check. The next ARM build checks it.

## Device run should check
1. MODE twice, turn to each mode, ▶: its panel; MENU closes; BAND closes.
2. LSB: compressor and mic gain change and show UHSDR's words; SET's UHSDR menu and the web app show the same values.
3. FM: deviation and both tones change; the tone shows in Hz.
4. Mic gain stays still while transmitting (needs the owner there for a key-up).

## Next
- ARM build of the fork branch; the device steps above.
- The coordinator's call: ◀ back to the Modes list from a mode panel, if the owner wants it (it changes ◀ in the CW panel too).
