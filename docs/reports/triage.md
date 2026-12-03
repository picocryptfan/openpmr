# triage: report

Brief `docs/briefs/triage.md`. Branch `triage`, docs only. Commits: next-jobs list (two commits), unrecorded decisions written down, Decisions moved (fb77836).

## The eight jobs (full list: `docs/next-jobs.md`, 55 lines)

1. Native app design (roadmap 52-54): toolkit with reasons; small.
2. Tuner trace and host core (25): the stock's auto trigger on SWR; small to medium.
3. Passband filters, receive EQ, TX EQ and compressor as host cores (15, 27); medium.
4. Spectral NR, NB counter, manual notch on host with recorded noise (14); medium to large.
5. Data modes with our own ARQ (61); large.
6. Open Repeater import, QSL and contest logger in the web app (47, 81, 82); medium.
7. SSTV and WeFax host modems (66, 78); medium each.
8. Satellite Doppler from GPS time and TLE (63); small to medium.

Status of the list is from the roadmap text and report names; I did not open each report, so "built" lines are as the roadmap says.

## STATUS.md

- Words: 3,559 before, 2,476 after (under 2,500).
- Decisions in force: all 15 lines moved word for word to `docs/status-archive.md` (heading "Moved 3 Dec 2026 ... (triage, Decisions in force: recorded elsewhere)"); each first 60 characters found there (checked, 15 of 15). One pointer line stays under the heading, naming the docs.
- Recorded already: TX lock and range settings, agents, base on UHSDR (`CLAUDE.md`); submodules, repositories (`docs/working.md`); holds, scan, channels, dial lock, display key (`docs/keys-plan.md`); RX filter model default, 0x54 (`docs/reports/settings-link.md`); SWR trip default and RTS PTT (`docs/reports/tx-protect.md`, `usb-glue.md`); T9 space (`docs/reports/t9-text-2.md`).
- New lines written: `docs/screen-plan.md` end ("Owner's answers on text size and the main screen"); `docs/working.md` end ("Standing answers": fork Makefile, no image W, no Hamlib report upstream); `docs/link-plan.md` end (plain JS rule, USB accept prompt); `docs/roadmap.md` item 12 (no import of the stock's other settings) and item 20 (the three TX widenings as taken).

## Judgement calls to check

- The 27 Nov "one agent at a time" line is superseded by `CLAUDE.md` (more than one agent when it speeds the work); moved as history.
- The 23:06 line was recorded in pieces across the roadmap, `tx-protect`, `link-plan` and `protocol.md`; I did not re-read every piece against the line, only searched for each.
- The "untraced second TX interlock" in line 4 is in `docs/hardware-reference.md` only by a nearby sentence; not verified word for word.

## Left over 2,500

Nothing: STATUS is at 2,476. Pick up here and Waiting on me were not touched; trimming them would give more room.
