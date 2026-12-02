# mockup-chan: the channels list, scanning and mute in the screen mockup

Branch `mockup-chan` from main e2d851c. Only `docs/screen-mockup.html` and this report. No firmware, build or device. Check: the page's script parses (`node --check`); a headless Chromium load ran every state below with no page error (screenshots kept out of the repository).

## Items (commit: "mockup-chan: channels list, channel mode, scanning, mute and scan settings", then a one-line fix to the SET help wrap, in the report's commit)
1. The channels list: BAND hold on the main, text, FT8 and JS8 screens. Full black screen, "CHANNELS" and the legend, 14 lines from y 18 (number, name, MHz to 10 Hz, mode, T S K markers in yellow, the selected line white on black, kept mid-screen), the bottom line at y 222. Opens on the channel in use, or the first empty line. Knob, ▲ ▼ (hold repeats) move; MENU or knob press goes to a used line, or on an empty one opens the name entry (knob or ▲ ▼ letter, ◀ ▶ cursor, ◀ hold clear, ▶ hold keep, MENU saves); ▶ on a used line opens the menu on Save over (TX tone, RX tone, DCS, offset, power, skip, name, clear; Save over and Clear ask once more); ◀ or BAND hold closes from any depth; A/B goes to the VFO; other keys do nothing. Ten sample channels in `CHD`.
2. Channel mode: the strip's first label reads CH003 (green) where "VFO A" was; the name and SPL/TON/SKP markers sit on the line below the frequency. Knob, ▲ ▼ and ◀ ▶ press step through used channels; A/B returns to the VFO (frequency, mode, filter restored); A/B held does nothing.
3. Scanning: ◀ ▶ hold starts it (the band in VFO mode, the channels in channel mode or by SET's range); the yellow "SCAN band up" line (or "SCAN NAME ..." in channel mode, label yellow), a key line "◀▶ skip  any key stop"; ◀ ▶ skip that way, any other key, knob turn or a TX stops it ("Scan stopped: key" shown); channels marked skip are left out; the SET on-a-signal, wait and time rows drive the pause. ◀ ▶ press on the main screen is now one tuning step (it was "jump to next signal").
4. Mute: AF hold toggles it (AF's old VFO or memory hold is gone). The firmware (`pmr171_uikeys_glue.c`) draws only the message "Muted: hold AF" and nothing on unmute, so the mockup shows that message for 3 s in red under the frequency and no standing mark.
5. SET: Scan range, from, to, On a signal, Wait after a signal, Time on a signal, Scan stop S-level, Priority channel (off), names, ranges and help as `firmware/uiapps`. SET now shows 10 rows at a time and scrolls (the firmware shows 12; 12 overlapped the help box here). The help wraps at 37 characters (it was 46 and ran off the 320 px edge).
Also: MODE list ▶ on CW opens the CW keyer panel (keys-1b), since BAND hold no longer does.

## Could not match the firmware
- Firmware fact: `chanui_text` cuts its line at 40 characters, so the list's hint "MENU go to it  RIGHT its menu  LEFT close" (41) would show "LEFT clos", and the confirm line "Save VFO over CH001? MENU yes, other key no" (43) loses " no". The mockup shows the whole text, fitted to the width. Fix in the firmware: shorten both texts or raise `CHANUI_LINE`.
- Channel mode MENU (the channel menu on the text line) is not drawn; the knob press stays "next step".
- The priority channel, the stop S-level and the FM squelch are not simulated; the scan is a simple sweep (3 kHz per 100 ms) or one channel per 0.7 s, pausing on the mockup's signals or the two sample channels marked busy.
- Offset step, power names, DCS and tone lists in the menu are my own choices (the firmware's exact lists were not read); the list font is a monospace stand-in for the proportional P171_FONT_13.
- ◀ ▶ press in channel mode: `chanui_key` sends it to the store prompt, the brief says one step; I followed the brief.
- Page text elsewhere (the intro and docs/screen-plan.md) may still name the old BAND hold (CW keyer), AF hold (memory) and ◀ ▶ (jump).

## Next
1. Coordinator: decide the 40-character cut; check the channel-mode ◀ ▶ press on the device.
