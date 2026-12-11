# App review: the web and desktop app against the owner's goal

11 Dec 2026, job `app-review` (brief `docs/briefs/app-review.md`), read only, on `cac5a65a` (master `e38db039` plus the brief). The goal: control the radio and every setting 100% from a phone or laptop, and an app that competes with professional software. Method: the code by search, and the web app's demo shot in headless Chromium at 1366x768 (laptop, L-) and 390x844 (phone, P-), 40 shots, 16 looked at (laptop: before connecting, top, settings, channels, panel, log, FT8, CW, DSP, GPS; phone: top, settings, channels, panel, FT8, CW). Shots are in the job's scratch folder, not committed. The desktop app is the same page: `app/tauri.conf.json:7` (`frontendDist: ../web`); its Rust side adds the serial bridge and the built-in firmware (`app/src/main.rs:11-12`), no screens.

## 0. The app does not start (found while shooting)

`web/app.js:33` throws `TypeError: Cannot read properties of undefined (reading 'add')` at load: `ui['radio-mode']` is used at lines 33, 34 and 213, but the id list at `app.js:8-10` never adds `radio-mode`. Nothing after line 33 runs, so Connect radio, Try the demo and Theme do nothing (Chromium's console; shot L-top before the fix still read "Not connected." after the clicks). It came with `200aad3e` (usb-control, 10 Dec 2026 01:58 UTC). The desktop app loads the same file. Whether any web test loads the page was not checked; job 1 adds one. The other shots were taken on a scratch copy with `'radio-mode'` added to that list, and nothing else changed.

## 1. Control gaps

Settings: every row of the radio's table goes over MENU_READ, SET_VALUE and SET_TEXT by a stable id (`docs/settings-app.md` §3; `docs/protocol.md:74-83`), and the Settings view builds itself from them (`web/settings-ui.js`). So any setting with a row can be reached. The gaps are the controls that have no row and no message:

| On the radio | Where | Web and desktop app | Protocol |
|---|---|---|---|
| Receive audio on the phone or laptop | stream 5, AUDIO 0x70 (`protocol.md:73,132`) | Nothing plays it: the only Web Audio use is the Koch trainer (`app.js:815`); the demo offers no AUDIO cap (`demo.js:96-97`) | In the list; whether the radio sends it was not checked |
| TX audio from the app's mic | AUDIO from the client, keyed (`protocol.md:73`) | None | In the list; not checked on the radio |
| AF volume, RF gain, squelch level | AF and RF keys (`uikeys.h:21`); no settings row (only "Volume limit", `settings.c:143`) | Only by pressing AF or RF on the Front panel view, then turning | No field; STATE flag 5 (squelch open) is read only (`protocol.md:132`) |
| VFO A/B, swap, copy, split | `UK_A_SWAP_AB`, `UK_A_COPY_AB`, `UK_A_SPLIT` (`uikeys.h:31,48`) | No control; AB and SPLIT have no panel button (`settings-ui.js:148`) | STATE flags 1-2 read only; STATE_SET has TX Hz but no split or VFO bit (`protocol.md:46`) |
| RIT and XIT | `UK_A_RIT`, `uk_rxo_ctl` (`uikeys.h:31,144`) | None; the RX key has no panel button | None |
| Tuner: start it, see its state | `UK_A_TUNER`, `UK_A_TUNE_TX` (`uikeys.h:32`); TUNER_STATE 0xA8 | TUNER_STATE is parsed (`oproto.js:218`) and shown nowhere; TUNE has no panel button | Start only by KEY |
| Scan | `UK_A_SCAN` (`uikeys.h:41`); rows 554-556, 491 (`settings.c:353-364`) | Its rows in Settings; starting one means holding LEFT or RIGHT on the panel | No message |
| VSWR sweep app | `uiapps.c:18` | None | No message |
| Keys ENC (knob press), AB, SPLIT, RX, NR, DSP, TUNE, DOT, PWR, KEYS | `uikeys.h:19-22` | The Front panel's fixed `ORDER` has 21 buttons without them (`settings-ui.js:148`); which of these the PMR-171 has as keys was not checked | KEY covers all |
| Signal in S units | meter choice (`settings.c:58`) | dBm only (L-top: "-121.0 dBm") | dBm is enough; the app can convert |
| Mode list | the radio's list (`settings.c:29`: LSB to DIGI, FT8, JS8, FreeDV, WSPR) | Two lists, Mode and Decoder mode, that disagree on screen: DIG-U beside LSB at 14.074 (L-top, P-top; `app.js:31-34`) | STATE has 8 modes; the radio's list goes by the Mode row |
| Broadcast FM, MUSIC | `uiapps.c:17,26`; rows 492-494 (`settings.c:154-157`), group at `settings.c:635` | Only their rows in Settings, no view | Not checked further |
| DMR | `uiapps.c:14`, not built on the radio | None | None |

The demo lists 67 settings in 7 groups (shot L-settings); the radio's table has 13 groups (`settings.c:623-637`), so the demo does not show what a user will see.

## 2. What the screenshots showed (against STYLE.md §2)

- Good: one warm neutral and one rust accent, used for the frequency and the main button; mono numerals for the dial and meters; body text in the main ink; real-looking demo data (callsign X1DEMO, channels "Simplex", "Demo rptr"). No gradients, cards or icons.
- One long page of about 20 sections in one column about 930 px wide on a 1366 px screen (L-top), with no way to jump between them: Settings sits below CW, Koch, Channels, the decoders, Spots, DSP and Log (`index.html:200-746`).
- Hold to transmit is below the fold on the laptop once control is given: the two notices ("You have control", "The demo radio's screen") take about 210 px (L-top). On the phone they take about 240 px, and the scope starts at the bottom edge (P-top).
- Phone overflow: the Front panel grid is cut at MENU and DOWN (P-panel); Channels shows 3 columns, the rest off screen (P-channels); the Restore file field runs off the edge (P-settings).
- Settings rows give each number a value, minus, plus, a box and Set: four controls for one value (L-settings, P-settings).
- DSP: the checkboxes sit above their labels' line, and "TONE NR type" reads as one label; DSP and GPS values use the browser's default indented lists (L-dsp, L-gps).
- FT8: a full-width "Stop sending" block shows while nothing is being sent (L-ft8, P-ft8).
- Not looked at: dark mode, large text, the TX state panel while keyed, errors from a real radio.

## 3. The plan, ranked by what a user meets first

Models per GUIDE §2 as CORE §2.10 sums it up: Opus high for code, Opus xhigh for design, Sonnet for mechanical edits.

1. **Fix the load error and guard it.** Add `radio-mode` to the id list, and add a test that loads `index.html` in headless Chromium and fails on any uncaught error, for the demo and a no-serial browser. Why: §0. S, Opus high. No radio.
2. **An operating strip that stays in view.** Dial, mode, filter, power, meters and Hold to transmit always on screen (top bar on the laptop, bottom bar on the phone); the two control notices folded into one line once control is held. Why: PTT below the fold (L-top, P-top). M, Opus high. No radio.
3. **One mode list.** The radio's own list (the Mode row), with the sideband shown beside it, in place of Mode and Decoder mode. Why: the two lists disagree (L-top). S, Opus high. Radio to check the Mode row's side effects.
4. **Navigation.** Views grouped (Operate, Digital, Channels and memories, Log, Settings, Radio), a side list on the laptop with the scope beside the view, a bottom bar on the phone. Why: the 20-section page (§2). L: design first (Opus xhigh), then build (Opus high). Owner's choice: the groups and layout; recommend this one; if nothing is said, build it.
5. **Phone fit.** Channels as a list with an edit sheet on the phone, the panel grid in 390 px, the Restore field. Why: P-panel, P-channels, P-settings. M, Opus high.
6. **Receive and TX audio in the app.** Stream 5 played in the page with a volume control; the mic over AUDIO while keyed. Why: the first two gap rows; hearing the radio is the base of remote use. L, Opus high. Needs the radio; TX audio needs the owner there for each key-up. Owner's choice: the browser's mic prompt on first PTT; recommend yes.
7. **Direct controls for what only keys reach.** AF volume, RF gain, squelch, VFO A/B, swap, split, RIT/XIT, tuner start with TUNER_STATE shown, scan start and stop: new settings rows or STATE fields in the firmware, the protocol and the web. Why: gap rows 3-7. L, Opus high, split per control group. Needs the radio; the tuner needs a key-up, so the owner's OK.
8. **The Front panel from a model table.** Every key the model has, knob press included, keyed by model id as `CLAUDE.md` asks. Why: gap row 9. S, Opus high. Radio to confirm the PMR-171's keys.
9. **Settings rows, one control each.** A list as a select, a number as a stepper you can type in, set on change. Why: L-settings. S, Opus high.
10. **The demo from the real table.** Build the demo radio's settings from `settings.c` so it shows the 13 groups. Why: §1, last line. M, Opus high.
11. **Small finish.** S units beside dBm, DSP labels, GPS and DSP value layout, Stop sending only while sending. Why: L-top, L-dsp, L-gps, L-ft8. S, Sonnet.
12. **Look checks.** Dark mode, large text and the keyed TX panel shot at both sizes after jobs 2-5. S, Sonnet. No radio.
13. **VSWR sweep in the app.** A sweep message and a plot. Why: gap row 8. M, Opus high. It transmits: owner present. Owner's choice: wanted from the app at all; recommend after 1-12.
