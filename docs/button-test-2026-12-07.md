# Button test, 7 Dec 2026: every key, press and hold

Run by the owner (presses) and the coordinator (reads). Source: the key table in `firmware/uikeys/uikeys.c` (`map_main`, lines 15-38), the stock codes in `firmware/keys/keys_map.c`, `docs/keys-plan.md`, `docs/reports/hold-trace.md`. Image: whatever is on the radio (test.6 at the last pass). Nothing is written to the radio.

## How it runs

- The owner presses one key at a time and says what the radio did. The coordinator then reads, once and with no halt and no write: `~/Work/.venv/bin/python tools/swd/run.py key-code ELF` (`docs/device-runs.md`, row `key-code`: the last key event as short or long, its code and name, the event count, every code seen). ELF is the build on the radio. Magic `0x4B455953` missing (exit 3) means this image has no key log: then the owner's words are the only record and the "Code seen" column stays empty. If the event count has not moved after a press, read again (the block is cached).
- A hold counts from 1.5 s (`long_ms` 1500, debounce 20 ms). Hold about 2 s, then let go. ▲ ▼ repeat each 200 ms while held after that (`keys_default_timing`).
- Sound stays muted: turn the volume to 0 first (the AF hold also mutes, and the next AF hold puts the volume back, so do it last). Nothing is keyed: rows marked "skip: TX" are not pressed unless the owner approves that key-up there and then, into the antenna (`docs/test-pass-2026-12-06.md` T-rows).
- Where the keys live (stock codes, `docs/hardware-reference.md`): the face matrix has RF 0, PA 1, DSP 2, R/X 5, right 6, left 7, AF 8, SPLIT 9, MENU 10, A/B 12, MODE 15, up 17, down 18, `.` 29; BW 4 is on it too; NR 11 and TUNE 14 are named from the mic's `#` and `*` (likely, not yet seen from the face). BAND (3) has its own pin (PB2), and the hand mic's A also sends it. NUM (digits, codes 19-28, 0 is 19) exists only on the hand mic's pad (MH-48). DOT (29) is a face key named from the owner's taps of 1 Dec. SPLIT, BAND and DOT are not in the labels the brief lists for the face: the owner says on the day which key each is. Knob press shares code 10 with MENU (or is 30: unnamed).
- Code 16 is the power key (PC8, a candidate only) and code 30 is unnamed.

## Main screen

| Key | Press or hold | Should happen | Code | What the radio did | Code seen |
|---|---|---|---|---|---|
| Knob | turn | tunes one step (channel mode: next channel) | none (encoder) | | |
| Knob | press | next tuning step | 10 or 30 | | |
| Knob | hold | the apps list | 10 or 30 | | |
| MENU | press | nothing here (code 10 is the knob press, so it steps like the knob; check) | 10 | | |
| MENU | hold | the apps list | 10 | | |
| up | press | tune 10 steps up | 17 | | |
| up | hold | keeps stepping up while held | 17 | | |
| down | press | tune 10 steps down | 18 | | |
| down | hold | keeps stepping down while held | 18 | | |
| left | press | one tuning step down | 7 | | |
| left | hold | scan down; any key stops it | 7 | | |
| right | press | one tuning step up | 6 | | |
| right | hold | scan up; any key stops it | 6 | | |
| NUM (mic digit) | press | opens frequency entry with the digit | 19-28 | | |
| NUM (mic digit) | hold | auto-call, sends: skip: TX | 19-28 | skip: TX | |
| MODE | press | the Modes list | 15 | | |
| MODE | hold | the settings page of the mode in use | 15 | | |
| BAND | press | the band list | 3 | | |
| BAND | hold | channel mode | 3 | | |
| BW | press | next filter | 4 | | |
| BW | hold | the Spectrum panel (span, range, waterfall) | 4 | | |
| A/B | press | swap A and B | 12 | | |
| A/B | hold | copy A to B | 12 | | |
| SPLIT | press | the Split panel | 9 | | |
| SPLIT | hold | the CTCSS panel | 9 | | |
| AF | press | the Audio panel | 8 | | |
| AF | hold | mute on or off (do last) | 8 | | |
| RF | press | the RF and IF panel | 0 | | |
| RF | hold | the USB audio panel | 0 | | |
| R/X | press | RIT on or off | 5 | | |
| R/X | hold | the RIT panel | 5 | | |
| NR | press | noise reduction on or off | 11 | | |
| NR | hold | the Display panel | 11 | | |
| DSP | press | the DSP panel | 2 | | |
| DSP | hold | noise reduction off | 2 | | |
| PA | press | the power panel | 1 | | |
| PA | hold | the power range (H or L) | 1 | | |
| TUNE | press | tuner on or off, may start a tune cycle: skip: TX | 14 | skip: TX | |
| TUNE | hold | tune carrier: skip: TX | 14 | skip: TX | |
| DOT | press | the DMR message (a message only in this image) | 29 | | |
| DOT | hold | carrier: skip: TX | 29 | skip: TX | |
| Power | press | next meter (S-unit, dBm, volts); known fault, see below | 16 | | |
| Power | hold | switches off: last row, with the owner's word | 16 | | |

## Inside the band list (BAND press) and a panel (any of the panels above)

| Key | Press or hold | Should happen | Code | What the radio did | Code seen |
|---|---|---|---|---|---|
| Band list: knob turn, up, down, left, right | press | moves the row | none, 17, 18, 7, 6 | | |
| Band list: knob press or MENU | press | goes to the band, closes | 10 | | |
| Band list: BAND | press | closes, no change | 3 | | |
| Band list: any other key (say AF) | press | closes the list; check whether the key then acts | 8 | | |
| Panel: knob turn, left, right | press | changes the row's value | none, 7, 6 | | |
| Panel: up, down | press | moves to the row above or below | 17, 18 | | |
| Panel: knob press or MENU | press | closes | 10 | | |
| Panel: the panel's own key (AF in Audio) | press | closes | 8 | | |
| Panel: any other key (say PA in Audio) | press | closes it; check whether PA then opens | 1 | | |
| Modes list: turn, up, down | press | moves the row | none, 17, 18 | | |
| Modes list: right | press | opens that mode's own panel | 6 | | |
| Modes list: MODE | press | closes | 15 | | |
| Settings (UHSDR's menu, opened from the apps list): up, down, knob | press | move and change as before | 17, 18, none | | |
| Settings: MENU | press | goes back one level (UHSDR's own job) | 10 | | |

## Known faults to look at

- A short press of the power key does nothing (the owner, 7 Dec, item 12 of `docs/test-pass-2026-12-06.md`). In the sources: `uk_key_of_code` (`firmware/uikeys/uikeys.c`, line 162) has no case for code 16, so the key table's entry `[UK_PWR]` (meter on press, off on hold) is never reached from a key, and `uk_route` drops the code. `key-code` should still show 16 as seen: if it does, the key reaches the driver and the gap is the map; if not, the line itself (PC8) is the question.
- The knob press and MENU share code 10, so the table's MENU entry (`[UK_MENU]`) is unreachable from a key: both act as the knob.
- Codes 11 (NR) and 14 (TUNE) are named from the mic's `#` and `*`: confirm the face keys send them.
- Code 30 has no name or job: note it if any key shows it.
