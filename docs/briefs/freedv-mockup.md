# freedv-mockup: FreeDV in the mockup (its Modes list entry, its screen, its settings); the FT8 key bar as the radio draws it

Agent: pmr171-dev, Sonnet (a mockup page to a written spec). Call budget 20, hard: about 4 for reading, 9 for the edits, 3 for the checks, the last 4 for the report. Items in priority order. Written 2 Dec 2026 08:32 UTC by the coordinator. Past about 150k tokens of context with work left: commit, push, write what's left in the report, stop.

## Start

Worktree `/home/user/Work/pmr171-wt/freedv-mockup`, branch `freedv-mockup` in both repositories (main b75e3e0, fork 68a99458); you change only `docs/screen-mockup.html` and your report, nothing in the fork. Read in the mockup: `MODES` (about line 240), the mode settings table (about 270-290, `MJS8` is one entry), `vDec()` (about 390-402) and the helpers it calls (`strip`, `bigFreq`, `T`, `R`, the key bar's `drawBar`), and how `VT`/`VN` (about 625, 672) name the screens. Read `docs/reports/mode-screens.md` lines on the key bar (items 4 px apart, key to action 2 px).

## Why

FreeDV 1600 and 700D are already built into the radio's image (UHSDR's codec2 and modem); 700E is to be added (roadmap 57, `docs/coverage.md` line 41). The owner builds the radio exactly as this mockup shows, so FreeDV gets its place here first; the code job follows from it.

## What to do

1. **The Modes list:** "FreeDV" after "FM" in `MODES` (the voice modes together), so MODE's press steps LSB, USB, CW, AM, FM, FreeDV, RTTY, PSK31, FT8, JS8. Its home screen is a new FreeDV screen.
2. **The FreeDV screen** (`vFdv`, named "FreeDV" in `VT`/`VN`), built from `vDec`'s rows and sizes (14 px text, the same strip, big frequency, S label, waterfall band and key bar rows): the strip shows VFO, "FreeDV", the submode in amber ("700D"), "SYNC" in green or "no sync" dim, the clock on the right; under the waterfall band, a status line "SNR 6 dB  BER 0.02  700D" (dim when no sync); then rows of what was heard: each row the time (HH:MM), the sender's callsign from FreeDV's text channel, its SNR, newest at the top, and the latest text-channel message wrapped under the list if it holds more than the callsign. While transmitting: "TX" in red in the strip and the status line "TX  700D  mic" instead of SNR/BER. The key bar: "knob tune  ▲▼ scroll  MENU hold: apps", items drawn as `drawBar` does. Fictional callsigns starting with Q as elsewhere.
3. **FreeDV's settings** (from the Modes list with ▶, like `MJS8`): rows Submode 1600 / 700D / 700E (700D chosen), Squelch off / on, Squelch level in dB (-2 to 10), Text sent (the station's callsign, "from the phone or laptop" as JS8's notes say for text), Clip on / off (700D/700E's clipper).
4. **The FT8 key bar** in the mockup as the radio now draws it (the mode-screens report): items 4 px apart, key to action 2 px, every word kept ("knob pick", "A/B slot", "◀▶ sort", "MENU hold: apps").

## Leave alone

Every other screen and the keys: no press or hold changes anywhere (the owner). The fork. No PNGs, no photos, nothing from `vendor/` or `swd/`. Scratch files under `$CLAUDE_JOB_DIR/tmp/fdm-*`.

## Checks

The page parses: `node -e` on the script part (or the existing check, if `tools/` has one for the mockup), no console errors when each screen's draw function runs, if a headless run is at hand; say what you ran. Each new text fits 320 px at its font size (state the widths you computed for the strip and the status line).

## Report

`docs/reports/freedv-mockup.md`, at most 20 lines: each item with its commit, what you checked and how, choices you made that the spec left open, Next (the code job: what the radio needs for this screen). Branch pushed. Hand back at most 4 lines.
