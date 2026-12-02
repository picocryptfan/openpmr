# keys-review: which long presses earn their key

Written 2 Dec 2026 00:26 UTC from master `7cb2874` (`firmware/uikeys/uikeys.c` `map_main`, the mockup's `MAIN`, `docs/stock-firmware.md` key table, `docs/coverage.md`, the ui-keys, mode-key and channels-ui reports). Docs only. "Need" and "fast" are my judgment of common practice, not measured.

## Today's map (main screen)
| Key | Short (panel) | Long (panel) | Long: need, fast? | Long also reachable |
|---|---|---|---|---|
| Knob turn, ◀ ▶ | tune one step | repeat; channel mode: pick a channel to store | often, yes | - |
| Knob press / MENU (one code, 10) | next step / nothing | apps | often, no | - |
| ▲ ▼ | 10 steps | map: 100 steps; channels-ui: scan (see Findings) | scan now and then, no | web app |
| 0-9 | type kHz | 1-4: auto-call (sends) | contests, CQ: yes | A-CALL app |
| MODE | settled (press list, double: mode list, hold: sideband) | | | |
| BAND | band list | CW keyer (speed, keyer, pitch, break-in) | speed in CW: often, mid-QSO; the rest once | web app |
| BW | next filter | spectrum (span, reference, range, waterfall speed) | now and then, no | web app |
| A/B | swap | A=B | split work: often, yes | web app |
| SPLIT | split screen | CTCSS (tone, tone squelch) | FM only, once per repeater, no | a channel's tone (likely), web app |
| AF | audio panel | VFO or channel mode | channel users: often, yes | web app |
| RF | RF panel (gain, AGC, IF, squelch, preamp, ATT) | USB audio (format, levels) | once per laptop setup, no | laptop side, web app |
| R/X | RIT, XIT, off | panel titled "Repeater offset" (stock: RIT/XIT offset) | RIT offset: often, mid-QSO | web app |
| NR | NR, NB, both, off | spectrum, waterfall, both, neither | rarely, no | web app |
| DSP | DSP panel | NR and NB off | rarely: NR short reaches off | NR short |
| PA | power panel | H or L range | sometimes, fairly fast | PA panel, web app |
| TUNE | tuner on or off | tune carrier (sends) | each band or antenna, deliberate | web app |
| . | DMR settings | 5 W carrier (sends) | rare antenna check, deliberate | TUNE long |
| Power | next meter | off after 3 s | keep | - |

Weak longs: SPLIT (CTCSS), RF (USB audio), NR (display), DSP (a duplicate). BAND's is strong in CW only.

## Proposal A (recommended): one long press for "this mode's settings"
- BAND long opens the panel of the mode in use: CW keyer in CW (as today, 1 hold), "FM tones and offset" in FM (CTCSS tone, tone squelch, shift, offset: 1 hold, BAND not SPLIT), "Mic" in SSB and AM (mic gain, compression, VOX), USB audio in the data modes. Outside its mode, a panel is in SET (hold knob, turn to SET, press, turn to the row, press: 4 presses and up to about 20 detents) and the web app.
- SPLIT long: quick split (A=B, the other VFO up 1 kHz in CW and data, 5 kHz in SSB, split on). The pile-up case: fast, mid-QSO.
- RF long: attenuator steps 0, 10, 20 dB (overload: fast). USB audio moves to the data-mode panel and a SET row.
- R/X long: the RIT/XIT offset, as the stock (fixes the code's "Repeater offset" panel; the offset joins FM's panel).
- NR long: auto notch on or off (a carrier mid-QSO). The display choice becomes a "Show" row in the spectrum panel (BW long).
- DSP long: dial lock (knob, ◀ ▶ and ▲ ▼; the key line says "Locked: hold DSP"). Portable use bumps the knob; nothing else offers it.
- ▲ ▼ long: scan, as channels-ui built; the fast step goes (the knob and typed kHz cover it).
- Unchanged: knob or MENU long apps, 1-4 long auto-call, MODE, A/B long, AF long, PA long, TUNE long, `.` long, Power long. The three that send stay holds, as today; none is added.
- Weighed, no key: memory store (channel mode: hold ◀ ▶, MENU names it), AGC (RF panel row 2), preamp (RF panel), VOX (Mic panel), keyer speed (CW panel row 1), dual watch (not built), power (PA long and panel).

## Proposal B: keep the stock's BAND and SPLIT longs
A minus its first two lines: BAND long stays CW keyer in every mode, SPLIT long stays CTCSS, the repeater offset joins the CTCSS panel. Smaller, closer to the stock, but CTCSS keeps a key for a rare FM job and quick split gets none.

## Case labels
The docs don't record which long functions are printed on the case; the stock table gives every key one. If BAND carries "CW", A keeps it true in CW. If SPLIT carries "CTCSS", A makes it wrong; the key line names the new job for 5 s (or always, SET "Key labels").

## Cost (one job, Opus high, about 45 calls)
- `firmware/uikeys/uikeys.h`, `uikeys.c`: actions MODE_PANEL, QSPLIT, ATT_STEP, NOTCH, LOCK; panels FM and Mic, an RIT offset panel, a "Show" row in Spectrum; lock flag in `uk_state_t` gating knob and arrows; map rows. About 120 lines.
- `test_uikeys`: main-map rows for the changed keys, BAND long per mode, lock gating. About 80 lines.
- `firmware/uiapps/uiapps.c`: SET rows opening CW keyer, FM, Mic, USB audio; quick split offset row (a config id). About 30 lines.
- Fork `pmr171_uikeys_glue.c`: attenuator, notch, quick split, panel by mode; settle ▲ ▼ long with the chanui glue. About 80 lines.
- `docs/screen-mockup.html` `MAIN` labels and `POP` entries (about 25 lines); panelsim scenes and pictures for the new panels.
- B alone: about half of each.

## Findings
- ▲ ▼ long: `map_main` gives TUNE100, channels-ui says long UP/DOWN scans in both modes. Which wins in the fork is not traced (medium).
- R/X long opens `UK_P_RIT`, titled "Repeater offset" (shift, offset); the stock and the ui-keys report say RIT/XIT offset (high: read in the code).
- MENU and the knob press are one code (10), so their longs can't differ (ui-keys report).

## Questions for the owner
1. Which keys have a long function printed on the case? Recommend: a photo of the key area; with none, A.
2. Variant A or B? Recommend A.
3. Quick split offsets 1 kHz (CW, data) and 5 kHz (SSB), set in SET? Recommend yes.
4. ▲ ▼ long: scan rather than the stock's fast step? Recommend scan.
5. Dial lock: knob and arrows only, other keys live? Recommend yes.

## Next
The coordinator briefs A (or B) as one job from the Cost list.
