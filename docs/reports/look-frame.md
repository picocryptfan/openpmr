# The app's new frame, tuning tape, looks and mode pages (29 Dec 2026)

Four jobs. Branch `look-frame`, draft #516, `master` taken in at `0b32a1251` (41 commits, no conflicts). No radio was used. The layout check has the new layout's rules and passes. Left: the unused rules in the style sheet (see Next), then the transmit reader and the merge check.

## Done
| What | Commit |
|---|---|
| Dark or Light and four colours; strip on top, band, bar below; the tuning tape in place of the knob's ring | `5088351be` to `33ebb21f5` |
| FT8, JS8 and CW as drawn, the strip that grows, Compact, pictures on the keys, the control note opened from the strip on top | `c5756a351` to `65c2e3d7e` |
| The layout check's new rules | `7652045a7`, `4215c01ad` |
| A phone's FT8 and JS8: the mode's own waterfall under the tabs in place of the wide one, then the list. The distance takes only its own width, so no made-up message is cut | `c18e53298` |
| 1024x600: Radio was broken there on this branch (an older grid won, the bar ended at 448 of 600); mended. The band is as tall on every page up to 1024 px wide. Enable TX and Log QSO stay at the foot of FT8's send side | `c18e53298` |
| Inside Dashboard (below) | `c18e53298`, `a29b5d6e6` |
| GPS altitude and speed, a satellite's speed and the repeater list's "Within" follow `data-units`. A number typed in Within stays the same distance when the unit changes | `cf1676474` |
| FT8 by keyboard only, FT8's tools in one row inside Dashboard, and typing there (below) | `08c356d3d` |

## The layout check: what stands in place of the old rules
| Old | New |
|---|---|
| The strip and the scope are one box | Strip on top, band, page and bar in that order, none over another; the transmit key at the band's right end and in one place on every page |
| The scope is at least half the box, on every page | The same on Radio, with the tape between spectrum and waterfall and the waterfall at least 64 px. FT8, JS8, CW, Text and Pictures: their own waterfall in view without scrolling, Enable TX and JS8's Send too |
| A page keeps no strip and starts under the bar | A page keeps the band and starts under it; the menu lies between band and bar |
| A phone's sheet ends above the strip | It starts under the band and ends inside the screen; the transmit key stays uncovered |
| Every group's tab can be clicked | The same where tabs are drawn. Otherwise the bar, the menu or another page's tabs must have that page |
| A message's number is a key of 44 px | The number and its words count as one key, as both pick the message |

New: made-up stations in FT8's and JS8's lists (`tools/layout-feed.js`); a phone's FT8 and JS8; 1024x600; 1280x568 as Dashboard holds the page; contrast on the drawn page at 1280x800 in all eight looks (4.5 to 1, or 3 to 1 for large words). Disabled keys and words inside a canvas aren't measured there.

Three broken copies of the page (grey words too dark, the wide scope back on a phone, a red transmit key inside Dashboard) were each named.

## Inside Dashboard
- The room is 1280x568. FT8 and JS8 need no scrolling. Radio's page under the scope, Settings and other long pages still scroll in their own box.
- Keys are 52 px high and 8 px apart, but in the front panel's pads. Lines of a list keep 44 px.
- A text field goes to the upper half when touched. While you type on Radio, the page takes the scope's room.
- Dashboard's colours reach the band and the bar too. Orange is lines, words and edges, and its waterfall is the grey one.
- The transmit key stands 8 px apart and turns to ink, not red, while sending. It still says "Stop" then and still stops: there is no other Stop key of ours in the frame. The Stop of the tuner, the scan, WSPR and satellites is on their own pages, as before.
- "You have control" is a key in the bar below and opens the note. The supply voltage and the clock aren't shown there.
- `data-units`: distances on FT8, JS8, APRS and the repeater list, and APRS heights. GPS, satellites and "Within" too. APRS speeds still say knots and km/h.
- FT8's tools are one row: the count is cut to "6 stations", and the waterfall is 82 px high, not 88. Five messages show whole, not three; eight with Compact, not five.
- While a text field had the focus, FT8, CW and Text were squeezed from 403 to 62 px, FT8 also after a tap on a message. They keep their height now.
- `framed.js` refuses to run inside a frame, so there is no test page around ours: the layout check and the picture script set on the page's root what Dashboard sets.

## FT8 by keyboard only (tried in a browser with the demo radio)
The first two faults could send, and were on the page before this job:
- Enter on a line, or new lines while you were on one, drew the list again and lost the focus to the page. The next Space then keyed PTT. The focus now goes back to the same line, or to the list when that line is gone. JS8's list of stations has the same mend.
- A held Enter on Now sent five times in the trial. It sends once now, and so does Enable TX. **JS8's Send, CQ and Heartbeat were not tried and have no such guard.**
- A list is one stop of Tab; the arrows, Home and End go through its lines. The arrows no longer tune the dial there. 19 stops on the page, 51 before, in the order list, tools, waterfall, station, messages, Enable TX.
- Messages: the arrows light one, Tab goes on to its Now. The other Now keys are reached by lighting their message. Waterfall: left and right move RX by 10 Hz, with Shift by 100. The mark of the focus is inside the line or key, so nothing cuts it off, and shows on the picked line too. No stop was covered at 1280x800, 1280x568, 1024x600 and 820x1180.

## For the transmit reader
No lock or hold rule was changed. In `08c356d3d` the seven send keys of FT8 ignore a repeated Enter or Space, and a list keeps the focus (`lists.js`: `keep`, `rove`, `once`). What moved:
- Hold to transmit: at the band's right end on every page, above the bar on a phone. Inside Dashboard only its colours differ.
- Now 1 to 6: at the right end of each message's key. The rest of the key picks Next, as the round button did, and sends nothing. The six texts can't be typed in until Edit is pressed; Now and Enable TX send what they show.
- Enable TX and Log QSO: same handlers, under the ticks. They stay in sight at the foot of the send side, and messages 5 and 6 scroll behind them on a low screen. Inside Dashboard they are beside the ticks, and hidden while "Calls, grids and TX offset" is open.
- JS8's Send is beside the message; CQ and Heartbeat come first in the row of keys and still send at once, as the line under them says. Inside Dashboard the send box is above the traffic.
- A tap on a line fills in the call, the messages and the offsets, as before.
- Give control back is one tap further away: "You have control" opens it.
- Other new code near sending: `app.js` moves the "You have control" key to the bar inside Dashboard, and `nav.js` scrolls a touched text field there. Neither sends.

## Where other controls went
- Page tabs are gone from FT8, JS8, CW, Text and Pictures off a phone: the bar has those pages, WSPR is in Menu, Spots, Satellites and Front panel are Radio's tabs.
- NR, NB, VFO and step: not on FT8 and JS8, and up to 1024 px wide only as Radio's keys. The band's - and + are hidden there on a screen lying down; the dial's digits still turn. Split still shows while it is on.
- FT8's and JS8's band, decoder and clock are under the list; My call, DX call and TX offset are in "Calls, grids and TX offset".

## Tests
- All web tests in three groups on `08c356d3d`: 276, 290 and 481 passed, 0 failed.
- The layout check at every size on `08c356d3d`: pass in 360 cases of 20 views. New there: the list keeps the focus after a pick, and five messages show inside Dashboard.
- New: `units.test.js`, `list-keys.test.js`, `held-page.test.js`. Changed: `held-note.test.js` (the note has a key inside Dashboard now) and `text-dash.test.js` (loads `lists.js`, as the page does).
- Pictures: `look-mock/v6/` (`dash-ft8`, `dash-ft8-edit`, `dash-js8`, `dash-radio`, `dash-orange`, `phone-ft8`, `phone-js8`, `small-ft8`, `small-radio`, and the 1280x800 ones), made-up stations.

## Not checked
- Dashboard itself, its keyboard on the screen, and a window lower than 568 px. The app's own window, a real tablet or phone, a radio that decodes, the pages while transmitting.
- JS8 by keyboard only. Drawing while hidden: the waterfalls draw in animation frames and the tape's timer stops when the page is hidden, read in the code and not measured.

## Next
1. The unused rules: 73 whole rules, 18 for names that occur nowhere and 198 declarations never win on any element (searched over 20 pages, 8 sizes, the looks, sending, open sheets). They are not out yet, for two reasons:
   - Old and new must look the same first. One run found 12 differences under load at 1366x768, 1280x800 and 900x600, and none alone at 1366x768. It is not known which they are. The new run tries each three times and names it.
   - `menu.test.js` line 79 and one other test ("the page: the screen's parts in the strip") ask for the text of two of those rules. Those tests need the coordinator's yes to change, or the two rules stay.
2. JS8's send keys and a held Enter, then JS8 by keyboard.
3. The transmit reader, then the merge check. After that `ft8-marks`.
