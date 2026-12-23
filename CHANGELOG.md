# Changelog

## Not released yet

- The power meter reads forward watts from a curve measured on one PMR-171: within -5 to +6 % of an outside meter from 1 W up, on nine bands. Not yet checked on a second radio. Power meter scale is now a trim on that curve, default 100 %. A scale set in test.11 isn't kept, so it can't multiply the curve and stop TX early. The CAT status power bar follows the new watts. Built and tested on a computer, not yet tried on the radio. <!-- TX -->
### Transmit and protection

- In CW, what you key while the radio goes to transmit is no longer lost. That takes about 0.16 seconds, so a single dit never went out from a straight key, and some elements went missing at the start of each transmission with a straight key or paddles. Now the whole transmission goes out that much later than your hand, every element whole, with your spacing. The CW delay counts from your last element, so you get receive between words as before, once the last element has gone out. When the tuner has to move a relay first, the transmission can be up to about 1.2 seconds late. If it can't start in about 1.4 seconds, or you change band or VFO in that time, it is dropped and the screen says so. A short tap of a straight key no longer leaves the radio transmitting with no carrier: CW transmit with nothing to send ends by itself. A second receiver plays your keying 0.16 seconds late. Tested on a computer, not yet on the radio.
- A press that stops TUNE, a tune or the SWR sweep keys nothing until you let go, even when the PTT's contact bounces, the mic's and the front panel's PTT key alike. PTT from an FT-817 program or over RTS stops a send as CAT's own does. PTT from a program or the app over TUNE, a tune or the sweep stops it, and the program is on the air once it has ended; if that key-up is refused, the program's PTT is dropped, so it can't hold TX on after your own next over. In RTTY and PSK, TX ends as soon as nothing holds it: no PTT, no key down, no text left to send. Before, PSK could stay on the air after PTT, a short tap on a paddle could leave TX on in both modes, and the next press could key nothing. Text keyed by paddle in RTTY and PSK goes out whole, with pauses of up to a word gap and a half in one over, and what you key in PSK's closing tone is sent next. The first keyer button's text after power-on is no longer cut. An app or a program that sets the frequency, the mode, the band or split while TUNE, a tune or the SWR sweep runs is refused. The radio's knob, the app's knob and the satellite page are held only while a carrier is up: between two key-ups of a tune or the sweep they can still move the dial. In RTTY and PSK, pulling out a USB keyboard whose F1 holds TX ends TX, as F2 does. When PTT stops an FT8, FT4 or JS8 send, the app says so. After a stopped CW text, your next over is sent whole.
- PTT stops what the radio sends by itself. Press the mic's PTT or the front panel's PTT key while it sends FT8, FT4, JS8, Olivia, APRS, SSTV, typed CW, RTTY or PSK text, the CW beacon, A-CALL or a KEYER clip, or waits between two frames or calls, and the whole send ends. That press doesn't transmit, and the screen says so: let go and press again to talk. With both held, let go of both. It works from the moment the send asks for TX. The PTT key on the front panel does the same, and one pressed just as a send ends, or while the radio goes back to receive, doesn't transmit either: let go and press again. Before, a press while FT8, JS8, APRS or SSTV was on the air did nothing, and one between frames keyed the radio. A paddle in CW and PTT from CAT or the app still stop a send and take over. Not tried on a radio yet.
- CW has no sidetone for now: the speaker is off while CW transmits, and the radio has no codec sidetone. CW needs "Freq. translation" on: picking CW with it off turns it on at -12 kHz, the row can't be set off in CW, and a CW key-up with it off is refused.
- The KEYER app (record, play, send and loop clips): leaving it by any key, the link's keys too, stops a send or a loop. Every clip is received audio for now, so SEND and LOOP refuse until mic recording or an upload exists. Built and tested on a computer.
- VOX now works. In earlier test builds it did not: in receive the radio never saw the computer's sound, so it could not key on it. Now, with VOX on and TX audio from USB, any sound from the computer over the VOX level keys the radio, notification sounds too. VOX first waits for 3 seconds of quiet: when the radio starts, when USB comes back, after a transmission from the mic, the front panel or TUNE, and after a change to a mode that sends the computer's sound. A send begun during that wait is not transmitted, and the screen says once "VOX waits for 3 s of quiet". After a restart that cut any transmission short, VOX stays locked until you turn it off, then on, as it does after a refused key-up, a protection or the TX timer; the screen says once "VOX locked", and another restart keeps that lock. Turning VOX off, then on, ends the wait too. A TX-off from a CAT program or the app, or the app's stop of a send, locks it the same way if the radio is transmitting, or if VOX itself was transmitting within the last 10 seconds; at any other time it changes nothing. A program's unkey through the app's Hamlib server counts too. While it is locked, the VOX row in Settings reads "on, locked". It takes about 60 ms of sound to key, so a single click doesn't, and that much of the start of a send isn't transmitted. With the TX timer off, VOX stops after 3 minutes of sending without a gap of 1.5 seconds. It doesn't key in CW, RTTY or PSK, where the radio doesn't send the computer's sound, and the screen says so. With TX lock on, the screen says "TX is off: VOX locked". Level 99 can key now; before, nothing did above 98. The computer's volume slider may not change what VOX hears: chapter 5 of the manual says how to set the level for your computer. Built and tested on a computer, not yet tried on a radio. <!-- TX -->
- Restoring a settings backup in the app turns VOX on, or its level down, only with "Set the TX settings too" ticked. Tested on a computer. <!-- TX -->
- Power range 1 now runs to step 25, the stock's full drive, as range 0 does. Before, a radio on range 1 stopped rising at step 12. Read this before you update: a range 1 radio left at step 13 to 25, a channel stored with such a step, or a tune set to "as TX power" gets the higher power at the first key-up. The drive at step 25 is about twice what it was, and the watts rise much more than that. On 16 Dec 2026, FM into a tuned antenna on a test radio without the hold, the watt meter read 1.8 W at step 12 and 23 W at step 25 on 40 m, and 2 W and 22 W on 20 m (`docs/reports/power-steps-16dec.md`). Before your first key-up after this update, set the power step low, and use a load and a supply good for full power. On 10 m FM the power loop's ceiling follows the step too: 48 % of the band's level at step 12, up to 100 % at step 25, where range 1 kept it at 48 %. The watt protection and the SWR trip work as before. Not tried on the radio.
- The watt protection is always on now, with one limit for every band (Settings › Transmit, 1 to 50 W, default 20 W; VHF and UHF stop at 6 W at most). There is no off: if you had the watt limit off, it is on after this update. It acts on real watts only once Power meter scale is set; until then it can act above the limit you set. If it trips at a high power step, lower the step or raise the limit. Built and tested on a computer, not yet tried on the radio. <!-- TX -->
- A short TUNE press now turns the radio's own tuner on and arms auto tune, as the stock firmware does: Auto tune at SWR (Settings › Radio) is 2.0 by default, so with the tuner on, a transmission that reads over SWR 2.0 four times in a row starts a tune after you unkey. Set it to another SWR, or off, if you want; another short TUNE press turns the tuner off, and the tuner itself stays off by default. A reading under 0.25 W forward, such as a pause in speech on SSB, never counts as a high SWR. A transmission keyed by CAT, the app, a digital mode, the computer's audio, a text sender or the beacon never starts an auto tune. A radio that already has a value saved for Auto tune at SWR keeps it. Built and tested on a computer, not yet tried on the radio. <!-- TX -->
- While you transmit, the main screen shows the output power and SWR as text ("16.2 W SWR 1.3") where the step and the S units are in receive. It shows "SWR --" when there is too little power for an SWR. The watts are the radio's own meter's, so they are only as right as Power meter scale makes them. Built and tested on a computer, not yet checked on a radio. <!-- TX -->
- The radio's own tuner refuses a tune in FM at 2.5 kHz deviation from 28 MHz at once (FM at 5 kHz deviation isn't refused by this check), before any relay moves, with its own reason (20 on the link). A tune that ends with the tuner bypassed now says "Bypassed" and why, on screen and in the tuner's status.
- The lowest power step is now the lowest one the radio's own tuner can work with on the band: step 8 on 160 m, 9 on 80 m, 14 on 40 and 20 m, 13 on 17 m. The other bands aren't measured yet and still go down to step 1, and so does every radio but a PMR-171 with board variant 2 on power range 0, the one measured. Where that step gives more than your Watt protection limit, the radio uses the step you set. This holds for the Power panel, the power key, channels, the CAT power command and the app, whose status line says why the step is higher. To go lower, turn on Low power (the PA key's Power panel, or Settings › Transmit; off by default): the radio then goes down to step 1, with no SWR reading and no auto tune under that step. A lower step is kept as you set it and comes back when Low power is on. If the saved step can't be read, or it was saved before the power was a step, the radio starts at step 1 with Low power on. The same goes for a saved Watt protection limit or Low power setting that can't be read.
- The radio's own tune doesn't start when its power step gives more than your Watt protection limit, from the TUNE key, from CAT or by itself. It says what it needs, such as "Tune needs 5 W: see Watt protection", and an auto tune says it once. Before, the tune keyed at that step until the watt limit stopped it.
- A message that comes while a panel is open now shows on the bottom line for 5 seconds, in place of the key hints. Before, it wasn't drawn. With Key labels set to hide, the key hints under an open panel now go after 5 seconds too. The protections' own messages stay where they were.
- The radio's own tuner tunes at a power step measured for each band, not at your Tune power setting: step 8 on 160 m, 9 on 80 m, 14 on 40 and 20 m, 13 on 17 m. On 16 Dec 2026 those steps gave 4.3 to 6.3 W on my meter (`docs/reports/power-steps-16dec.md`). When the radio uses UHSDR's power levels instead of the power steps, the tuner tunes at the lowest level. Where the band table has no row, the tuner tunes at the lowest power step, step 1, with your TX range, TX lock and every protection as for any key-up. If the forward reading there is under 0.25 W, the tune ends after its first reading with "Low power", the relays at bypass. During a tune the SWR trip acts above 10, or above your SWR trip setting when that is higher, after 25 readings in a row over it. A reading under 0.25 W of forward power, as the radio reads it before Power meter scale, neither adds to that count nor starts it again. For the watt protection such a reading doesn't start the count again, and still counts when it is over your limit. The limit of 10 is not measured against an outside meter. The watt protection and the TX timer count across the tune's key-ups. Tune power now sets only the carrier you send by holding `.`. Not tried on the radio. <!-- TX -->
- The APRS beacon turns itself off when one of its own beacons trips a protection or the TX timer, is refused, or has TX drop under it, and when Crypt can't seal it. It also stays off after a restart that cut one of its own beacons short (the radio's own stall guard or watchdog, for example). The APRS screen says why, and nothing more is sent until you set APRS BEACON again. JS8's automatic replies stop the same way when one of their own replies trips, is refused or has TX drop under it, until the app turns them on again. They stop too when you press PTT to stop one, and the beacon when its sound never ends. A trip or refusal on any other key-up leaves both on. Tested on a computer, not on a radio.

### Receive and screen

- A settings save that fails no longer counts as saved. The radio tries again every minute, five times, then once a day, and says "Settings are not being saved" once. A failed save at power off says so before the radio goes off. Both messages light a dark screen. Tested on a computer, not yet on the radio.
- A radio that is always turned off with its supply, as in a truck, keeps its settings. When the settings memory needed room, only the power key's save could make it, so later changes were lost. Now the radio makes the room itself when it is turned on, which takes a second or two longer that one time. A radio left on for weeks does it in receive, after 30 seconds without a key, a knob turn or a transmission; keys and screen stop for a few seconds then, and a key or PTT pressed in that time does nothing until you press it again. Tested on a computer, not yet on the radio.
- A supply cut in the middle of making that room could, in one rare case, reset every setting at the next start. The radio now finds the complete copy and uses it. Tested on a computer, not yet on the radio.
- The channels list (hold BAND) stays whole while it is open: the spectrum, the waterfall and the main screen's notes no longer draw over it, and a dial, mode or decoder change from the app or CAT shows when you close it. A save takes the frequency the radio is on now, not the one it was on when the list opened, and the list's bottom line says what was saved ("Saved CH35 7.13200 USB"). A protection's trip, a refused key-up and "TX is on" show at once in red on the bottom or message line of whatever is open: a pop-up, the linked view, a question, the list, an app or Settings. A trip or a refusal stays until you press a key or key up again, on the main screen too, where it used to go after 1 s. Other notes go in the open screen's own message line, or wait until a pop-up closes. Not tried on a radio yet.
- CAT 0x24 (spectrum speed) with a value of 32 to 255 now sets the same speed as 30, as the stock firmware does; before, it turned the spectrum off. 31 still turns it off, and the 0x2E read now reports off as 31, so an app that reads the setting and writes it back keeps the spectrum off. Built and tested on a computer, not yet tried on the radio.
- The spectrum/waterfall Reference level (CAT 0x23) now does something: it moves the scope's AGC floor, so the picture can be raised or lowered. The default keeps it as it is until you set REF. Not tried on the radio: the scale, and which way it moves.
- AM and FM are always on the MODE key, on the main screen and the channel screen, also on a radio updated from an earlier version; AM and FM channels come back in AM and FM. The AM on Mode and FM on Mode switches are gone. Picking AM or FM with "Freq. translation" off turns it on at -12 kHz, as CW does; before, a channel or CAT refused FM, and neither AM nor FM could be sent. Built and tested on a computer, not yet tried on the radio.
- SAM on Mode is gone too: SAM is reached by holding MODE in AM on the channel screen.
- Every channel comes back in its own saved mode, LSB and USB too, whatever the frequency before it; CW and digital channels do so even with CW on Mode or Digital on Mode off; those switches only decide what the MODE key steps through.

### The app

- If the firmware crashes or hangs three times in a row, each time within 10 minutes of starting, the radio now opens its updater by itself, with transmit off and nothing erased, so you can write a working file over USB with the app or `pmr171 fw update` and leave the case closed. If nobody connects for 5 minutes, it tries a normal start by itself, without transmit for the first 10 minutes. Hold POWER for 3 s and turn it on again, or run `pmr171 restart`, to try one yourself. After a crash, the app and `pmr171 fw update` skip the backup and update at once. A channel memory that stops the start-up is now left closed on the third start, not the fourth. Tested on a computer only.
- Connection has "Save a report for the developers": a small text file from the connected radio with its last restart, last crash, last transmission and settings memory, for you to attach to a bug report. It holds no calibration, callsign, position or keys, and the page sends it nowhere. `pmr171 diag` prints the same from the command line; only `pmr171 diag --full` adds your radio's calibration words and the exact transmit frequency. And `pmr171 restart` saves the settings and restarts the radio over USB or Bluetooth, never over a network. When the link comes back, the app says if the radio restarted meanwhile; when a Bluetooth link drops, it says what to press. Not yet tried on a radio.

### Digital modes

- Picking a mode, voice modes and CW included, after the FT8 app moved the frequency now keeps the frequency you are on, and the screen says so once: "stays on 7.074.000". Before, the radio went back to where it was before FT8. Holding MENU to leave FT8 for the apps still puts the old mode and frequency back. Tested on a computer, not on a radio.
- JS8 Fast and Turbo no longer lose about 4 slots in 10, and on a full band JS8 finds the weak stations that strong ones kept out of its list. In a computer model of the radio's timing, an hour of each speed lost no slot, and with 30 stations on Normal all 30 were found, where 23 were before. Not tried on the radio.
- JS8 messages can be written and sent on the radio itself, with no phone or laptop. On the JS8 screen press the knob on a message, pick who it goes to, and type with T9 on the number keys. MENU has ready answers: SNR, HEARING, INFO, GRID, 73, AGN? and the A-CALL texts. The bottom line shows the frames and seconds before you send, and MENU or PTT stops it at once. Free text always goes with your callsign. The radio picks an audio offset where it has heard nobody, and A/B sets your own. INFO's text is yours to write in Settings, Modes. T9 knows the words of the radio's own JS8 list here, where it knew 273 before. Built and tested on a computer, not yet tried on the radio. <!-- TX -->
- JS8 messages show fewer "?". The radio's word list now holds 15,600 of JS8Call's words, chosen by a list of ham and everyday words written for this project, and it knows every grid square in JS8Call's list. In 400 messages I made up before that list, lines with a "?" went from 70.2% to 16.5% and words from 12.0% to 1.9%. In my older 332 test lines, lines went from 53.9% to 12.7%. Of 200 callsigns drawn by rule, 17% show one (24% before). I wrote both the messages and the list, so real traffic may show more. Built and tested on a computer, not yet tried on the radio.
- JS8 texts with accents go out and come back right: "¿QUE TAL?" and "OLÉ" are sent as JS8Call sends them, where the first went out as "Â¿QUE TAL?" and the second was refused. The radio's own screen still shows an accented letter as "?", because its font has none. Tested on a computer only.
- A JS8 text with a character JS8 can't send is refused at once, and a message already on the air goes on. Before, that message ended and the new one stopped without being sent. Built and tested on a computer, not yet tried on the radio. <!-- TX -->
- The sideband you pick for a digital mode is kept over a power-off: RTTY, PSK, plain DIGI, FreeDV, FT8, FT4, JS8, WSPR, Olivia, NavTex, DSC, Feld Hell, SSTV and WeFax come back on the side you last used, USB until you pick one. Plain DIGI and FreeDV now keep a side of their own, apart from RTTY's and PSK's: in either, LSB or USB from the MODE key's list moves it to that side and stays in the mode, and the side it is already on leaves for plain SSB, as in RTTY and PSK. DIGI set by CAT with no side named, and a band change that keeps DIGI, start on DIGI's own side. Built and tested on a computer, not yet tried on the radio.
- FreeDV 1600 now receives properly: a fault in a sine function garbled half of its carriers, so about a fifth of the bits came out wrong however strong the signal was. What you send is unchanged. Tested on a computer, not yet on the radio.

### The app

- JS8 messages show every word. The radio holds part of JS8Call's word list and shows "?" for the rest; the app now reads the same frames with the whole list, which loads when the JS8 page first opens. A message whose frames the app didn't get, and the radio's inbox, still show the radio's text. Tested on a computer, not yet with a radio.

## 1.0-beta1-test.11 - 2026-12-15

The eleventh build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. The news since test.10 is about the power meter more than the power: on 15 Dec 2026, on an earlier build of the same day, FM on 40 m at power step 25 put 23 to 25 W into my antenna by the tuner's meter, while the radio's own meter read about 1 W. The radio's meter reads far below the real output, and this build adds a setting to scale it. "Tried on the radio" names the check that ran it; everything else is built and tested on a computer only. Changes since test.10:

### Receive and screen

- The receive filters follow the frequency on every way the dial moves (knob, keys, band list, memories, scan, the app, CAT), and a check in every pass puts the band path back if it was left behind. Not tried on the radio.
- Fixes from a screen comparison: one supply voltage on the main screen where there were two, VFO B's frequency, and a filter mode with no remembered width gets its own default. Tried on the radio on 15 Dec (one supply readout, VFO B right, 3.2 kHz LSB filter).
- Above 100 MHz the big frequency shows every digit (the last one was cut) and the step's underline sits under the right digit. On 2 m and 70 cm a band memory with nothing saved starts in FM. Not tried on the radio.
- The dial and each band's frequency are kept through a restart. Tried on the radio (radio-check-13 row 2).
- Each mode remembers its last frequency (the 16 most recent), so going back to a mode puts you where you were. Not tried on the radio.
- Clock seconds (on by default) and Daylight time (off by default, adds one hour) in Settings. Not tried on the radio.
- The linked view (Settings) is off by default, so the screen stays as it is when the app connects. When on, it draws in bands, so a knob turn isn't lost while it closes. Tried on the radio (radio-check-14 row 2, the default).
- After a key-up the radio puts back the band lines it uses in receive. This is meant to end the dots seen on the waterfall near 7.149 MHz after a key-up. Not tried on the radio. <!-- TX -->

### Keys and knob

- MENU opens the Apps grid with a press. Hold it on the main screen for a list of what every key does. Over a decoder's screen, holding MENU still opens the Apps grid.
- In a panel the knob moves between rows, a press enters a row and turning then changes it. Hold to go back.
- The Power panel (PA) also has SWR trip, TX timer, PA temp limit and the tuner's three settings.
- Channel mode shows what its keys do on the bottom line all the time, and A/B goes back to the VFO from anywhere in it. The power key shows the next meter there too.
- Holding BAND closes an open list, panel or decoder's screen before the channels list opens. Before, it stayed open underneath and kept the knob and MENU.
- Clearing a channel or saving over it asks "MENU yes, LEFT no", and only those keys answer. Saving to a channel in use names it: "Replace CH001 SIMPLEX?".
- The front panel PTT key transmits while held. A short press of the power key shows the next meter. Holding `.` no longer sends a carrier: use TUNE. A key or the knob held while the radio starts does nothing until you let go and press it again.
- The CW, RTTY, PSK, FT8, JS8 and FreeDV screens show the supply volts, the tuner sign T and a red TX while transmitting.
- Built and tested on a computer, not yet on a radio.
- R/X works: a short press steps off, RIT, XIT, off, and the strip shows "RIT +120" or "XIT -200". A long press opens the RIT and XIT panel, plus or minus 1200 Hz in 20 Hz steps. XIT moves the transmit frequency only, and every TX rule checks the moved frequency. The panel's Repeater offset rows drove nothing and are gone. Tried on the radio (radio-check-2 row 3, the short press). <!-- TX -->
- SPLIT works: a short press turns split on or off (refused while sending). A long press opens the CTCSS panel: TX tone, RX tone and Tone burst. Tried on the radio (radio-check-2 rows 2 and 4, the press and the panels opening and closing).
- The PA key's panel has six rows: Power step, Watt limit, HF watt limit, VHF/UHF watt limit, TX range and Tune power. Holding PA turns TX lock on or off, and while TX is off the main screen keeps "TX off: hold PA to turn TX on". Not tried on the radio. <!-- TX -->
- Volume 0 mutes, with "Muted: hold AF to unmute" on the main screen. Holding AF brings back the last volume. Not tried on the radio.
- The tuning step starts at 100 Hz (it started at 500 Hz, which the step panel can't show), and there is a 50 Hz step. A short knob press is no longer missed. Not tried on the radio.
- The BW key steps through every width the mode allows, narrow to wide, then Custom (SSB and CW), then back to the narrowest. Before, it stopped at a few. Not tried on the radio.
- A pick in the band list recalls that band's memory, and a frequency jump keeps the mode. Tried on the radio (radio-check-10 rows 2 and 4).

### Transmit and protection

- Power meter scale (Settings › Transmit), 50 to 5000 %, in steps of 10, default 100. It scales forward and reflected power before the watt limit and the SWR trip see them, so you can set the radio's meter against an outside one. Not tried on the radio. <!-- TX -->
- CW transmits: CW key-ups are no longer refused, and the carrier sits where the stock firmware puts it. Tried on the radio on 15 Dec: about 10 W on 40 m at step 25, where FM gave 23 to 25 W (cause not found). <!-- TX -->
- FM on 17 m, 15 m, 12 m and 10 m below 28 MHz goes the HF way, with OpenPMR's own sub-tone, and is no longer refused. On 10 m from 28 MHz, FM sends its sub-tone (the 55 tones from 67.0 to 254.1 Hz) and sets its power by the stock firmware's rule from your radio's calibration; it is refused when that value isn't set. Not tried on the radio. <!-- TX -->
- DIGI transmits under SSB's rules, and RTTY and PSK go out on the sideband you picked. Not tried on the radio. <!-- TX -->
- The speaker amplifier turns off for a key-up (not in CW or DIGI) and back on at the unkey, as the stock firmware does. Receive with it on: tried on the radio (radio-check-7 row 4); the key-up side is not. <!-- TX -->
- A key-up is refused when the band path doesn't match the TX frequency. A frequency set by CAT while keyed no longer moves the transmit frequency. Not tried on the radio. <!-- TX -->
- 2 m and 70 cm TX is still refused. <!-- TX -->

### Digital modes

- FT8 and FT4 send free text, directed CQs (CQ DX, CQ POTA, CQ 123) and compound calls (PJ4/K1ABC, /P, /R) right. Before, "TNX BOB 73 GL" went out as "<...> <...> 73". Not tried on the radio.
- FT8, FT4, JS8, WSPR and Olivia receive and send on LSB as well as USB. USB stays the default, and LSB decodes the same text. RTTY, PSK and CW come next. Not tried on the radio.
- The CW, RTTY and PSK31, 63 and 125 decoders are OpenPMR's own code. Not tried on the radio.

### The app

- The web app and the desktop app start again (in test.10 a script error at load left every button doing nothing).
- The dial, the plus and minus buttons, Mode, Sideband, Filter, Power, the meters and Hold to transmit sit in one strip, at the top on a laptop and at the bottom on a phone. One mode list, and a sideband choice on every row that has one, USB first.
- Channels: CAT 0x42 switches the radio into channel mode, the link reads all 1000 channels at once, and the stock firmware's channels import. Tried on the radio (radio-check-5 rows 2 to 4). All 1000 channels can now keep a power step, level and DCS (before, 55 could). Not tried on the radio.
- A knob turn from the app tunes by every step it carries (before, a fast turn moved one step). Tried on the radio (radio-check-11 row 2): one case failed.

### Tools

- `tools/swd/run.py settings-read` reads the settings store over SWD, read only. Tried on the radio (radio-check-12 row 3).
- `store-check` reads the channel store's layout 3, `tools/app-sizes.py` lists each part's flash and RAM, and `run.py diag` prints the last key-up's record (step, peak forward and reflected power, peak SWR).

## 1.0-beta1-test.10 - 2026-12-10

The tenth build for testers, not a release. Its main purpose: a tester's radio on test.9 drew current on HF with no power out, and this build carries a change that may fix it. Whether it does is not known yet, since nothing has keyed on a radio with it. Changes since test.9:

- On HF, a key-up by the mic's PTT or by the paddle no longer raises PA9, the line for the V/UHF transmit side. The newer stock firmware (V3.7.7) doesn't raise it there; V3.7.2 did, and test.9 copied that. A test.9 radio keyed in SSB drew 0.3 to 2.9 A with 0 W on the tester's outside meter. V/UHF key-ups still raise PA9, and the unkey lowers it. Built, and tested on a computer (8 new checks fail with the old value). Not keyed on a radio: whether the current with no power out is fixed is not known. <!-- TX -->
- The PA key's panel has one row, "Power step", 1 to 25, and it sets the real step, as the app and CAT 0x28 do. Before, the radio's own keys couldn't change the step. Over the link the step set, read back and was put back on the radio (5, 8, 5). Not tried from the radio's keys by a person. The panel's Range and Drive rows and the PA key's hold are gone (see the last item). <!-- TX -->
- USB control: from the USB cable a client gets control at once, with no question on the radio. "USB control" is a new setting (Links group) with "Allow" by default, on USB only: Bluetooth and the other links keep the on-radio prompt, and every TX rule still applies. It survives a restart: the app and `tools/rx-trial.py` open the link again and ask for control by themselves. On the radio, control came back 4.8 s after a reset with no prompt. The status strip shows "USB CTL" or "BT CTL" while a client holds control. To go back to the prompt, set "USB control" to "Ask on the radio".
- Every decoder can be chosen from a client: a "Mode" settings row (Modes group) does what the Mode key does, so each decoder comes on with its mode. The web app has a "Decoder mode" list beside Mode. Over the link on the radio (receive only), the RTTY and FT8 rows ran clean; PSK31, APRS and NAVTEX showed no decode (no signal heard or none decoded: not known which).
- Modes by CAT and the link: AM was dropped by both and now applies. The link dropped NFM without "FM on Mode", and USB or LSB against the LSB/USB auto side, which CAT applied; both routes now follow one rule. The link read DIGI-L back as DIGI-U, and a change between them did nothing: fixed. On the radio, every mode set and read back by CAT and by the link, at 14.200 and 3.503 MHz, receive only: 0 failures. WFM, PKT and DMR (CAT 5, 8, 9) have no radio mode and are ignored, as before.
- A refused key-up keeps its first reason: after UHSDR's frequency check or TX disable refused, a later check could replace the reason on the screen and the links. Nothing keyed either way. Built and tested on a computer.
- Handset volume (Settings) now sets the front handset's volume. Its default is 64 (was 73); a store that holds the old default loads 64 once. Built and tested on a computer; I haven't listened to it.
- CW practice (Settings): with it on, in CW and in receive, the paddles key a keyer of our own and sound at the sidetone pitch, with no transmit. While it is on, every key-up is refused ("TX off: CW practice", code 60). Built and tested on a computer.
- Signal in dBm (Settings): the S label shows dBm, or dBm per Hz. Built and tested on a computer.
- Apps shown (Settings): "used ones first" orders the Apps screen by how often each app was opened, and the order survives a restart. Built and tested on a computer.
- PTT on RTS (Settings), off by default: with it on, the USB serial RTS line keys through the same TX rules and protections as CAT (TX lock, watt limit, SWR trip), and the radio unkeys when RTS drops, the port closes or a link starts (HELLO). Built and tested on a computer; no key-up tried. <!-- TX -->
- Rows removed because they drove nothing, listed in `development/hidden-settings.md`: Frequency font (OpenPMR draws the frequency in one 28 px font, and the stock firmware has no such setting); and the PA panel's Range and Drive (OpenPMR has no power range, since CAT 0x2C only scales the next CAT 0x28; the drive follows the stock's rule at the step).

## 1.0-beta1-test.9 - 2026-12-09

The ninth build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. Changes since test.8:

- Three new apps. A-CALL sends a stored text in CW, RTTY or PSK31 (8 slots, a count and a delay in its Settings group; any key, PTT or a refusal stops it). RADIO is the broadcast FM receiver: the knob steps 100 kHz, up and down seek, left and right set the volume, keys 1 to 9 and 0 call presets 1 to 10 and a long press stores one; it has no RDS. MUSIC plays Bluetooth music: a press turns it on and off, the knob sets the volume, and it ends by itself when you key up
- A-CALL's texts are typed on the keypad (multi-tap, digits and predictive entry with the radio's own word list), and the web app's CW presets are the same eight slots
- Power on the PMR-171 is a step from 1 to 25, as the stock firmware sets it, in place of UHSDR's five watt levels. A new setting starts at step 5. The step shows on the main screen ("PA L 7"); Settings › Transmit has it as Tune power. Steps are not watts: the one reading so far is full power on 40 m (last item). <!-- TX -->
- A watt limit, on by default: if the forward power stays over 21 W on HF (below 100 MHz) or 6 W on VHF and UHF for 25 readings in a row, transmit stops, as it does for the SWR trip. Both limits are settings, 1 to 50 W, next to the SWR trip. <!-- TX -->
- The link carries the power step (protocol 1.6) and a TX state message at 5 Hz while keyed. <!-- TX -->
- A refused key-up says why: every TX policy, protection and other refusal has its own text and code, and the main screen shows a TX mark. <!-- TX -->
- The wired mic PTT is read, the TX path switches by band as the stock firmware does, and a key-up is refused while a band's values are not known. A move to another band while keyed unkeys. On key-up the radio sets the transmit frequency as the stock does. HF drive values are filled in; VHF and UHF still refuse. RF has since been seen on 40 m only (last item). <!-- TX -->
- GPS app: a compass. The radio probes the three sensor modules the stock firmware knows and shows heading, with pitch and roll under it; with no module it shows the GPS course when moving. Whether this radio has the module fitted isn't known
- ABOUT: the knob picks a line, and a picked line too long for the screen scrolls
- Settings: GPS, APRS beacon and KISS TNC (group 7) and Crypt and hopping (group 10) are in the Settings app, and UHSDR's old menu is out of the build on the PMR-171. Settings can have more than 255 rows, and the web app shows every group the radio lists, A-CALL and Broadcast FM included
- Black boxes over the scope while the app's control question or a link panel was up are fixed; GPS, HFSS, APRS and MUSIC screens no longer redraw over the key line
- The PA temperature is read by OpenPMR's own code, and start-up shows a "PA temperature" row (ok, or failed in red). UHSDR's old LO temperature probe no longer runs on the Bluetooth module's lines
- The battery voltage is coloured by level, from the stock firmware's levels and a 4-cell pack's
- JS8: CQ and HB lines are built and shown as JS8Call's heartbeat frames
- For owners of other models: `development/hw-dump/hw_dump.py` reads a radio's flash, RAM and registers over SWD, read only, so you can send us a hardware dump (see `development/README.md`)
- More of UHSDR's old code is out of the build, and bank 1 has more room for what comes next
- Channels store a power step from 1 to 25. Recalling a channel applies its step; a channel with no step keeps the main screen's. A channel an older build saved with a power level reads as a step (minimum and 1 W as 1, low as 2, medium as 6, full as 25); an older build reads this build's step as a level not above it. The web app's channel view, bulk edit and CSV carry the step. A new channel made over the link starts with no extras from an old one. Built and tested on a computer
- The start-up checks come from our own table for each model, with a "clock synth" row and a "TX calibration" row on the PMR-171. UHSDR's PA bias code and its text printing are out of the build, and messages are drawn in our font. Built and tested on a computer
- Setting the mode by CAT: USB and LSB take effect at any frequency (below 10 MHz USB was dropped silently), NFM takes effect, and a mode change is ignored while keyed. Built and tested on a computer
- The TX IF comes from the radio's own calibration store, read at start-up and checked. A fixed 45 MHz gave no RF. <!-- TX -->
- Key-ups are decided by our own rules above 32 MHz. Refused with their own reasons: 2 m and 70 cm (57, "TX off: V/UHF drive not known"), FM from 17 MHz (58, "TX off: FM >17 MHz not known"), and from 60 MHz up unless the radio read that band's meter factor from its store (59, "TX off: meter cal not known"). Built and tested on a computer. <!-- TX -->
- First RF, on 9 Dec 2026, on 40 m only (FM and USB, the antenna through the tuner, no dummy load): at full power about 1.2 to 1.3 W forward by the radio's own meter, SWR about 1.5, against about 21 W from the stock firmware on my meter. A known bug, cause not found. The radio's own power and SWR readings aren't checked against an outside meter yet. Other HF bands and 6 m USB below 60 MHz are not yet tried; VHF and UHF are the next build's work. <!-- TX -->
- DMR: groundwork only, tested on a computer (the packet layer and call logic for the DMR module); nothing to use yet
- The start that first reads your radio's calibration now keeps it. Before, that one start ran on default calibration values (the S-meter read about 25 dB high) and saved them over it, until the start after.

## 1.0-beta1-test.8 - 2026-12-08

The eighth build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. Changes since test.7:

- The radio's own tuner: a short TUNE press turns it on and off, and a T on the main screen shows its state (grey off, white on, green matched, grey after a failed tune). The tuner settings follow the stock firmware's (SWR accepted 1.5 to 8.0, auto, time, steps). The tune itself stays held off until its relays are tested with the owner: a long TUNE says so and keys nothing
- At start-up the tuner relays are set the way the stock firmware sets them
- The SWR trip's lowest setting is 2, and there is no off
- On a radio whose saved model isn't a PMR-171, start-up asks whether it is one; if not, a second question offers TX at your own risk, so testers on other models can try it. A PMR-171 is never asked
- Picking a mode in Modes turns its decoder on and tunes to that mode's usual frequency, each one checked against JS8Call, WSJT-X or the IARU band plans; FT8 on 70 cm at 432.174 MHz
- New apps: FT8, TEXT, a frequency hopping screen, and APRS (receive only: stations heard, detail, messages)
- The scope and waterfall are drawn by OpenPMR's own code, about half the panel commands per frame; UHSDR's old drawing and layouts are out of the build
- Settings: the Links and Radio groups (USB/SDR, RS-232 CAT, PTT by RTS, fan, tuner, low voltage) are in the Settings app; their old menu entries are gone
- JS8: free text is no longer sent as a directed message to its first word
- The BK4819 chip now gets every setting even while the screen is drawing; before, some could be skipped

## 1.0-beta1-test.7 - 2026-12-07

The seventh build for testers, not a release. TX Lock is on in this build when your radio has no TX Lock setting saved yet. Changes since test.6:

- TX keying added in this build: PTT, CAT and the app key up through the TX rules and the protections (SWR trip, PA temperature, supply, TX timer). Correction, 9 Dec 2026: this line first said TX works. It doesn't yet: no build so far has sent RF on the test radio, and the fix is still being found. The radio's own tuner stays off until its relays are tested: holding TUNE says so.
- The radio reads its calibration on radios whose calibration chip has no type byte, as on the developer's radio, and checks every value against a safe range first. With no calibration, or one value out of range, it refuses to transmit and says "No calibration found: TX off".
- Holding `.` sends a carrier for tuning. Any key, PTT or 30 seconds ends it, whatever the TX timer is set to, and it refuses while a tune or an SWR sweep runs.
- The FT8 screen calls CQ and answers by itself: at most 5 calls, any key stops it, and the screen says why it stopped.
- The old UHSDR S-meter is no longer drawn over other screens. The S-meter uses your radio's own calibration: it read 15-20 dB high in test.6. While you transmit, the same bar shows power in red, 0-25 W.
- The battery voltage shows beside the clock, and the clock shows seconds.
- The power key's short press works. MENU and the knob press are separate keys now: hold MENU for the Apps grid.
- Noise reduction turns on from the DSP panel and the NR key; the noise blanker's default is stronger.
- Two new apps: ABOUT (version, build, board, serial number, calibration source, licence) and GPS (grid square, position, speed, heading, height, satellites, sunrise and sunset, compass). Whether this radio has a GPS module fitted isn't confirmed yet: without one it says "No GPS data".
- The app lists GitHub releases without a token.
- More of UHSDR's old code is out of the build (the old meters, touch screen, encoders and key handling), with a build check that stops any of it coming back.

## 1.0-beta1-test.6 - 2026-12-06

- An update over the cable works on a 12 V supply: the radio says no only under 11.0 V (it was 14.4 V, which refused every 12 V supply).
- The app's update carries on by itself after the radio hands over to its updater, and connects again when the radio restarts (it waited for a press before).
- The app finds the firmware built into it (as its own program on Linux it said none came with it), connects on Linux, and offers a GitHub release's firmware without the radio refusing it as another model's.

## 1.0-beta1-test.5 - 2026-12-06

The fifth build for testers, not a release. TX Lock is on in this build. Changes since test.4:

- The Settings app on the radio: hold the knob or MENU for the Apps grid, then open Settings. One full-screen app with the groups Display, Sound, Transmit, Receive, Modes, Scan, Position and time and System, each setting with a help text under it.
- Display and Sound settings (brightness, sleep, layout, key labels, beep, volume limit, bass, treble, equalizer and the rest) are now set there.
- Transmit: TX lock, TX range, region, TX timer, SWR trip, tune power, mic and line gain, VOX and the TX equalizer are there too. The ones that change what goes out show in amber, and the radio refuses to change them while it is transmitting. VOX can still be turned off or down then; only turning it on waits.
- Receive: tuning step, AGC, noise blanker, noise reduction, notch and more.
- Modes: the CW keyer, the CW decoder and FM settings.
- Scan, and Position and time, in the same app.
- In the app on your computer, the Settings page is built from the radio's own list over the cable, so it shows the same groups, names and help texts and applies the same checks as the radio does.
- A settings backup from test.4 or older still restores.
- Settings not yet moved are still in UHSDR's menu, under the last groups in the Settings app.

## 1.0-beta1-test.4 - 2026-12-06

The fourth build for testers, not a release. TX Lock is on in this build. Changes since test.3:

- The backup before a cable update reads every sector that holds firmware. With test.3 the radio said none did, so the backup the app and the command line took first would have been empty.
- `pmr171 fw status` no longer asks you to press ▶ on the radio: it only reads.

## 1.0-beta1-test.3 - 2026-12-06

The third build for testers, not a release. TX Lock is on in this build. Changes since test.2:

- Updating over the USB-C cable without the updater mode: from the app, or `pmr171 fw update` on the command line. The radio is backed up over the cable first, shows a 5 s notice (any key on the radio stops it), then writes, checks and restarts. If the cable comes out partway, the same update carries on where it stopped. The battery must be at 14.4 V or more.
- The `pmr171` command line: `fw backup`, `fw update` and `fw status`; it waits for your answer on the radio and says what to press.
- The radio's "allow control?" question: ▶ allows and ◀ refuses from any screen (menus, Apps, a mode's screen), and the question lights a dark screen.
- The USB link no longer drops at random during long transfers such as a backup.
- The app as a program of its own for Linux (.deb and AppImage), and a list of testing and stable firmware from the project's private repository, behind a read-only token in the app's settings (nothing is published there yet).

## 1.0-beta1-test.2 - 2026-12-05

The second build for testers, not a release. TX Lock is on in this build. Changes since test.1:

- USB-C: the radio no longer freezes when a computer connects, and replies longer than 64 bytes no longer stop the port.
- The app keeps its link open (it pings the radio), and a screen error in the app no longer drops the link.
- The radio's scope and waterfall no longer flash while the app is connected.
- The fan stays off at start-up until the PA temperature is read; it still runs in TX and runs full if the sensor fails.
- Updating by cable: one guided flow in the app, the firmware built in, the backup made and kept by itself.
- The radio's "update firmware?" question is a page of its own, in plain words, and stays on top until answered.
- FreeDV's text no longer draws over the mode list or stays on screen in other modes; the boot screen stays 2 s.
- A watchdog restarts the radio by itself if its main loop ever stalls.
- Channel sets: CB, marine VHF, MURS, FRS/GMRS and 2 m and 70 cm calling channels by region, loaded at first start.

## 1.0-beta1-test.1 - 2026-12-04

The first build for testers, not a release. The tester guide that comes with it says what it holds, how to install it, how to go back to the stock firmware, and the known issues. TX Lock is on in this build.
