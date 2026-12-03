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

## Pick up here (3 Dec 2026 22:09 UTC)

My last message: about 22:05 UTC 3 Dec 2026: "you crashed." (the session crashed about 19:00 UTC and restarted near 22:00; its two waiters and the runners of pf2-fix-2 and usb-entry died; review-pf2b and dfu-web-3 restarted from their transcripts). Before it, about 16:20 UTC: "reboot done" (after the SET freeze). Before it, about 16:08 UTC: "Also please remove the apps from the app screen we won't carry over from stock. Also i went into the setting page and it froze the radio".

Pushed: master 1a251eb5 (plus docs) and fork f049ff69 after merge check 35 (pass 18:34 UTC). Check 34 failed on three things, fixed in 618a861d (pinmap tracker learns VLDR/VSTR; boardchips expects parity-fix's clocks), 512ce800 and 1a251eb5 (panelsim key stubs; a wait moves the sim's clock) and f049ff69 (OVI40 warning). build-twice is a release step, not run for an SWD image.

Image AB = master 1a251eb5 / fork f049ff69: rx-bandsel (expander 2 at 0x1848 in receive), set-hang (SET freeze fixed, Q-CHAT and MESSAGE off, 15 apps to 13), panel-speed, parity-fix (PLL2/3 medium VCO, latency 3, SPI kernel 64 MHz, shorter waits), band-check and the feature branches of check 34. Offered to the owner, by SWD only on their OK, with the stock restore tested first. After it: SWD `diag` at 14.074 (expander 2 should read 0x1848) and parity-radio's read-only rows A-D.

Branches waiting:
- `parity-fix-2` (autosave, inline channel erase with a 3-try cap, one-pass save table, autosave skips page transfers): held. pf2-fix-2 done: the store test never hung (its power-loss cases take about 3 min each), and the new table test caught a stale-table bug, fixed. review-pf2b (Opus xhigh) running: the table, the erase cap, the autosave skip and Oproto_Poll's per-call work; then image AC.
- `dfu-web` (web/dfu.js, reviewed: 5 fixed; dfu-web-2 done, 202/202 web tests: good backup kept, restart, rollback). dfu-web-3 running: a write leaves sectors 1-9 equal to the file, 3 backups per radio, the button that sends FW_UPDATE. Open: a two-bank layout string is refused (device test 1 reads the real one).
- `usb-entry` (SET row and FW_UPDATE 0xB6, confirm on the radio, `0x99` reset into the ROM updater): host tests pass, but firmware-pmr171 fails to build (bool order: conflicting types in the uikeys and uiapps glue) and panelsim 2/41. usb-entry-2 (Opus high) fixing it.

Next: merge check 36 with dfu-web (and usb-entry when back); a web job for the backup keep, the restart button and the command button; band-check item 2 (blend boxes); the datac DATAC0 offset; protocol.md FT8_STATE modes 7 and 8; flash-trim-3; old worktrees by wt-clean.sh (band-check's 229 MB build/panelsim goes with its worktree).

## Waiting on me
- Image AB by ST-Link (asked 3 Dec 2026 18:37 UTC): your OK in the thread, the radio on its battery and the ST-Link on `P6` as before. I run the tested stock restore check, write AB (`build/flash/rx-f049ff69-m1a251eb5-ab.elf`, receive only) to sectors 1-9, read it back and check sectors 0, 14 and 15 are untouched, then read `diag`. If you say nothing, AA stays on the radio.
- Receive on HF, on AB once it's on (asked 3 Dec 2026 16:20 UTC): at 14.074 USB, take the antenna off and on (the noise floor should move with it); FM 162.400-162.550 MHz weather radio (silent too fits the cause being fixed); CHU on 7.850 or 14.670 MHz USB; does the stock hear stations on that antenna, and does it show the drifting birdies?
- Read-only ST-Link reads while you're using the radio (asked 3 Dec 2026 16:22 UTC): if you say nothing, none while you're on it.
- The stick test, Beta 1's gate (3 Dec): image AA by USB stick, then the stock V3.7.6 `FW-NEW.bin` (1,134,380 bytes, clear of sectors 14 and 15) by stick, then AA again, SWD as the net, sectors 0, 14, 15 and the serial EEPROM read after each. Needs your OK for both files and you there. Image AA (built 23:27 UTC 2 Dec, merge check 10 passed): your OK to put it on, and the route. By USB stick (recommended; FAT32, 8 GB or less, `build/flash/FW-NEW-aa.bin` copied to it as `FW-NEW.bin`; the first stick run, the update key BAND or Power to find out; SWD as the net) or by SWD as before (`restore-all --write`, then AA). If you say nothing, I ask for the SWD OK. On AA: MODE press and hold, DIGI, the dim tuning line, the edge labels against a known signal, WSPR on 30 m (10.1387 MHz) for a few slots for the timing read.

- USB-C update, device test 1 (about 15 min, you there): your OK for a possible key-up, with a dummy load on the antenna socket. The chip's own updater may set PA9 high, likely the VHF/UHF TX enable. I read two words over SWD, put the radio in the updater (a RAM word and a reset, no flash write), check the laptop sees it, read PA9, and reset back. Say when.
- A stray fork branch an agent pushed by mistake, `pmr171-birdies` (the same commit as `birdies`, c3f4ceb7, nothing else on it). Your word to delete it, then in `~/Work/pmr171-open-source/uhsdr`: `git push origin --delete pmr171-birdies`.
- Image Z is on the radio (20:48 UTC 2 Dec). Try the checks from my reply of 2 Dec 17:35 UTC (scan hold ◀▶, mode settings from the Modes list with ▶, BAND hold channels, the mode screens' top strip, SET page rows and scroll, popups, waterfall and amber mark, 2 m FM audio). Then change the band, power off with Power, power on, and say whether the band kept; tell me when you're done so I can read `diag`. Also a `/usage` reading (session and weekly percentages).

1. Tell me when the radio is set up (you're setting it up; 29 Nov 2026: I can then use it 24/7): on its battery, stock firmware, ST-Link on `P6` to the PC with its 3V3 wire as a sense line only, and the radio's USB-C to the PC. The first run needs no hands and only reads (`docs/briefs/device-run-1.md`: the guards, the stock's RAM, the calibration copy, the app's hash, the TX-side pins in receive). Then about an hour with you at the radio for steps 6-39 (audio, tuning, keys; `docs/device-runs.md`), at a time you pick, starting with the USB CAT status read while you watch the TX indicator. Default: nothing touches the radio until you say it's ready.
2. Board photos, next time the radio is open: both sides of the main board, close enough to read the chip markings, saved to `~/Work/pmr171-re/vendor/board-photos/` (local, never committed); the shots still wanted are in `docs/hardware-reference.md` (Photos still wanted). Default: chips from the stock image only (roadmap item 2), slower and less certain.
4. A `/usage` reading after the session reset (about 20:19 UTC 29 Nov), with the weekly percentage. The last one, 15% used at 16:59 UTC with 3h20 left, allows two agents at a time.
5. TX tests: on your resonant antenna through the ATU, no dummy load (29 Nov 2026), with you there, you keying PTT by hand at the lowest power on a frequency you pick, my OK asked for each key-up, the stock firmware first; the VHF and UHF reads need an antenna for those bands too, or they're skipped. Our own firmware's first key-up comes after its filter relays are checked against the stock's over SWD in receive on the same frequencies, at the lowest power, for a second or two. The SWR sweep (merged 3 Dec) adds its own test, `docs/reports/swr-sweep.md` (20 m and 40 m at the lowest step, you there for each key-up); it needs a TX image, not AA.
12. Try the web app's demo when you like, in desktop Chrome or Edge: the steps are in `docs/web-demo.md`. Tell me what's wrong or missing.
13. ST's two PDFs for the H743's flash facts (what a read of a torn word does, erase and program times, endurance): the permission check refused the reviewer's download from st.com. To give them: in a browser, get RM0433 (the STM32H742/743/750/753 reference manual) and the STM32H743VI datasheet from st.com, and save both in `~/Work/pmr171-docs/` (not a repository). If you do nothing: `chanstore-fix` builds fixes that hold whatever the chip does, and those facts wait for a device run to measure them.
18. JS8 free text (30 Nov 2026): JS8Call's word list is 4.0 MB, twice the radio's flash. I recommend the radio keeps the most common words in about 150 KB and the phone or laptop app keeps the full list. If you say nothing, that's what's built.
20. The SWR trip's lowest setting (asked 06:52 UTC 30 Nov 2026): today 1 means off, from the panel and the link. I recommend no off at all, lowest 2; if you say nothing, `settings-fixes` does that. Say "keep off" to keep 1 as off.
21. The Bluetooth mic PTT (asked 08:02 UTC 30 Nov 2026): any phone paired with the radio can send the mic's PTT bytes through the module and key TX (TX Lock, the range and the SWR trip still hold). I recommend the radio asks you to accept the first mic PTT after each Bluetooth connection, one press on the radio; `link-fixes` builds that. Say "no prompt" to key at once as the stock does. If you say nothing, the prompt stays.
22. Hopping and encryption, three questions from the design (`docs/reports/hop-crypt.md`, asked 3 Dec 2026 00:12 UTC): (a) on-air tests need a second of our radios or a receiver (an SDR) listening while ours sends into a dummy load; I recommend an SDR now; if you say nothing, the on-air jobs stop at host tests. (b) Keys never sent back to the apps (re-enter the passphrase to restore); I recommend yes; if you say nothing, write-only. (c) Hopping in the stock's order, to work with stock radios: only if you have a stock radio to hop with; if you say nothing, it stays last.
23. The SWR trip during a tune (asked 3 Dec 2026 03:00 UTC): as built, the trip ends a tune, so the tuner can't match an antenna worse than the trip setting; the stock does not: its tune keys through the SWR sweep's keyer, which holds the trip off for the whole tune, with no time limit of its own (static read, `docs/reports/tuner.md`; high for the code, medium that every tune goes this way). I recommend holding the trip off during a tune only at the lowest power step, under a hard cap of 10:1, as the SWR sweep does; every other trip still acts. If you say nothing, it stays as built.
24. The Q900 and TBR-119 (asked 3 Dec 2026 03:23 UTC; the default built 04:30 UTC, `docs/reports/board-model.md`): our image now also reads the model the stock saved (setting 63, read only) and runs receive only when it names another model. This unit reads as PMR-171. New: the stock's default for that setting is Q900, so a PMR-171 whose model was never saved would start receive only. I recommend adding a confirm in our menu, shown only when the saved model and the board disagree: "This radio is a PMR-171", with what was read, so no PMR-171 owner is stuck; on a real Q900 or TBR-119, confirming it would key with the PMR-171's filter tables, which is that owner's choice. If you say nothing, it stays as built: receive only, and the owner sets the model in the stock first.
25. The public side (asked 3 Dec 2026 03:58 UTC, `docs/release-checklist.md` 5.1 and 7.2): `master` holds internal files that the source archive now leaves out: `CLAUDE.md`, `STATUS.md`, the handoff, `.claude/`, `docs/briefs/`, `docs/reports/`, `docs/status-archive.md`. Confirm that list, and how the public code is kept. I recommend new public repositories fed one commit per update from the source archives, so the private history and internal notes never go out. If you say nothing, nothing changes: going public needs your word anyway.
26. Your commit email (asked 3 Dec 2026 03:58 UTC): it is written in `docs/working.md` and `tools/wt-new.sh`, so it would be in every source archive, and it is on every commit. I recommend taking it out of those two files (they would read it from `git config`) and using GitHub's private noreply address on the public side. If you say nothing, I take it out of the two files and leave the public side to item 25.
27. The daily updates after release (asked 3 Dec 2026 03:58 UTC): does your standing OK cover a flash of our radio and a tag each day? I recommend a standing OK for the no-key-up device rows on each day's build (only with the stock restore tested), and no daily tags (builds named by date and hash); every key-up still needs you there. If you say nothing, each daily flash asks you in the thread and there are no daily tags.
28. The app toolkit (asked 3 Dec 2026 06:12 UTC, `docs/app-design.md`): Tauri 2 around the web app, one app for Linux and Android; only a native app closes coverage rows 33 (APRS-IS), 44 (QSL), 45 (DX cluster), 46 (RBN, PSK Reporter), 65 (internet remote) and 74 (linked repeaters). It needs Rust (rustup) and the Android SDK and NDK installed on this PC. I recommend yes. If you say nothing, nothing is installed and the web app work carries on.

29. Flash sectors 12-13 (asked 3 Dec 2026 09:59 UTC, `docs/reports/flash-budget.md` §3 item 1): 256 KiB the image never uses; the store sits in 10-11, and the flash guard's window covers 10-13. The full image's bank 1 is at its 64 KiB floor (merge check 27 failed at 62,428 B free once the satellites and WeFax were in; moving the menus and key panels to sectors 8-9 fixes it for now), and the data modems will need much more. I recommend using 12-13 for read-only tables under the same rule as 8-9 (read only from the main loop), with the guard's window narrowed to 10-11 so our firmware can never erase them. If you say nothing, 12-13 stay unused and I keep trimming.
30. Data with our own ARQ, four questions (asked 3 Dec 2026 09:59 UTC, `docs/arq-design.md`): (a) on-air tests need a second station: I recommend a second PMR-171; if you say nothing, a laptop build of the same modem with any SSB radio. (b) A FreeDATA adapter: I recommend not before job 6; if you say nothing, it waits. (c) Mail to the internet: I recommend Winlink only (its gateways are on air already), no gateway of ours; if you say nothing, Winlink only. (d) DATAC1, the fastest mode, on the radio: none of codec2's data modes runs on the radio as it stands (its listening search needs about 3.2 times the processor; `docs/reports/datac-fit.md`), so our lean receiver comes first; DATAC1 also needs a second RAM region. I recommend on the radio, built last; if you say nothing, DATAC0, 13, 3 and 4 come first and DATAC1 last. (e) The lean receiver as a patch to a private codec2 fork (half the work, codec2's tested demodulator kept, on-air match with FreeDATA by construction) or as our own code with codec2 as the reference: I recommend the fork patch; if you say nothing, the fork patch. (f) Listening for sessions while idle costs 5-20 % of the processor (estimate): I recommend off by default until it's measured on the radio; if you say nothing, off.

## Decisions in force

Moved 3 Dec 2026 to `docs/status-archive.md`: each is recorded in `CLAUDE.md`, `docs/working.md`, `docs/keys-plan.md`, `docs/screen-plan.md`, `docs/link-plan.md` or `docs/roadmap.md`.

- SOTA spots left out (the owner, 3 Dec 2026 15:29 UTC: "Yeah leave sota out").
- USB stick flashing held until flashing from the app works (the owner, about 15:53 UTC 3 Dec: "I think we will hold off on USB flashing until we can do it via an app on the phone or PC").

## Parked

- Dial lock (the owner, 04:05 UTC 2 Dec 2026: "let's hold off"), and the key plan's other hold changes (quick split, attenuator, auto notch, DSP notch off, the R/X offset panel): no more hold changes until the owner raises them.
- To refine before release, with the hold changes above (the owner, 06:49 UTC 2 Dec 2026: "I'm not worried about the blockiness for now. Put it with the long press button mapping for refining before release"): the blocky zoomed waterfall band on the CW, RTTY and PSK screens.
- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue

- USB updates (the owner, 2 Dec 2026 about 22:10 UTC: "And when will we be able to flash it via USB?"). Stick (USB-A, `FW-NEW.bin`, `tools/make-update.py`, `docs/install.md`): built, never run on the radio; proposed as the way image AA goes on, SWD as the net. Cable (USB-C): usb-cable's design merged locally (d4704ba, `docs/reports/usb-cable.md`): the chip's ROM updater from the web app over WebUSB, sectors 1-9 only, vectors last, read-back; rollback by a read-back copy kept by the web app. Device test 1 decides it (Waiting on me); then a fork job (SET row, command, confirm, the 0x99 reset) and a web job (`web/dfu.js`).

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
- Summed from `docs/usage-log.md` (the coordinator not counted): 2 Dec 2026, 66 jobs, 1,924 requests, 27.5M price-weighted; 3 Dec 2026 to 18:34 UTC, 123 jobs, 3,923 requests, 62.6M. Each job's line is in `docs/usage-log.md`; new ones go there, and this line keeps the days' totals.
