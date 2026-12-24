# Key plan: each hold fits its key, scanning on ◀ ▶, channels on the radio

Written 2 Dec 2026 (keys-plan) from the owner's answers of 2 Dec 2026 and `docs/reports/keys-review.md`. A plan for the owner to decide on: nothing here is built yet. What the code does today is in `docs/reports/keys-plan.md`.

The rule: no key has its second use printed on it, so each hold should make sense for the key's own label. Where nothing fits, the hold does nothing ("none"). A "double press" is two quick presses; a key that has one waits about a third of a second after a single press, to see whether a second comes. TX holds (marked "sends") stay deliberate holds, as now.

## Decisions (the owner, 2 Dec 2026): these replace the table below where they differ
"Besides what I said or explicitly agreed to let's not change any more of the long button presses now."
- ▲ ▼ hold: keeps stepping while held, 10 steps each repeat.
- ◀ ▶: press tunes one step down or up (as the stock); hold scans down or up (the band in VFO mode, the channels in channel mode). While scanning, a ◀ ▶ press skips that way; any other key, a knob turn or PTT stops it and does only that. Scan settings: SET rows and the web app, no key.
- BAND hold: channel mode, until job 2's channels list. AF hold: mute. The CW keyer panel BAND hold opened moves to the Modes list: on CW, ▶ opens it (also SET and the web app).
- Knob and MENU unchanged: press next step, hold the apps; no double press on that code.
- Everything else as today: BW, SPLIT, RF, R/X, NR (display), DSP, PA, TUNE, `.`, the digits, Power, A/B.

## Decisions (the owner, 21 Dec 2026): menus and MENU
- Menus by the knob: turning moves between rows; a press enters the row and turning then changes its value; another press goes back to moving between rows; a hold goes back one page, page by page, to the main screen.
- MENU: a press opens the menu (the Apps grid) on the main screen; a hold opens a list of what every key does, press and hold. Over a mode's own screen (FT8, JS8, WSPR, text, FreeDV) the hold stays the Apps grid, as that screen's key line says: there a press is the screen's own key.
- Channel mode keeps its own key line up, one for each step: the channel, saving, the name, the programmer and a scan. A/B goes back to the VFO from every one.
- DSP hold: noise reduction and the notches off; held again, back on as they were.
- The PA key's panel also holds the SWR trip, the TX timer, the PA temp limit and the tuner's settings (on or off, auto tune at SWR, the SWR a tune accepts): the same settings as in Settings, one stored value each.

## Not now
Dial lock on the knob hold, the apps on the knob's double press, scan settings on ◀ ▶ hold, BW hold's screen layouts and spectrum settings on its double press, SPLIT press on/off, quick split and the split panel on the double press, the attenuator on RF hold, the RIT or XIT offset panel and its title, auto notch on NR hold, notch in DSP hold, the per-mode settings beyond CW.

## Every key, main screen
| Key | Press | Hold (why it fits) | Double press |
|---|---|---|---|
| Knob turn | tune one step (channel mode: next channel) | - | - |
| Knob press | next tuning step | dial lock on or off (you hold what you lock) | the apps (was the hold) |
| MENU | the Apps grid (21 Dec 2026) | what every key does (21 Dec 2026) | - |
| ▲ ▼ | 10 steps up or down | keeps stepping while held (the same arrow, faster) | - |
| ◀ ▶ | scan down (◀) or up (▶) | scan settings (the scan keys' own settings) | - |
| 0-9 | type a frequency in kHz (channel mode: a channel number) | 1-4: auto-call, sends; 5-9 and 0: none | - |
| MODE | the Modes list; MODE again closes it (settled, 2 Dec 2026) | the settings page of the mode in use (settled, 2 Dec 2026) | - |
| BAND | band list | your channels list (bands and channels are both places to go) | - |
| BW | next filter | next screen layout, see below (how much of the band you see) | spectrum settings (span, level, range, speed; was the hold) |
| A/B | swap A and B (channel mode: back to the VFO) | copy A to B | - |
| SPLIT | split on or off | quick split (split, set up in one go) | the split panel (was the press) |
| AF | audio panel | mute on or off (audio) | - |
| RF | RF panel | attenuator 0, 10, 20 dB (the RF input) | - |
| R/X | RIT, XIT, off | RIT or XIT offset (as the stock; today's panel is wrongly titled "Repeater offset") | - |
| NR | NR, NB, both, off | auto notch on or off (another noise remover) | - |
| DSP | DSP panel | all noise processing off: NR, NB, notch (as now, plus notch); held again, back on (21 Dec 2026) | - |
| PA | power panel | H or L range | - |
| TUNE | tuner on or off | tune carrier, sends | - |
| `.` | DMR settings | nothing: no carrier, never sends (the owner, 21 Dec 2026; TUNE gives a carrier) | - |
| Power | next meter | off after 3 s | - |

Hand mic: its keys repeat panel keys, so the same table holds: A is BAND, B MODE, C AF, D RF, `*` TUNE, `#` NR, P1 BW, P2 MENU, P3 ◀, P4 ▶, UP and DWN ▲ ▼. P3 and P4 scan from the mic; PTT stops a scan. (The mic's names are likely, read from the stock, not yet tapped on the radio.)

## Settings of each mode, behind MODE
Four holds lose a settings panel that didn't fit their key (CW keyer on BAND, CTCSS on SPLIT, USB audio on RF, repeater offset on R/X). They go behind MODE, where they fit: hold MODE for the settings of the mode in use, or press MODE, turn to a mode and press ▶ to open its settings: CW (keyer speed, keyer, pitch, break-in), FM (CTCSS tone, tone squelch, repeater shift and offset), SSB and AM (mic gain, compression, VOX), the data modes (USB audio format and levels). Each is also in SET and the web app.

## Screen layout (BW hold)
Each hold steps to the next layout of the area below the frequency: spectrum a third (waterfall the rest), spectrum 2/5, spectrum half, waterfall only, spectrum only, and round again. The choice is a setting kept in the config store, so it survives a restart; default a third, close to today's 60 of 176 px. It is also a row in the spectrum settings and in the web app.

## Dial lock (knob hold)
Locks the knob and the four arrows only; every other key works. The key line says "Locked: hold the knob". Holding the knob again unlocks. The cost: the knob press and MENU reach the radio as one key, so the apps move from its hold to its double press, and a press for the next tuning step comes about a third of a second late. Today a lock exists in UHSDR (hold its two step keys together) but no key reaches it.

## Scanning (◀ ▶)
- ◀ scans down, ▶ up. In VFO mode it scans the range set below; in channel mode, your channels list (channels marked skip are left out). The frequency's label turns yellow while scanning.
- While scanning: ◀ or ▶ skips the signal and goes that way. Any other key, a turn of the knob or PTT stops it on the frequency it was on; the key that stops a scan does only that.
- Settings (◀ or ▶ hold, also SET and the web app), with defaults:
  - Range: the band (default), between two channels you pick, or the channels list.
  - On a signal: wait until it drops, then 2 s more, then go on (default); or stay 5 s then go on; or stop for good.
  - Signal level that stops it: S5 (FM uses the squelch instead).
  - Wait after a signal drops: 2 s. Time on a signal: 5 s.
  - Priority channel: off by default. When set, the scan checks it every 3 s for a short moment (0.15 s) and stops there if it is busy.

## Channels on the radio (BAND hold)
- BAND hold opens the channels list: one line a channel (number, name, frequency, mode, markers for tone, split and skip), about 16 lines on screen. It opens on the channel in use, or in VFO mode on the first empty one.
- Save: on an empty line, press (knob or MENU). It stores the frequency, mode, filter, split, tones and power, then opens the name entry (skip it with MENU).
- Pick: on a used line, press to go to it. The radio is then in channel mode: the knob and ▲ ▼ step through your channels, the channel number shows where the band memory is shown now, the name on the line below. A/B goes back to the VFO you left; so does picking a band.
- Rename, delete and the rest: ▶ on a line opens that channel's menu (save here over it, rename, tones, DCS, repeater offset, power, skip, delete; save over and delete ask once more).
- Close: BAND hold again or ◀. Built on what channels-ui made: channel mode, the name entry, the channel menu and the store. New: the list itself and saving the filter (the stock record's filter byte isn't read yet; a recall takes the mode's filter today).

## Split, in two sentences
Split means the radio listens on VFO A and sends on VFO B. A rare station often listens a little above where it sends, so the crowd calling it doesn't cover it; split lets you hear it and call where it listens.
SPLIT press turns it on or off. SPLIT hold is quick split: copies A to B, moves B up 1 kHz in CW and data or 5 kHz in SSB, and turns split on (both offsets in SET).

## What moves, and why
- ▲ ▼ hold: one jump of 100 steps becomes stepping while held (your answer).
- ◀ ▶: nothing today; now scan, as you asked.
- Knob or MENU hold: apps become dial lock; apps move to the double press.
- BAND hold: CW keyer becomes channels; the keyer goes behind MODE.
- BW hold: spectrum settings become the layout step (your answer); spectrum settings move to the double press.
- SPLIT: press turns split on or off, hold quick split, double press the split panel; CTCSS goes behind MODE.
- AF hold: channel mode becomes mute; channels are on BAND hold, channel mode is left with A/B.
- RF hold: USB audio becomes the attenuator; USB audio goes behind MODE.
- R/X hold: the panel titled "Repeater offset" becomes the RIT or XIT offset; repeater offset goes behind MODE (FM).
- NR hold: display choice moves to BW; NR hold becomes auto notch.
- Unchanged: MODE, A/B, PA, TUNE, `.`, the digits, Power, the knob's turn and press.
- The web app keeps everything it has (every panel, the Memories view with CSV and CHIRP files) and gains the scan settings and the screen layout, so the radio stays fully controllable from a phone or laptop.

## Cost
- Job 1, keys and scan (Opus high, about 50 calls): the key driver gains a repeat while held; the map changes above; dial lock; ◀ ▶ scan in both modes and the scan settings (new config ids; the stop level, id 491, exists); range between two channels in the scan engine; mute, attenuator, notch, quick split, the RIT offset panel; per-mode settings behind MODE. Host tests for each.
- Job 2, channels list and layout (Opus high, about 45 calls): the list view, save, pick, the menu with save-over and delete, A/B back, a channel number typed in channel mode, the filter byte; the five layouts and their config id (UHSDR's own scope and waterfall sizes are fixed, so this is the riskier part); the web app's rows for both jobs.
- Mockup (Sonnet, about 25 calls, after ui-finish merges): views for the scan settings, the channels list, a mode's settings opened from the Modes list, the five layouts, the key line for each key, and the "Locked" line.
- Then one device run: each key's press, hold and double press, a scan stopping on a local repeater, a channel saved and back after power-off.
