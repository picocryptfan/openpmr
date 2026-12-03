# pmr171-open-source status

Read at the start of every session, so keep it under about 2,500 words. Sessions read Session handoff, Pick up here and Waiting on me; other sections only when a task needs them.

## Session handoff (permanent: keep this section, add to it, never drop a step without me)

Every session, before anything else:

1. Pull the guides (`CORE.md` and this project's `CLAUDE.md` are loaded already). Read this file's Session handoff, Pick up here and Waiting on me, nothing more; read other sections and guides only when a task needs them.
2. Check the decision index (`ORG.md` §3) and fold anything new into this file. Then move the date below.
3. Pull requests: none; job branches merge locally (`CLAUDE.md`, Merges).
4. Check what's running: agents, builds, and both repositories' branches (`git -C uhsdr log --oneline -3`). After a stop (a usage limit, an outage, a crash): `master` and the fork's `pmr171` against origin (a merge not pushed gets `build/merge-check.sh` again, then the push); each Running job's worktree (`git status -s`, `git diff --stat`) and its report draft's Next. Resume that job from its Next, never from the brief's start (GUIDE §4, Git).
5. Check the usage limits (`RESOURCES.md` §2) and add a line under Usage.
6. Tell me what's next and what's waiting on me.
7. At each status commit, keep the time of my last message in Pick up here.

At the end of a session: rewrite "Pick up here", update the queue and Waiting on me, keep this section, commit.

Lessons every session needs (one line each; add, don't remove):

- Worktrees go only through `~/claude-guides/claude-working-guide/tools/wt-clean.sh` (GUIDE §4, Git), never `git worktree remove` by hand: this session removed the expander-bus, rx-switch and synth worktrees by hand after their merges (all pushed and merged, nothing lost).
- This machine is shared with another project's builds: `tools/build-uhsdr.sh` waits while the load is at half the threads or more, under 4 GB is free, or another build of ours runs (at most 20 min, exit 3), and builds at low priority; a wait for zero other builds starved behind the other project's steady -j2 builds. Stop a run by its pid, never `pkill -f` (it matched the calling shell, 28 Nov 2026).
- The unit's calibration is in an I2C serial EEPROM, not in the flash backup (`docs/reports/calib-format.md`). Our firmware never writes it (UHSDR's EEPROM detection writes test patterns), and the stock's copy is saved over SWD before any full-firmware run.
- Stock flash use (from the SWD backup): sector 0 bootloader, 1-9 app (`0x08020000`-`0x08133480`), 10-13 erased, 14-15 config and calibration (`0x081C0000` on). Our firmware never erases or writes sectors 0, 14 or 15.
- The stock app is linked at `0x08020000` behind Guohetec's own bootloader; upstream UHSDR H7 links at `0x08060000`. Anything flashed must match the bootloader actually on the radio.

Last pull request merged: none

Outside decisions read to: 27 Nov 2026

## Pick up here (29 Nov 2026)

My last message: about 22:10 UTC 2 Dec 2026: "And when will we be able to flash it via USB?" (Queue). The lines before it are in docs/status-archive.md.
Master: 3317bff pushed after merge check 11 passed (23:55 UTC 2 Dec, docs only). Local, unpushed: the status-trim-4 merge (bedb5ce, 4,496 to 3,645 words), the roadmap's TX bound line (e29c25f), `docs/working.md`'s wt-clean order (f244b0f); they go up with the next merge check. Image AA unchanged (`build/flash/rx-96ead058-m501feac-aa.elf`, stick file `build/flash/FW-NEW-aa.bin`): merge check 10, master 501feac, fork 96ead058; image Z is on the radio.

Running: from 00:33 UTC, `crypt-core` (Opus high: Monocypher, `firmware/crypt/`, `test_crypt`; hop-crypt's job 1). Merged locally, not pushed: `swr-sweep` (fork 5d7ae9d7, main dc283f3; sweep engine and live mode through txpolicy and the scan flag, `test_swrsweep` 65; Next: its three scenes, the key bar's "sweep: off", the range setter, the apps' part), `hop-crypt` (2f0494d) and `ui-tidy` (fork 6966eff6, main 1f96317: ▶ ▲▼ in the font, the preset code and MODE Key List row out, id 553 reserved; Next: the linked screen's last line is cut, and whether the Modes list's ticks mean anything). Merge check 12 started 00:34 UTC on 064cbb5 and fork 5d7ae9d7; on a pass push both trunks; crypt-core merges after with its own check.

Waiting on the owner: image AA's OK and route (stick or SWD); a time for device test 1; the Image Z checks; a `/usage` reading (Waiting on me).

Next jobs: after device test 1: the usb-cable fork job and `web/dfu.js`. After AA: flash, `diag`, the WSPR timing run. wt-clean ran 3 Dec 00:05 UTC: 37 worktrees gone (17 fork, 20 main); the fork worktrees of panel-diag, rx-panel-dma and spi-speed went with their main ones (all commits on the remote; anything uncommitted in them is gone); the tool now keeps a worktree holding another repository's (guides 896b6b4).

## Waiting on me
- Image AA (built 23:27 UTC 2 Dec, merge check 10 passed): your OK to put it on, and the route. By USB stick (recommended; FAT32, 8 GB or less, `build/flash/FW-NEW-aa.bin` copied to it as `FW-NEW.bin`; the first stick run, the update key BAND or Power to find out; SWD as the net) or by SWD as before (`restore-all --write`, then AA). If you say nothing, I ask for the SWD OK. On AA: MODE press and hold, DIGI, the dim tuning line, the edge labels against a known signal, WSPR on 30 m (10.1387 MHz) for a few slots for the timing read.

- USB-C update, device test 1 (about 15 min, you there): your OK for a possible key-up, with a dummy load on the antenna socket. The chip's own updater may set PA9 high, likely the VHF/UHF TX enable. I read two words over SWD, put the radio in the updater (a RAM word and a reset, no flash write), check the laptop sees it, read PA9, and reset back. Say when.
- A stray fork branch an agent pushed by mistake, `pmr171-birdies` (the same commit as `birdies`, c3f4ceb7, nothing else on it). Your word to delete it, then in `~/Work/pmr171-open-source/uhsdr`: `git push origin --delete pmr171-birdies`.
- Image Z is on the radio (20:48 UTC 2 Dec). Try the checks from my reply of 2 Dec 17:35 UTC (scan hold ◀▶, mode settings from the Modes list with ▶, BAND hold channels, the mode screens' top strip, SET page rows and scroll, popups, waterfall and amber mark, 2 m FM audio). Then change the band, power off with Power, power on, and say whether the band kept; tell me when you're done so I can read `diag`. Also a `/usage` reading (session and weekly percentages).

1. Tell me when the radio is set up (you're setting it up; 29 Nov 2026: I can then use it 24/7): on its battery, stock firmware, ST-Link on `P6` to the PC with its 3V3 wire as a sense line only, and the radio's USB-C to the PC. The first run needs no hands and only reads (`docs/briefs/device-run-1.md`: the guards, the stock's RAM, the calibration copy, the app's hash, the TX-side pins in receive). Then about an hour with you at the radio for steps 6-39 (audio, tuning, keys; `docs/device-runs.md`), at a time you pick, starting with the USB CAT status read while you watch the TX indicator. Default: nothing touches the radio until you say it's ready.
2. Board photos, next time the radio is open (four received 28 Nov 2026: the MCU and `P6`, the DSP and ADDAC corner, the straps and expander block, and the whole top side; six on 30 Nov 2026: the top side again, the TX filter bank, the DMR module and its chips, the third read as a BK4819 from a later shot; findings in `docs/hardware-reference.md`. Still wanted, sharp and square-on, one chip per shot: the RX, ADDAC, LAN, LO and TX_BASE chips, the expander block's markings, the big QFN on the board's edge, the back of the board and the RF/PA board): both sides of the main board, close enough to read the chip markings, saved to `~/Work/pmr171-re/vendor/board-photos/` (local, never committed). Default: chips from the stock image only (roadmap item 2), slower and less certain.
4. A `/usage` reading after the session reset (about 20:19 UTC 29 Nov), with the weekly percentage. The last one, 15% used at 16:59 UTC with 3h20 left, allows two agents at a time.
5. TX tests: on your resonant antenna through the ATU, no dummy load (29 Nov 2026), with you there, you keying PTT by hand at the lowest power on a frequency you pick, my OK asked for each key-up, the stock firmware first; the VHF and UHF reads need an antenna for those bands too, or they're skipped. Our own firmware's first key-up comes after its filter relays are checked against the stock's over SWD in receive on the same frequencies, at the lowest power, for a second or two. The SWR sweep (merged 3 Dec) adds its own test, `docs/reports/swr-sweep.md` (20 m and 40 m at the lowest step, you there for each key-up); it needs a TX image, not AA.
12. Try the web app's demo when you like: in desktop Chrome or Edge open `file:///home/user/Work/pmr171-open-source/web/index.html`, click Try the demo, then Ask for control, then Allow on the demo radio's screen; tune, hold PTT. Tell me what's wrong or missing. Don't use Connect radio yet (it needs `oproto-usb` on the radio). New: under the scope, Read memories, Edit one and save it, Export CSV, then import it with a row changed to a bad mode. Also the CW view: type a line and Send (the demo sends it back at the set speed), and the Koch trainer, which needs no radio. If you have two minutes, the `file://` test in `docs/link-plan.md` (desktop Chrome, no radio) settles the USB-stick route for the web app. New (30 Nov 2026): the Channels view in the demo: connect, ask for and accept control, then press Read channels; try an edit, a move and a CSV export.
13. ST's two PDFs for the H743's flash facts (what a read of a torn word does, erase and program times, endurance): the permission check refused the reviewer's download from st.com. To give them: in a browser, get RM0433 (the STM32H742/743/750/753 reference manual) and the STM32H743VI datasheet from st.com, and save both in `~/Work/pmr171-docs/` (not a repository). If you do nothing: `chanstore-fix` builds fixes that hold whatever the chip does, and those facts wait for a device run to measure them.
18. JS8 free text (30 Nov 2026): JS8Call's word list is 4.0 MB, twice the radio's flash. I recommend the radio keeps the most common words in about 150 KB and the phone or laptop app keeps the full list. If you say nothing, that's what's built.
20. The SWR trip's lowest setting (asked 06:52 UTC 30 Nov 2026): today 1 means off, from the panel and the link. I recommend no off at all, lowest 2; if you say nothing, `settings-fixes` does that. Say "keep off" to keep 1 as off.
21. The Bluetooth mic PTT (asked 08:02 UTC 30 Nov 2026): any phone paired with the radio can send the mic's PTT bytes through the module and key TX (TX Lock, the range and the SWR trip still hold). I recommend the radio asks you to accept the first mic PTT after each Bluetooth connection, one press on the radio; `link-fixes` builds that. Say "no prompt" to key at once as the stock does. If you say nothing, the prompt stays.
22. Hopping and encryption, three questions from the design (`docs/reports/hop-crypt.md`, asked 3 Dec 2026 00:12 UTC): (a) on-air tests need a second of our radios or a receiver (an SDR) listening while ours sends into a dummy load; I recommend an SDR now; if you say nothing, the on-air jobs stop at host tests. (b) Keys never sent back to the apps (re-enter the passphrase to restore); I recommend yes; if you say nothing, write-only. (c) Hopping in the stock's order, to work with stock radios: only if you have a stock radio to hop with; if you say nothing, it stays last.

## Decisions in force

- 2 Dec 2026, the owner (about 06:15-06:40 UTC, on image U): each mode's settings reached as the CW keyer is (Modes list, ▶); no image W, the next flash is X; the mode screens keep the mockup's top strip (mode, width, time and the rest) at the larger text size.
- 2 Dec 2026, the owner (about 03:34-03:52 UTC): the frequency stays its size and the rest of the text grows to the mockup's ratio; the top area may grow past 25% for readable text; no line under the top area; each key's hold fits its label ("No button says its second use"); ◀ ▶ scan down and up, with scan settings; channels saved on the radio; ▲ ▼ hold repeats; dial lock locks the knob and arrows only; the display key steps spectrum 1/3, 2/5, 1/2, waterfall only, spectrum only. The key questions were unparked by these answers (they had been parked at 03:27).
- 2 Dec 2026, the owner (about 04:05 UTC): dial lock held off; ◀ ▶ press one step, hold scan; BAND hold the channels; AF hold mute, "as long as we know how to access the cw settings" (Modes list, CW, ▶; SET's CW keyer row; the web app); "Besides what I said or explicitly agreed to let's not change any more of the long button presses now." ▲ ▼ hold repeats; NR hold stays the display key (the five layouts, keys job 2). No break between spectrum and waterfall, as the mockup; no orange line above the spectrum.
- 27 Nov 2026, handoff: base on UHSDR, no region lock, no out-of-band check, no model lock; the untraced second TX interlock stays until it's understood. Superseded in part (27 Nov 2026, by the user's opt-in lock settings below).
- 27 Nov 2026, the user: "having the tx lock and region locks in the settings for people to turn on themselves". TX lock and region lock are settings, off by default, each user's own choice. TX is always bounded by what the filters and PA cover; that bound is not a setting. No model lock.
- 30 Nov 2026 04:27 UTC, the user: "you can use more agents" (several in parallel; the limits are still unread: a `/usage` reading once a day, RESOURCES.md §2), and "You should be able to edit your own files" (an agent may redo a refused edit of its own files, CORE §4.4). T9 gets a space in every mode and everyday English words beside the radio ones (`t9-text-2`).
- 27 Nov 2026, session: the UHSDR fork is its own repository (`uhsdr/`, branch `pmr171`); the fork's Makefile points at this repo's `firmware/` modules instead of copying them.

- 27 Nov 2026, the user: "for now you work non stop one agent at a time." Jobs run back to back, one agent at a time; this also answers the rank question.
- 29 Nov 2026, the user: "yes" to libraries as submodules. Open-source libraries may come in unchanged as git submodules, licences kept (ft8_lib, MIT, for FT8 and FT4; vp-digi is no longer needed, our `firmware/packet` covers APRS), pinned to a release commit, built from their source by us; never prebuilt binaries, and no other project's code copied into our files.
- 29 Nov 2026 22:58 UTC, the user: the radio shows PMR-171, so the receive filter model defaults to 6 from the model table (`settings-link` item 4).
- 29 Nov 2026 22:58 UTC, the user, on CAT 0x54: "yes, i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application". 0x54 sets the region setting from PC software; the filter and PA bound stays. Every menu setting and every key is reachable from the web app over the open protocol, listed from the radio's own menu (`settings-proto`, `settings-link`).
- 29 Nov 2026 23:06 UTC, the user, on my questions: no Hamlib report upstream. No dummy load: asked why, told that a filter set too high lets harmonics out (no harm to the radio, interference to others) and one set too low reflects power into the PA (harm a load doesn't prevent), so our relays are checked against the stock's over SWD before our first key-up. `tx-protect`'s defaults, with "use the stock firmwares settings": the stock's protect and tuner settings stay as settings (VSWR-THRESHOLD, TOT-TIMER, VSWR-TUNER), and "the stock firmware lets you adjust when the tuner triggers automatically based on swr" goes to the tuner job (roadmap 25); the SWR trip's default is Waiting item 8. The web app first, "if it will be easy to port our work over to an app in the future": its logic stays in plain JS files with no page code mixed in, so an Android or desktop app wraps the same files. The read-only SPI flash copy: yes. No iPhone app. Flight and boat tracking count toward done, "at a later date" (roadmap 85); internet radio and weather stay outside. Remote: an OK on the radio for each new device, plus a pairing mode "so if you disconnect while away you can still reconnect from the same device" (roadmap 55); Tailscale can only run on a home device in front of the radio's LAN page. The USB accept prompt on each connect stays; it doesn't touch remote pairing. RTS PTT: asked why a setting; it gets an on/off setting, default on, unless the user says no (`oproto-fix`).
- 29 Nov 2026 23:26 UTC, the user: the SWR trip defaults to 3, with the setting to make it lower. As built: VSWR-THRESHOLD has the stock's range (OFF, 2-10), defaults to 3, and an old store's OFF becomes 3 once. RTS PTT, left to my call ("do what you recommend if you think its not needed or dangerous"): UHSDR's own menu item PTT via virtual RTS already exists, off by default as UHSDR ships it (the stock has the same item; its default isn't traced), with the open rule guarding it when on. It stays that way, nothing to build; this replaces my 23:06 "default on", which I wrote before finding the item.
- 29 Nov 2026 about 23:45 UTC, the user: no import of the stock's other settings from the serial EEPROM; only the calibration is imported. The improvements over the stock's filters, noise tools and audio are roadmap 14, 15 and 27's Improved notes (23:47).
- 30 Nov 2026, the owner ("Figure it out", on the three TX widenings): 330-480 MHz becomes one row and 118-174 MHz replaces 144-148; 54-70 MHz stays out until the TX-drive job sets its power there (the coordinator's recommendation, taken).

## Parked

- Dial lock (the owner, 04:05 UTC 2 Dec 2026: "let's hold off"), and the key plan's other hold changes (quick split, attenuator, auto notch, DSP notch off, the R/X offset panel): no more hold changes until the owner raises them.
- To refine before release, with the hold changes above (the owner, 06:49 UTC 2 Dec 2026: "I'm not worried about the blockiness for now. Put it with the long press button mapping for refining before release"): the blocky zoomed waterfall band on the CW, RTTY and PSK screens.
- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue

- USB updates (the owner, 2 Dec 2026 about 22:10 UTC: "And when will we be able to flash it via USB?"). Stick (USB-A, `FW-NEW.bin`, `tools/make-update.py`, `docs/install.md`): built, never run on the radio; proposed as the way image AA goes on, SWD as the net. Cable (USB-C): usb-cable's design merged locally (d4704ba, `docs/reports/usb-cable.md`): the chip's ROM updater from the web app over WebUSB, sectors 1-9 only, vectors last, read-back; rollback by a read-back copy kept by the web app. Device test 1 decides it (Waiting on me); then a fork job (SET row, command, confirm, the 0x99 reset) and a web job (`web/dfu.js`).
- SWR sweep live mode (roadmap 26), owed from the keys job 2 line (archived 2 Dec: keys-1, keys-1b, layouts, chan-list and mockup-chan merged).

- Mic key light (the owner, 1 Dec 2026 03:58 UTC: the hand mic's button light is dim, "It was always dim" on the stock too): no job of its own; a look at what feeds the mic jack's supply during the next stock trace that passes it.


- Findings so far, one line per job: `docs/findings.md` (read the line a task needs).
- Owed from `image-review` (`docs/reports/image-review.md`): at first boot of the normal image, confirm the fan on PG12; AUTO-SLEEP id 177 now counts 10 s a unit; a dead expander bus leaves FM's close retrying with TX refused; an off-and-on inside one 10 ms link tick can be missed (VOX stays locked).
- Open: the 145 NFM step to repeat at the next tune run (read 154.000 MHz, maybe set by accident); the mode byte read 05 at the 145 SSB step; the A/B byte didn't change under B; the word that changes with no key held (`watch-row`); the clicking during the holds: `hold-trace` points to the digit 3 or 5 long press's timed sequence; whether it keys TX, and the BAND hold, are not traced (its Next).
- Owed: start B on Z: after the owner's band change and power-off and on (Waiting on me), `diag` at 30 s or later: Flash_Init 0, no store failure, the band kept.
- Open (detail in docs/status-archive.md, 2 Dec): whether VHF FM audio comes from the BK4819 (the APRS glue taps UHSDR's FM audio at 48 kHz before the squelch mute).

The one numbered list is `docs/roadmap.md`. The 37 stock gaps are its item 23.

## Routines and reminders

None. Lives only in this session: the `tx-review` and `serial-glue` agents.

## Usage

Limits: the user, about 18:30 UTC 27 Nov 2026, "usage is good". The 5-hour limit was reached about 19:56 UTC 27 Nov 2026, resets 22:40 UTC. Read as allowed then. Rank 1 since 29 Nov 2026, but no reading since 27 Nov and a fresh `/login` on 29 Nov, so one agent at a time until a `/usage` reading. Reading, the owner, 16:59 UTC 29 Nov 2026: "15% used and 3h20 left for reset", read as the 5-hour limit, 15% used, resetting about 20:19 UTC (16:19 Halifax); the weekly share not given. Allowed, rank 1: two agents at a time where they don't share files or builds. Before that no reading; the owner paused the session 03:17-04:02 UTC 28 Nov 2026 (23:17-00:02 Halifax).
- 2 Dec 2026 to 11:45 UTC: 50 jobs, 1,488 requests, 20.3M price-weighted (the coordinator not counted). Each job's line is in `docs/usage-log.md`; new ones go there, and this line keeps the day's total.
