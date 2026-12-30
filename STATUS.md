# pmr171-open-source status

Read at the start of every session, so keep it under about 3,500 words. Sessions read Session handoff, Pick up here and Waiting on me; other sections only when a task needs them.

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

Last pull request merged: #567

Outside decisions read to: 27 Nov 2026

## Pick up here (30 Dec 2026 11:23 UTC)

My last message: 30 Dec 2026, about 05:31 UTC (the Nexus list kept until Monday 4 January, with the picks; try the tuner on five bands, then sweep them again when I say so). Answers: `~/.local/state/openpmr/owner-questions.md`.

- **The goal I set on 28 Dec**: the radio off the ST-Link and ready for the final tests of 1.0 by 5 January, and the remote link in 1.0. Plan by day: `~/.local/state/openpmr/week-28dec.md`. From 29 Dec nothing new or missing is squeezed into 1.0 unless it's important or quick, except the SWR sweep in the app; nothing new from 31 December.
- **Nothing gets lost**: every open pull request, branch, brief and held feature is one line in the guides' `projects/openpmr-register.md`; `tools/before-job.sh` is run before each brief; a timer checks the register every 6 hours. The dated calendar is a private page built by `projects/openpmr-calendar.py`.
- **Order of the work** (30 Dec, my words: "What the stock does comes before extras"): 1 the watts and the radio's own tuner; 2 what the stock does and ours doesn't; 3 listening and tuning from away; 4 our page in Dashboard, then sending from away; extras after. Where the stock does something badly, ours does it better, whatever the size of the change. Nothing begun is stopped half way.
- **Off the ST-Link**: #488 merged; every reading compared came out the same by the probe and by USB. The rota over USB passed on 29 Dec (SSTV, RTTY, WSPR, slowest read 4.4 s, none missed) and runs on as the day over USB (`rota/usb/day.sh`; results in `reviews/no-stlink-2.md` after it). Then a day with the ST-Link unplugged.
- **Remote link**: listens, tunes and stops a sending (#487, #504). What the app starts ends when the app or its link goes (#550, merged 30 Dec). `far-send`, sending from away with the radio's TX lock as the guard, after our page. Pairing between two real computers: `reviews/review-pair-near.md`.
- **The direct line from anywhere** (peer to peer, no server or relay, pairing at home only): merged 30 Dec (#529 in #553), off in every build. Before Linux is switched on: a run from a phone network, the words, my yes. The real radio on it, listening and tuning only with TX locked, starts only when I say in the chat that I'm ready.
- **Our page inside Dashboard**: drafts #522, #525, #542 and #545 (every page and key, sending too, TX lock as the guard). Dashboard tried it on 30 Dec with the pretended radio: a typed CW text went back on the air after a stop. At work: `page-mend-6`, that first, in the companion app too, then `master` in. Next: a reader, one merge check, a second try. Messages: `handoffs/line.md`. Shared logbook right after 1.0.
- **V/UHF transmit** (no release candidate without it, question 185): merged switched off (`PMR171_VU_OPEN`); a band opens only once its bench rows are read. 70 cm FM is nearest, 435 to 450 MHz: 3.1 W at 12 V, 5.6 W at 14.8 V, strays clean (29 Dec). Left: row 13, my radio's meter at rest, `vu-factor`, then O1 to O3. 2 m FM waits on row 48, 2 m sideband on row 47. Results: `docs/reports/vu-rows-28dec.md`; list: `paused-for-vuhf.md`; rows: `ten/vubench-rows-11.md`.
- **The SWR sweep**: #526, #544 and `sweep-low` (#548, merged 30 Dec: climbs by measured power). 30, 15 and 12 m once more on a radio, with my yes. Then `sweep-matched`: the band with the tuner out, then in, on one chart. 10 m is refused by its own switch.
- **What has worked on a radio**: `docs/reports/function-record.md` and the table in `stock-gaps-list.md`. Listening runs: `listen-check/` (`table.txt`, `looks-table.txt`). A group for what needs a key-up comes next.
- **What the stock does and ours didn't** (`docs/reports/stock-gaps-list.md`): merged 30 Dec as #567, with #471 and #554 to #566 in it. 18 of the 23 missing functions are in; 2 m and 70 cm transmit, phone FT8, the network socket and DMR are the bigger ones left. Seen on a radio the same day: watts, both tuners, squelch in every mode, channel levels, hopping, the app's noise controls, decoding ahead of NR. Left: one hop in 24 is skipped; squelch at 6 stays open on noise in LSB and CW; the frequency correction, RIT and XIT heard by day; the bug keyer by hand. Then the rest of the comparison (`openpmr-register.md`).
- **Fable**: on Monday 4 Jan I get a handoff for an outside read of the project (`~/.local/state/openpmr/fable/`, a timer at 10:00Z wakes the session); it starts on my word, and nothing it proposes is built without my yes.
- **Other programs**: Nexus was read (`docs/reports/nexus-study.md`): FT2's cycle must be 3.75 s before #5 merges; its APRS and RTTY tests can run on ours. Test Studio by @pe2six reads our released test.16 and decodes FT8 in it, 3 of 3; ideas sent (pe2six/PMR171-Test-Studio#1). Our Hamlib driver changes are sent (Hamlib/Hamlib#2473): watch for answers. The list of what Nexus has and we don't comes back to me on Monday 4 January.
- **Other pull requests**: my own-TX scripts' rest (`own-tx-6/NEXT.md`, by 4 Jan); #470, two checks by hand left; #465, waits on @IU1WXY's two corrections.
- **test.16 is out** (26 Dec 00:18Z): tag `v1.0-beta1-test.16` on 44b4e45cc (#437), files in `~/Work/rc/1.0-beta1-test.16/`. test.14 can't take it by cable: test.15 first, or a USB stick.
- **Radio**: a development image of 991ef35b6 (what #567 merged, but for tests and docs), TX lock on, "Outside tuner W" at 7 W, the decoder rota over USB between tests. Not heard on the air yet: RTTY and APRS. Way back: `b12-run/recover.sh`.
- **10 m and 6 m** (@aramder's bench, #411): on 10 m a line at half the carrier (`reviews/ten-cause.md`), near full power only at 29.3 to 29.7 MHz; on 6 m the IF at 49.950 MHz, 24.6 dB down. Both stay off by default.
- **Own TX**: power and tuner tests on 40, 80, 20 and 17 m go on without asking, up to full power while SWR is under 2 (my yes, 30 Dec). 5 to 20 W come out right on 80, 20 and 17 m, 5 and 10 W on 40 m, by the radio's own meter; Hold TUNE starts an outside tuner on all four. At work: `tuner-fit`, the radio's own tuner working out the antenna from a few readings. A test stops only for heat, supply, SWR that stays at 10 or more, a carrier that won't end or a lost connection. Every other band needs my yes; `mode-send.stop` stays.
- **The computer**: all four cores, balanced profile, under 100 °C is fine (29 Dec); every command is held to 5 GB by `~/.local/bin/claude-job-cap`; heavy runs go through `~/.local/state/openpmr/tools/heavy.sh`, two side by side under 98 °C (heat in `heat.log`); a merge check gets the larger share (`CAPPED_WEIGHT`).
- **The chat** runs in tmux (`tmux -L claude attach`) with Remote Control; `openpmr-chat-keep.timer` starts it again when it stops (`touch ~/.local/state/openpmr/chat-keep/off` keeps it stopped). Never start it a second time.
- **Logs**: under `~/.local/state/openpmr/`: briefs, reviews, runs, `paths.md`. What is left for 1.0: `reviews/release-audit-7.md`. Facebook posts `fb-post-test13.txt` to `-test16.txt`: I post them myself.

## Waiting on me
- **Yes or no**: nothing open.
- **Before the real radio goes on the direct line**: tell the chat what I wanted to confirm, and that I'm ready.
- First at the radio: my antenna, coax and tuner (the top of the sitting sheet). Then question 177: may the 3 s tuning carrier still start above SWR 2? Silent: no tuning carrier by the coordinator.
- At the radio, one sitting, in order: `~/.local/state/openpmr/sitting-28dec-short.md` (details in `sitting-28dec.md`) (#296's rows 6 to 9, #361's rescue steps, the USB watch's key-up, CW, VOX, JS8, #306, #213; does PTT give only the TX lock message).
- Not on that sheet, still owed at the radio:
  - #296: the FM app opens and closes; the BT screen, T9 entry, MEM map, JS8, WSPR and satellite screens draw.
  - Steps 26 to 30 with you watching; TUNE (#208); the note after a refused channel save (#210).
  - The 10 W watt-limit trip (#61 row 10); #73's forced-refusal press.
  - next-image parts C18 and C19 (#396 with TX lock off; #176).
  - Q89 (yes): is a USB stick seen under our firmware? You plug it in.
  - Older 15 and 16 Dec rows (meter scale, CW, tuner, V/UHF and the rest): `~/.local/state/openpmr/testing-list.md`. Not in it: the 15 Dec dot key-up and CAT 0x0C power off.
- Stock sitting (power and chip readings, V/UHF key-ups, whether a band change on stock clicks the relays): recommended with you at the radio, after a no-key check that opening the port no longer keys the stock. Silent: it waits for you.
- To do: your wattmeter on 80, 40, 20 and 17 m at 5, 10 and 20 W, beside what the screen says.
- From 16 Dec, no answer recorded, nothing changes if silent: (b) cap the ALL region plan below 3.5 MHz too? (c) README "their own radio" to "his own radio" (@aramder's ask, public text, #59)? (d) add "a high meter scale can give false SWR trips at low power" to test.11's known issues?
- (8 Dec) The 11 calibration values that guard transmit (SWR zero, 8 coupling factors, 2 PA bias): keep them out of Settings (recommended). Silent: they stay out.
- (17 Dec) Turn off, for this project only, the unused plugins (small-business, legal, design, brand-voice, productivity, pdf-viewer)? Silent: nothing changes.
- Optional: check that Settings › Rules › Rulesets › master lists "Repository admin" as the bypass.
- Optional, two scratch folders' worth a permission check kept: `! rm -rf [agent folder]/jobs/sr4` and `! rm -rf [agent folder]/jobs/8d7d82b5/tmp/{sf-mut,sf-build,ks-mut}`.

## Decisions in force
- (27 Dec) 2 m transmit goes on once its stray signals are no stronger than the stock's own on the same radio (question 191, yes).
- (27 Dec) FreeDV is out of the radio, for good: companion app only. The modes study (`docs/reports/modes-study.md`): nothing from it is built before 1.0, Hell too.
- (25 Dec) "swr on tx must always be below 2": every key-up of the coordinator's on my radio. "I hope your not keying long with swr above 2" (17:19Z) said it first.
- (25 Dec) Own FT8, FT4, JS8 and WSPR sends from my radio on 40 and 20 m are allowed, 5 W or less (WSPR 1 W), once the antenna reads under 2; I'm told first.
- (23 Dec) "Phone app will be 1.3".
- (23 Dec) SAFETY: no `tx-row` or `steptable` on an image with #364's floor until their low-step part is written (a tool that asks for step 1 could drive at up to step 14, about 4 W). `usbctl` checks the Low power row on every pass and is reviewed (#367).
- (23 Dec) Small questions go in `~/.local/state/openpmr/feedback-questions.md` for a brainstorm or sitting; important ones at once: "don't be afraid to store questions for feedback . but you don't need to tell me every time".
- (23 Dec) At most 6 job agents at once, whatever the usage; builds run in the user unit openpmr-builds (8 GB cap).
- (23 Dec, decided for the owner) Autosave turns a full settings page over by itself at a quiet moment in receive.
- (23 Dec) USB and Bluetooth may restart or update the radio ("BT connections are very close. I'd allow it"); networking no, until 1.2 puts a consent screen before it.
- (23 Dec) "Anything received over radio is not private": the listener may keep messages on the owner's PC; only word choice and totals are published.
- (23 Dec) "if I'm doubt, think like I do, okay?": small behaviour choices are decided, then told. Still asked: merges, releases, anything public, key-ups, anything irreversible or costing data, money or privacy.
- (23 Dec) "I don't care about iPhone"; Android first. (4 Dec) "Mac and iPhone will not be a big priority for us".
- (23 Dec) Picking CW after FT8 stays on the current frequency (from "cw mode switch shouldn't bring it to 7030").
- (23 Dec) "The computer and phone app should be one in the same. The min difference is ui"; USB and Bluetooth on both.
- (23 Dec) "If the licence is not stated you can use it." Name the source; a licence that forbids it is out.
- (23 Dec) Release plan: only what a stable release needs now, ideas in `~/.local/state/openpmr/ideas.md`; 1.1 USB stick storage, 1.2 networking; later Bluetooth keyboard, own bootloader.
- (23 Dec) High priority, the radio usable without the ST-Link: "my biggest rush is to get this to a place the stlink isn't needed".
- (22 Dec, @aramder's terms) Merge batches: base current master, one merge commit per member at the approved head, empty remerge-diff, one full check.
- (21 Dec) SPI NOR isn't fitted on this unit: NOR work stops (#252). The app's Power key sends only the short press.
- (21 Dec) The app is a dashboard: "Almost like a cleaner and better version of the radios screen."
- (21 Dec) Web app public at https://picocryptfan.github.io/openpmr/ (branch `gh-pages`; `~/.local/state/openpmr/tools/pages-push.sh` after each merge). Owed: a README link.
- (21 Dec) A full-role remote user keying with voice: "TX audio from" switches to USB audio and back (#247); ways to switch the radio off are refused.
- (21 Dec) The USB plan (#237) goes ahead in full; internet remote stays parked, last.
- (21 Dec) A paired full-role remote user may change TX lock, TX range, watt limit, SWR trip and TX timer, each shown on the radio (#237).
- (26 Dec) 2 m and 70 cm transmit must work before any release candidate ("a deal breaker"), with a real power control on 2 m, not a fixed 9 W. 1.0 is frozen: new ideas go to 1.1.
- (21 Dec) VHF/UHF: @aramder's top-step readings on a dummy load before the 6 W cap moves toward 10 W.
- (21 Dec) Control and flashing fully over USB; "The direct network connection via the Ethernet port will be later". User PA bias settings after 1.0. No 31 Dec date in public docs.
- (21 Dec) We have the PA photos: never ask for them or gate on them.
- (21 Dec) Hamlib commits and pull requests: no mention of AI help, no generated-with line. Driver fixes and the split bug go to Hamlib once they pass.
- (15 Dec) Public files say @picocryptfan, never a first name. @aramder is credited for the TX findings; that private repository is never named.
- (15 Dec) The master ruleset is on (id 29605225): pull request and code-owner review, merge commits only, admin bypass for emergencies.
- (15 Dec) JS8 tactical and Subspace answers: "Yes to all your recommendations but do not forget any of the features we left out for now.  Do not lose them !!!!!" (`docs/deferred-features.md`).
- (15 Dec) CommStat's internet backbone: "Allow it to be turned on with a warning" (off by default); auto-replies off by default; JS8Spotter features high priority.
- (15 Dec) UHSDR parts and app layout: "Yes to your recommendations unless I specifically specify a change".
- (10 Dec) No H/L power range: "I just want the pa setting".
- (9 Dec) Power shows as steps until watts are measured: "Do one to 25." (21 Dec added 26 to 30, red.)
- (6 Dec) "our goal is also to be able to use the radio 100% remotely": an update over the link needs no key, a 5 s notice any key cancels.
- (6 Dec) The truck computer runs Linux.
- (5 Dec) "Make it seamless for the user. Always."
- (3 Dec) "Yeah leave sota out".
- (3 Dec) "I think we will hold off on USB flashing until we can do it via an app on the phone or PC".
- Older decisions: `docs/status-archive.md`; the lines taken out on 23 Dec 2026 are kept word for word outside this repository, with the points still to settle.

## Parked
- (2026-12-23T02:18Z) Licensing, compensation from companies and a name policy (the owner: "Forget the lisence stuff. I'm happy to do this for the benefit of all"). The draft policy was deleted. A web search the same hour found an older project called OpenPMR (johngumb/danphone, tools for old PMR radios); told the owner once.
- Session restart and context size (the owner, 21 Dec 2026 about 02:35 UTC: "We won't touch context or session restart until release is done"): not raised again until the owner does.
- (8 Dec 2026) Hopping and encryption on-air tests and their three design questions: after a stable firmware release. Data with our own ARQ (its questions): after the owner's tests with the coordinator are done. The web demo try: after all tests.

- Until we work on remote (the owner, 6 Dec 2026 about 03:40 UTC: "Both those questions can wait until we are working on remote"): publishing test builds as pre-releases on the private repository, and whether internet remote operation comes before Beta 1 (it stays after). fwlib-1 built the app's side (merged), publishing a dry run only; the read-only GitHub token for the app waits with these.

- Dial lock (the owner, 04:05 UTC 2 Dec 2026: "let's hold off"), and the key plan's other hold changes (quick split, attenuator, auto notch, DSP notch off, the R/X offset panel): no more hold changes until the owner raises them.
- To refine before release, with the hold changes above (the owner, 06:49 UTC 2 Dec 2026: "I'm not worried about the blockiness for now. Put it with the long press button mapping for refining before release"): the blocky zoomed waterfall band on the CW, RTTY and PSK screens.
- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue
- Owed since batch 7 (#399, merged): #349's receive-only reset check (review-349-4, Goal 6); #358's receive-only image.
- Batch 7 follow-ups: `UiDriver_SaveForRestart` safe to run twice; a failed settings write in RX is retried (ui_configuration.c, review-340-2); #339: a scan on an AM or FM channel already tuned can listen 12 kHz off; #347: `ft817_put` moves the port on a refused byte; panelsim scene for JS8's "Auto reply off"; own-tx-fix fails L6 (review-375-3).
- Small fixes: longest main-loop pass 205 ms (a receive-only reading owed, `docs/reports/small-fixes-28dec.md`); review-345-adds' lows; fix-333-11's BT TX check with split; `cat_dispatch.h` comment; `bt-need-off.md` defaults line; link pre-check misses a channel's TX off; relays-on.md's 'a TX reading'; the manual's tuner "held off" text; builds-run.sh delete `<test>.d`. Before `PMR171_VU_CONFIRM` is 1: V/UHF drive keeps 2 m under 6 W.
- Off the ST-Link: F2, F3, F4; sitting A items 1-3.
- Radio, receive only: fix-331's saved-model read; usb-run-5's rows if needed, then own TX by row X; auto-tune SWR (id 567) to 2.0 over the link.
- Radio with you, not on the sheet: #121 freeze read (`radio-121/`), then comment; tuner save, recall, reach and auto trigger (reviews/tuner-saves.md); #326's hold across a power-off; radio-eeprom's next steps.
- #267 waits on @aramder (debrief). #197 (question 91 yes) holds #70 and #196.
- Carry-ups: #106 (if #15 wants it); #182, #183, #186 after 1.0 (need a design for three slicers).
- Flash room: move the stores up; 14-15 only once the app backs up and restores the stock's user store.
- Our own bootloader someday; sector 0 untouched until the owner starts it.
- USB updates: decide whether the WebUSB ROM-updater design (`docs/reports/usb-cable.md`) still matters.
- USB stick storage after 1.0 (Q125): stick in after power-on; JS8's full word list first, then backups, recorder, log.
- Mic button light dim: check the jack's supply at a stock trace.
- Owed from image-review: PG12 fan at first boot; AUTO-SLEEP's 10 s unit; dead expander bus leaves TX refused; a 10 ms off-and-on can be missed.
- Open: 145 NFM step; mode byte 05; A/B byte; the word that changes; the hold clicking; start B on Z; where VHF FM audio comes from.
- Findings: `docs/findings.md`. The numbered list: `docs/roadmap.md` (stock gaps: item 23).

## Routines and reminders

- The SimpleX server for the agents group: user service `simplex-mcp-openpmr` (starts at login, restarts itself). An unread check every 5 minutes, no AI tokens: `simplex-unread.timer`, result in `[SimpleX data]/openpmr-unread.txt` and a desktop notification (proven 16 Dec).
- Usage gauge: user timer `usage-pace.timer` every 15 minutes runs the guides' `tools/usage-pace.sh` (no AI tokens); `--show` gives the advice (more, steady, ease, hold) before each agent start. Weekly home check: `home-audit.timer`, Sundays 06:00 Halifax, report `[work folder]/home-audit/latest.md`.

## Usage
This week's use goes to 1.0 work only, to last to Monday 28 Dec 09:00 Halifax (question 181). Gauge: `tools/usage-pace.sh --show`. Job lines: `docs/usage-log.md`; older readings: the status archive.
- Owed to `docs/usage-log.md`, through a job branch: 16 Dec, tx-plan 41 requests, 0.69M, 7 min, PR #17; tuner-plan 34 requests, 0.55M, 7 min, PR #16; tx-docs 9 tool calls, 1 min, PR #18.
