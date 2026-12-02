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
1. Panels: main COMMIT1 (uikeys), fork FORK1 (menu glue `Pmr171Menu_ModeGet/Set/Text`, uikeys glue). panelsim stubs in main.
2. SET and web app: the settings stay in UHSDR's menu (SET and Settings). Web app group: NEXT.
3. Host tests: test_uikeys opens every mode panel from its Modes row (`want` table, open_panel), and checks knob, ◀ and MENU in each.
4. Mockup: NEXT.

## Checks
- Fork glue not built: no ARM build allowed, and a host syntax check needs the board's headers. The next ARM build checks it.

## Next
- Web app group, mockup, then the report's final counts.
