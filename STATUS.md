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

My last message: about 20:56 UTC 29 Nov 2026, the X6200 deep dive (its protocols and apps, the small screen, radio alone against phone or computer) and the measure of done, now in `CLAUDE.md`.

- State: `master` has handoff steps 1-2, `bsp-flash` (flash layout and guard, fork `pmr171` `7f463a88`), `pin-map` (`accbeb6`), the roadmap (`2cbd7a2`) and `board-chips` (`0a50b97`) `board-io` (`9f3b976`) `rf-switch` (`7451b5c`) `first-boot` (`d9329e1`, fork `pmr171` `7c2a3deb`) `swd-runner` (`0eb395c`) `tx-policy` (`fa4c791`, fork `pmr171` `5c00ac49`) `panel-ui` (`883d28e`, fork `pmr171` `af79e11e`) `calib-format` (`24793d9`) `eeprom-guard` (`b92c298`, fork `pmr171` `b09cc94b`) `main-screen` (`509894a`, fork `pmr171` `6e91d40d`) and `full-pins` (`87750d0`, fork `pmr171` `bf604948`) `expander-bus` (`3e924ec`, fork `pmr171` `690da9ff`) `rx-switch` (`a942e5f`, fork `pmr171` `be4d2bb3`) `synth` with synth-match (`809e9d6`, fork `pmr171` `a18d994b`) `audio-sai` (`c0bf955`, fork `pmr171` `348e1fab`) `keys` (`3357c43`, fork `pmr171` `a8e61ed5`) `encoder` (`285a168`, fork `pmr171` `f96ab572`) `spi4-pll` (`2a43ec7`, fork `pmr171` `7135436c`) `eeprom-import` (`d1966f2`, fork `pmr171` `c6221d9c`) `bk4819` (`52950c7`, fork `pmr171` `895f9705`) `pin-pointers` (`25b4dd4`, fork `pmr171` `b95671be`) `exp4-pins` item 1 (`12f72c4`) `exp4-range` (`18521f5`) `exp4-setting` (`2048ddb`, fork `pmr171` `9974ecb9`), `usb-update` (`0556b49`), `swd-reads` (`00b5ce6`), `tune-limits` (`8ae8316`, fork `f333c603`), `cat-trace` (`19b0968`), `usb-trace` (`2c294f7`), `rx-dsp` (`8f7542c`), `uart-trace` (`3bb5aac`), `rx-panels` (`3bc3aaa`), `cat-fix` (`d94bc9d`), `store-h7` (`8fe872d`, fork `30ccad74`), `apps-trace` (`cd61f84`), `bw-cat-trace` (`41fb052`), `dmr-trace` (`d8da2a8`), `spectrum-trace` (`496153a`), `start-trace` (`4c68259`), `usb-glue` (`8e5a503`, fork `48c32abf`), `settings-trace` (`d7d92c6`), `setup-trace` (`1b6d350`), `hamlib-check` (`c3e42d6`), `radio-trace` (`0175f9d`), `settings-trace-2` (`605452d`), `settings-trace-3` (`8da9b1a`), `adc-meters` (`4acfdaa`, fork `48f96ce5`), `settings-trace-4` (`e820e18`), `gps-trace` (`e7b189c`), `audio-out` (`b703b8a`, fork `d51c2ff2`), `settings-trace-5` (`ccef3ae`), `jt-recheck` (`e9f12cd`: no number was wrong), `codec-bus` (`d3b02c8`, fork `93dcae97`), `protect-trace` (`077a8df`), `codec-review` (`0cea621`: safe to flash as merged, five fixes in `bus-fixes`), `protect-trace-2` (`cc9ba4b`), `tx-protect` (`957eaf2`, fork `pmr171` `babf2b2f`), `protect-trace-3` (`fe754a4`), `protect-trace-4` (`dd8c4aa`), `setup-trace-2` (`6e0e775`), `x6200-research` (web research for the 0.6 apps), `bus-fixes` (`f5317e4`, fork `pmr171` `4c331176`), `setup-trace-3` (`204d0df`), `tx-review` (`b017a77`), `x6200-deep-dive` (OpenX6X00's protocols and apps, `docs/coverage.md`), `serial-glue` (`c67dbd7`, fork `pmr171` `d2d7e268`), `setup-trace-4` (`47b4bad`), `tx-fixes` (`ebd38fe`, fork `pmr171` `7dc19bc0`), `coverage-design` (`08e4b61`: our route per coverage row, `docs/screen-plan.md`, `docs/link-plan.md`, roadmap items 75-83); `stock-ana.sh cases` (`980d517`: a switch in table order, since `jt` sorts its targets). Both repositories private and pushed.
- Findings so far, one line per job: `docs/findings.md` (read the line a task needs).
- Running: `tx-cal-import` (`docs/briefs/tx-cal-import.md`, Opus high), worktrees `~/Work/pmr171-wt/tx-cal-import` and its `uhsdr/`, builds, `~/Work/pmr171-ana-2`, started 29 Nov 2026 21:37 UTC. `open-protocol` (`docs/briefs/open-protocol.md`, Opus xhigh), worktree `~/Work/pmr171-wt/open-protocol`, host code and docs, no fork, started 29 Nov 2026 21:20 UTC. If a report never lands: check the branch against the brief's Done when and restart it from its report's Next.
- Building lane, back to back, no device: audio-out merged (warnings now 5, 38, 37, 4 and 37: adc.c's two gone); codec-bus merged (warnings unchanged: 5, 38, 37, 4 and 37; codec-review found it safe to flash as merged); tx-protect merged (warnings unchanged; what the job that drives TX must add to its trip path: DAC channel 1, PB1 and PA9), bus-fixes merged (warnings unchanged; its fork commit `03e6fb68` handles PTT, CAT and CW from the main loop, so they reach TX in this image for the first time: tx-review judges it) (codec-review's five: the EEPROM check's tail-name hole with a negative case, the dummy oscillator's interrupt-side TX/RX switching, the codec restart's retry, the glue's delay cap, static pin functions; brief written), `tx-review` merged (both merges safe to flash as merged, since this image drives no PA line; `03e6fb68` stays, with finding 1's fix; our SWR trip takes about 1.25 s against the stock's 1.5 s, no fix), `serial-glue` merged (warnings unchanged: 5, 38, 37, 4 and 37; RS-232 CAT on UART7, PF6/PF7, at 9600 by default; a parser and replies per link; UHSDR's FT-817 driver is one instance, so its replies go to the link that last sent it bytes), then `tx-fixes` merged (fixes 1-8: the re-key latch releases after 500 ms with no key request, watchdogs on the HAL tick at 100 ms for the audio clock and 250 ms for the SWR result, `pa_off` on every trip, the DAC guard, the step-down held, the VSWR-THRESHOLD step under id 439; a still audio clock refuses key-up; warnings unchanged; item 9, the status text's `HAL_Delay(1000)`, left for a later job; its Opus xhigh review runs with the TX-drive job's review), then `tx-cal-import` (the per-band forward and SWR trims into the meters and the SWR trip, the per-band TX bias held for the TX-drive job, all read once from the EEPROM, never written; after tx-review's fixes; brief written), `rx-config` (14, 15, 17, 19: `firmware/rxpanel`, the glue's levels and hooks, RFG, A/B and HVOL, NFM/WFM, the BW key, RIT/XIT), `cw-cat` (17, 27, 36: the CW panel on UHSDR's keyer and decoder, 0x2E's order, d17, power over CAT on UHSDR's levels only, 0x55-0x64 on UHSDR's calibration clamped to its menu ranges and saved only by UHSDR's save), `cat-spectrum` (17, 33: 0x39 answers with the stock's frame), `settings-fork` (22, 25, 37: the lights, fan, AUTO-SLEEP and key beep as settings), `broadcast-fm` (41: the RADIO chip with seek and presets, its audio switch, PTT refused while open); all briefs written. Then `settings-tx` (21, 50: the out-of-band recall rule as a setting, default keep, and VOX on USB audio through the TX check; brief written; the sweep's power rule goes to the VSWR scan job (26) and GPS forwarding to the GPS job; an Opus xhigh review of its VOX path before any image with it is flashed). Bluetooth (uart-trace items 3-4) later; the RF, DSP and AF panel screens after rx-config. After settings-tx, coverage-design's ten to build first (`docs/reports/coverage-design.md`): the web app and the open protocol (75, 51), the mode arena with FT8 and FT4 (76, 58), CW (36-38), FreeDV checked (57), APRS (60), band plans and memories (24, 47), the LAN page (46), the SPI flash and the logbook (77, 65), small decoders (66, 78), JS8 (59); briefs to write.
- Trace lane: settings-trace-5, jt-recheck, protect-trace and codec-review merged; protect-trace-2 merged (the SWR latch clears at the first meter pass after unkey; 25 results take about 2-10 s); protect-trace-3 merged (the stock's SWR trip takes about 1.5 s; the per-band trim ids; the forward trims are per-unit calibration the EEPROM import must carry); protect-trace-4 merged (a held PTT does not key again after the stock's timer, as ours; trim bands assumed from the band index); setup-trace-2 merged (ids 547-562 are the per-band TX level, written to DAC1 channel 2 at key-up; a held PTT needs a new press after the timer, as ours; import 547-562, the forward and the SWR trims as stock-only ids); setup-trace-3 merged (ids 547-562 likely a per-band PA bias on DAC1, the channel by band group; the trims' bands stay assumed); tx-review merged; `x6200-deep-dive` merged (75 rows in `docs/coverage.md`: radio 30, radio plus phone 40, closed 5; its radio-alone calls unmeasured on our H743); `coverage-design` merged (77 rows: radio 39, radio plus web app 24, radio plus our app 3, closed 6, compatibility 4, outside the measure 1; flash 585 KiB free, AXI RAM 375 KiB free, about 416 KiB of RAM banks unused; the large modes share one arena of about 256 KiB; roadmap changes applied with the owner's defaults); `setup-trace-4` merged (the band index is the stock's frequency-to-band result, 17 bands per region from a table picked by the region setting; trim slot k is band index k, SWR 45-55 and 496-498, forward 499-509 and 527-531; the trip and meter see the trimmed SWR, which only lowers it, in TX only, gated by an untraced flag `ts+0x143`; tx-cal-import trips on the untrimmed SWR until that flag is traced); `open-protocol` running (Opus xhigh: `docs/protocol.md`, `firmware/oproto` and the Python client from shared vectors, no fork; pick 1's base; brief written); then `coverage-checks` (Sonnet web research: the H743's RAM banks, ft8_lib, vp-digi and pico_tnc, which web services a page can call, modems already built for the browser, M17; brief written); then `setup-trace-5` (the flag `ts+0x143`, the AIR band table, setup-trace-4's item 4; brief written); the building job `tx-cal-import` running (brief written) is in the building lane after serial-glue. The dimming tick rate stays untraced: settings-fork picks its own. A GPS building job (39, 42) from gps-trace's lines waits for a device run to show the module and the sensor answer (no brief yet). The TX bound table (20) waits on the PA limits.
- Device: `device-run-1` (`docs/briefs/device-run-1.md`, Sonnet, steps 1-5 over SWD, no hands) starts when you say the radio is set up; steps 6-39 and the CAT 0x0B length then need you at the radio. Device items (4, 5) wait on those.
- Open: none.

## Waiting on me

1. Tell me when the radio is set up (you're setting it up; 29 Nov 2026: I can then use it 24/7): on its battery, stock firmware, ST-Link on `P6` to the PC with its 3V3 wire as a sense line only, and the radio's USB-C to the PC. The first run needs no hands and only reads (`docs/briefs/device-run-1.md`: the guards, the stock's RAM, the calibration copy, the app's hash, the TX-side pins in receive). Then about an hour with you at the radio for steps 6-39 (audio, tuning, keys; `docs/device-runs.md`), at a time you pick, starting with the USB CAT status read while you watch the TX indicator. Default: nothing touches the radio until you say it's ready.
2. Board photos, next time the radio is open (four received 28 Nov 2026: the MCU and `P6`, the DSP and ADDAC corner, the straps and expander block, and the whole top side; findings in `docs/hardware-reference.md`. Still wanted, sharp and square-on, one chip per shot: the RX, ADDAC, LAN, LO and TX_BASE chips, the expander block's markings, the big QFN on the board's edge, the back of the board and the RF/PA board, and a DMR module if one is fitted, with its connector): both sides of the main board, close enough to read the chip markings, saved to `~/Work/pmr171-re/vendor/board-photos/` (local, never committed). Default: chips from the stock image only (roadmap item 2), slower and less certain.
3. Which name your radio shows on the stock firmware's start-up or ABOUT screen (PMR-171, Q900 or another). If PMR-171, I set "RX Filter Model" to 6 in our image's defaults; if you say nothing, receive filters stay off until an SWD read gives the value.
4. A `/usage` reading after the session reset (about 20:19 UTC 29 Nov), with the weekly percentage. The last one, 15% used at 16:59 UTC with 3h20 left, allows two agents at a time.
6. Your call: should CAT 0x54 (the stock's region set) ever change our TX policy region? I recommend no: the region stays a menu setting only, so PC software can't change TX limits. If you say nothing, it stays no.
7. Optional, public: reporting Hamlib's split bug upstream (its set_split sends 0x07 carrying 0x1C instead of a 0x1C frame, so the stock never answers; `docs/reports/hamlib-check.md`). A GitHub issue on Hamlib is public, so it needs your word; I'd draft it for you to post. If you say nothing, no report.
5. TX tests: on your resonant antenna through the ATU, as you said (no dummy load, 29 Nov 2026), with you there, you keying PTT by hand at the lowest power on a frequency you pick, my OK asked for each key-up, the stock firmware first; the VHF and UHF reads need an antenna for those bands too, or they're skipped. Before our own firmware first transmits (release 0.3), I recommend a 50 ohm dummy load rated 20 W or more: if our filter choice were wrong, the antenna would radiate the harmonics, where a load absorbs them. Before that key-up, our filter relays are checked against the stock's over SWD in receive on the same frequencies. Default: our firmware doesn't key TX until you have a load or say go on the antenna.
8. Your call, with my defaults for `tx-protect` (built and merged with these; changing one is a small job): an SWR trip also unkeys (the stock stays keyed with no output); a PA over 70 °C while keyed drops to the lowest power (the stock carries on); the TX timer works at every power level (the stock's, on HF, only at full power); VSWR-THRESHOLD defaults to 3 (the stock's is off).
9. Five calls from `coverage-design` (`docs/reports/coverage-design.md` § Questions; its roadmap changes are in with these defaults, each easy to undo):
   - The web app first, native Linux and Android apps only for what a page can't do? I recommend yes; if you say nothing, it goes that way.
   - A read-only copy of the PG3 SPI flash over SWD in a later device job, no writes? I recommend yes; if you say nothing, its rows wait and the plan assumes 2 MiB.
   - An iPhone app (Apple's yearly developer fee would be yours)? I recommend no for now, iPhones use the LAN page; if you say nothing, no iPhone app.
   - Do internet radio, weather and flights count toward done? I recommend no (not ham radio needs); if you say nothing, they stay outside the measure.
   - The 2-minute `file://` test in `docs/link-plan.md` (desktop Chrome, no radio needed). If you say nothing, the USB-stick route for the web app waits.

## Decisions in force

- 27 Nov 2026, handoff: base on UHSDR, no region lock, no out-of-band check, no model lock; the untraced second TX interlock stays until it's understood. Superseded in part (27 Nov 2026, by the user's opt-in lock settings below).
- 27 Nov 2026, the user: "having the tx lock and region locks in the settings for people to turn on themselves". TX lock and region lock are settings, off by default, each user's own choice. TX is always bounded by what the filters and PA cover; that bound is not a setting. No model lock.
- 28 Nov 2026, the user: "this firmware should be flashable on the tbr-119 and q900 in the future". Per-model facts (filter tables, TX bounds, pins that differ) go in tables keyed by the model id (setting 63, the stock's eight names) and the board variant, never hard-coded; the stock already runs one image for all eight and picks its tables that way. Flash layout and bootloader on those units: unknown until one is read.
- 27 Nov 2026, the user: "we will emulate the functionality, and make heavy improvements" (of the stock firmware). Every stock feature gets a place in ours; `docs/stock-firmware.md` is the list.
- 27 Nov 2026, the user: both repositories private on GitHub ("create the git repos. but private").
- 27 Nov 2026, session: the UHSDR fork is its own repository (`uhsdr/`, branch `pmr171`); the fork's Makefile points at this repo's `firmware/` modules instead of copying them.

- 27 Nov 2026, the user: "opensource firmware working with tx lock and unlock in the settings page, and a region select." Region select is roadmap item 24.
- 27 Nov 2026, the user: the feature list in `docs/roadmap.md` § Goals. Encryption and frequency hopping "are features we will keep and improve on"; "i dont want a lecture about legalities" (`CLAUDE.md`).
- 27 Nov 2026, the user: "add these features to the roadmap ... in the order you think is best." `docs/roadmap.md` is the numbered list, merged.
- 29 Nov 2026, the user: "ok you are project number 1. continue". Rank 1 in `PRIORITIES.md`: agents as needed once a `/usage` reading says Allowed; until then one at a time (`RESOURCES.md` §2).
- 27 Nov 2026, the user: "for now you work non stop one agent at a time." Jobs run back to back, one agent at a time; this also answers the rank question.
- 29 Nov 2026, the user: "when its setup you can use it 24/7." Device runs at any hour once the owner says the radio is set up; flash writes and each TX key-up still need an OK in the thread (`CLAUDE.md`).
- 29 Nov 2026, the user: "i dont have a dummy load. so i will put it on a resonant antenna with atu". TX reads run on the owner's antenna with the owner present (Waiting on me 5, `docs/device-runs.md`).

## Parked

- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue

The one numbered list is `docs/roadmap.md`. The 37 stock gaps are its item 23.

## Routines and reminders

None. Lives only in this session: the `tx-review` and `serial-glue` agents.

## Usage

Limits: the user, about 18:30 UTC 27 Nov 2026, "usage is good". The 5-hour limit was reached about 19:56 UTC 27 Nov 2026, resets 22:40 UTC. Read as allowed then. Rank 1 since 29 Nov 2026, but no reading since 27 Nov and a fresh `/login` on 29 Nov, so one agent at a time until a `/usage` reading. Reading, the owner, 16:59 UTC 29 Nov 2026: "15% used and 3h20 left for reset", read as the 5-hour limit, 15% used, resetting about 20:19 UTC (16:19 Halifax); the weekly share not given. Allowed, rank 1: two agents at a time where they don't share files or builds. Before that no reading; the owner paused the session 03:17-04:02 UTC 28 Nov 2026 (23:17-00:02 Halifax).

- 29 Nov 2026 14:41-14:48 UTC, encoder (Opus high): 30 requests, 1.3M cache reads, 32k out, 0.37M price-weighted, ended at 73k context (`usage.py`).
- 29 Nov 2026 14:52-15:09 UTC, spi4-pll (Opus high): 59 requests, 5.0M cache reads, 74k out, 1.04M price-weighted, ended at 140k context (`usage.py`).
- 29 Nov 2026 15:12-15:32 UTC, eeprom-import (Opus high): 52 requests, 4.1M cache reads, 70k out, 0.93M price-weighted, ended at 135k context (`usage.py`).
- 29 Nov 2026 15:36-15:52 UTC, bk4819 (Opus high): 59 requests, 4.7M cache reads, 77k out, 1.03M price-weighted, ended at 149k context (`usage.py`).
- 29 Nov 2026 15:58-16:08 UTC, pin-pointers (Opus high): 38 requests, 1.9M cache reads, 31k out, 0.43M price-weighted, ended at 79k context (`usage.py`).
- 29 Nov 2026 16:11-16:18 UTC, exp4-pins (Opus high), item 1 of 4 in its budget: 33 requests, 1.1M cache reads, 20k out, 0.28M price-weighted, ended at 54k context (`usage.py`).
- 29 Nov 2026 16:22-16:30 UTC, exp4-range (Opus high): 31 requests, 1.2M cache reads, 25k out, 0.32M price-weighted, ended at 64k context (`usage.py`).
- 29 Nov 2026 16:31-16:46 UTC, exp4-setting (Opus high), its builds stopped waiting on the machine's load: 45 requests, 2.4M cache reads, 34k out, 0.51M price-weighted, ended at 84k context (`usage.py`).
- 29 Nov 2026 16:57-17:03 UTC, usb-update (Opus high): 44 requests, 2.3M cache reads, 37k out, 0.53M price-weighted, ended at 90k context (`usage.py`).
- 29 Nov 2026 17:00-17:08 UTC, swd-reads (Opus high): 26 requests, 1.3M cache reads, 42k out, 0.45M price-weighted, ended at 88k context (`usage.py`).
- 29 Nov 2026 17:05-17:16 UTC, tune-limits (Opus high): 52 requests, 3.3M cache reads, 46k out, 0.68M price-weighted, ended at 106k context (`usage.py`).
- 29 Nov 2026 17:11-17:20 UTC, cat-trace (Opus high): 46 requests, 2.7M cache reads, 49k out, 0.65M price-weighted, ended at 112k context (`usage.py`).
- 29 Nov 2026 17:21-17:28 UTC, usb-trace (Opus high): 43 requests, 2.6M cache reads, 35k out, 0.55M price-weighted, ended at 100k context (`usage.py`).
- 29 Nov 2026 17:30-17:37 UTC, rx-dsp (Opus high): 44 requests, 2.2M cache reads, 35k out, 0.50M price-weighted, ended at 86k context (`usage.py`).
- 29 Nov 2026 17:17-17:43 UTC, store-h7 (Opus high): 39 requests, 2.9M cache reads, 61k out, 0.72M price-weighted, ended at 108k context (`usage.py`).
- 29 Nov 2026 17:38-17:46 UTC, uart-trace (Opus high): 37 requests, 2.2M cache reads, 42k out, 0.55M price-weighted, ended at 106k context (`usage.py`).
- 29 Nov 2026 17:44-17:53 UTC, rx-panels (Opus high): 43 requests, 2.8M cache reads, 42k out, 0.63M price-weighted, ended at 120k context (`usage.py`).
- 29 Nov 2026 17:47-17:57 UTC, cat-fix (Opus high): 39 requests, 2.7M cache reads, 60k out, 0.71M price-weighted, ended at 121k context (`usage.py`).
- 29 Nov 2026 17:54-18:01 UTC, apps-trace (Opus high): 51 requests, 2.6M cache reads, 35k out, 0.54M price-weighted, ended at 87k context (`usage.py`).
- 29 Nov 2026 17:58-18:06 UTC, bw-cat-trace (Opus high): 45 requests, 2.7M cache reads, 41k out, 0.60M price-weighted, ended at 105k context (`usage.py`).
- 29 Nov 2026 18:08-18:16 UTC, dmr-trace (Opus high): 46 requests, 3.0M cache reads, 40k out, 0.64M price-weighted, ended at 116k context (`usage.py`).
- 29 Nov 2026 18:18-18:25 UTC, spectrum-trace (Opus high): 48 requests, 2.4M cache reads, 29k out, 0.49M price-weighted, ended at 86k context (`usage.py`).
- 29 Nov 2026 18:28-18:36 UTC, start-trace (Opus high): 39 requests, 2.3M cache reads, 39k out, 0.54M price-weighted, ended at 101k context (`usage.py`).
- 29 Nov 2026 18:08-18:35 UTC, usb-glue (Opus high): 54 requests, 3.8M cache reads, 49k out, 0.75M price-weighted, ended at 110k context (`usage.py`). Its negtest and boot builds were left waiting on load; stopped by group at 18:42 UTC, the merge check ran them.
- 29 Nov 2026 18:44-18:52 UTC, settings-trace (Opus high): 49 requests, 3.4M cache reads, 44k out, 0.70M price-weighted, ended at 127k context (`usage.py`).
- 29 Nov 2026 18:41-18:55 UTC, hamlib-check (Opus high): 44 requests, 3.2M cache reads, 54k out, 0.75M price-weighted, ended at 127k context (`usage.py`).
- 29 Nov 2026 18:53-19:00 UTC, setup-trace (Opus high): 43 requests, 2.3M cache reads, 33k out, 0.51M price-weighted, ended at 94k context (`usage.py`).
- 29 Nov 2026 19:00-19:06 UTC, radio-trace (Opus high): 30 requests, 1.5M cache reads, 35k out, 0.42M price-weighted, ended at 91k context (`usage.py`).
- 29 Nov 2026 19:06-19:22 UTC, adc-meters (Opus high): 58 requests, 4.9M cache reads, 73k out, 1.02M price-weighted, ended at 147k context; panelsim's two stubs and pinmap left to the coordinator (`usage.py`).
- 29 Nov 2026 19:21-19:27 UTC, settings-trace-4 (Opus high): 37 requests, 1.6M cache reads, 27k out, 0.37M price-weighted, ended at 73k context; three of five items, the rest in settings-trace-5 and gps-trace (`usage.py`).
- 29 Nov 2026 19:29-19:37 UTC, gps-trace (Opus high): 41 requests, 2.2M cache reads, 37k out, 0.53M price-weighted, ended at 102k context; six of seven items, GPS_TRANS into settings-trace-5 (`usage.py`).
- 29 Nov 2026 19:42-19:50 UTC, settings-trace-5 (Opus high): 34 requests, 1.7M cache reads, 42k out, 0.49M price-weighted, ended at 96k context; all five items (`usage.py`).
- 29 Nov 2026 19:55-20:00 UTC, jt-recheck (Opus high): 27 requests, 1.2M cache reads, 26k out, 0.33M price-weighted, ended at 73k context (`usage.py`).
- 29 Nov 2026 19:47-20:06 UTC, codec-bus (Opus high): 50 requests, 4.1M cache reads, 70k out, 0.91M price-weighted, ended at 131k context (`usage.py`).
- 29 Nov 2026 20:01-20:08 UTC, protect-trace (Opus high): 32 requests, 1.3M cache reads, 31k out, 0.37M price-weighted, ended at 75k context (`usage.py`).
- 29 Nov 2026 20:12-20:20 UTC, codec-review (Opus xhigh): 22 requests, 1.2M cache reads, 48k out, 0.46M price-weighted, ended at 92k context (`usage.py`).
- 29 Nov 2026 20:22-20:25 UTC, protect-trace-2 (Opus high): 16 requests, 0.4M cache reads, 16k out, 0.17M price-weighted, ended at 47k context; two of four items (`usage.py`).
- 29 Nov 2026 20:12-20:27 UTC, tx-protect (Opus high): 50 requests, 3.9M cache reads, 64k out, 0.86M price-weighted, ended at 128k context (`usage.py`).
- 29 Nov 2026 20:27-20:30 UTC, protect-trace-3 (Opus high): 16 requests, 0.6M cache reads, 16k out, 0.19M price-weighted, ended at 54k context; item 3 partly (`usage.py`).
- 29 Nov 2026 20:33-20:36 UTC, protect-trace-4 (Opus high): 10 requests, 0.2M cache reads, 15k out, 0.14M price-weighted, ended at 43k context; item 2 partly (`usage.py`).
- 29 Nov 2026 20:37-20:41 UTC, setup-trace-2 (Opus high): 14 requests, 0.5M cache reads, 22k out, 0.23M price-weighted, ended at 60k context (`usage.py`).
- 29 Nov 2026 20:41-20:43 UTC, x6200-research (general-purpose Sonnet): 9 requests, 0.5M cache reads, 8k out, 0.19M price-weighted, ended at 80k context (`usage.py`).
- 29 Nov 2026 20:33-20:44 UTC, bus-fixes (Opus high): 38 requests, 2.1M cache reads, 40k out, 0.51M price-weighted, ended at 85k context (`usage.py`).
- 29 Nov 2026 20:42-20:47 UTC, setup-trace-3 (Opus high): 13 requests, 0.4M cache reads, 26k out, 0.24M price-weighted, ended at 61k context; item 2 not found (`usage.py`).
- 29 Nov 2026 20:50-20:59 UTC, tx-review (Opus xhigh): 28 requests, 1.8M cache reads, 53k out, 0.58M price-weighted, ended at 113k context (`usage.py`).
- 29 Nov 2026 20:57-21:01 UTC, x6200-deep-dive (Sonnet, general-purpose): 14 requests, 1.0M cache reads, 20k out, 0.35M price-weighted, ended at 118k context (`usage.py`).
- 29 Nov 2026 20:50-21:08 UTC, serial-glue (Opus high): 49 requests, 3.9M cache reads, 66k out, 0.88M price-weighted, ended at 139k context (`usage.py`).
- 29 Nov 2026 21:04-21:15 UTC, coverage-design (Opus xhigh): 25 requests, 1.5M cache reads, 64k out, 0.61M price-weighted, ended at 118k context (`usage.py`).
- 29 Nov 2026 21:16-21:19 UTC, setup-trace-4 (Opus high): 15 requests, 0.5M cache reads, 18k out, 0.20M price-weighted, ended at 55k context (`usage.py`).
- 29 Nov 2026 21:15-21:32 UTC, tx-fixes (Opus high): 55 requests, 4.4M cache reads, 64k out, 0.91M price-weighted, ended at 128k context (`usage.py`).
- 29 Nov 2026 19:29-19:37 UTC, audio-out (Opus high): 36 requests, 1.7M cache reads, 30k out, 0.41M price-weighted, ended at 76k context; items 2-3 stopped on the codec-bus finding, into codec-bus (`usage.py`).
- 29 Nov 2026 19:08-19:15 UTC, settings-trace-3 (Opus high): 40 requests, 2.0M cache reads, 37k out, 0.48M price-weighted, ended at 89k context; it built its own call-graph helpers (about 20 calls), now `tools/stock-ana.sh` reach, path and listing (`usage.py`).
- 29 Nov 2026 19:02-19:07 UTC, settings-trace-2 (Opus high): 50 requests, 2.7M cache reads, 33k out, 0.54M price-weighted, ended at 95k context; out of calls with five of nine items done (`usage.py`).
- 29 Nov 2026 14:18-14:34 UTC, keys second agent (Opus high): 60 requests, 4.6M cache reads, 70k out, 0.99M price-weighted, ended at 141k context (`usage.py`).
- 28 Nov 2026 05:21-05:26 UTC, keys (Opus high), stopped by the pause: agent-a0b7d36e9767cdf9 req    15  read     0.3M  w5m  0.03M  w1h  0.00M  in      0k  out      7k  EQ   0.11M  now   31k  claude-opus-5-5 (`usage.py`).
- 28 Nov 2026 05:00-05:17 UTC, audio-sai (Opus high): 64 requests, 5.8M cache reads, 86k out, 1.20M price-weighted, ended at 165k context (`usage.py`).
- 28 Nov 2026 04:43-04:54 UTC, synth-match (Opus high): 41 requests, 2.3M cache reads, 46k out, 0.57M price-weighted, ended at 97k context (`usage.py`).
- 28 Nov 2026 04:28-04:41 UTC, synth (Opus high): 63 requests, 4.2M cache reads, 55k out, 0.84M price-weighted, ended at 125k context (`usage.py`).
- 28 Nov 2026 04:07-04:24 UTC, rx-switch (Opus high): 60 requests, 5.5M cache reads, 82k out, 1.17M price-weighted, ended at 164k context (`usage.py`).
- 28 Nov 2026 02:53-03:13 UTC, expander-bus (Opus high): 55 requests, 4.9M cache reads, 80k out, 1.08M price-weighted, ended at 158k context (`usage.py`).

- 28 Nov 2026 02:35-02:49 UTC, full-pins (Opus high): 43 requests, 3.3M cache reads, 62k out, 0.80M price-weighted, ended at 134k context (`usage.py`).
- 28 Nov 2026 02:17-02:34 UTC, main-screen-2 (Opus high), resumed once for 30 calls: 87 requests, 7.6M cache reads, 56k out, 1.20M price-weighted, ended at 138k context (`usage.py`).
- 28 Nov 2026 02:02-02:16 UTC, main-screen (Opus high): 69 requests, 6.0M cache reads, 68k out, 1.12M price-weighted, ended at 142k context (`usage.py`). Stopped at its budget with the scenes failing; main-screen-2 carries on.
- 28 Nov 2026 01:28-01:45 UTC, eeprom-guard (Opus high): 55 requests, 4.1M cache reads, 54k out, 0.84M price-weighted, ended at 132k context (`usage.py`). Its merge checks waited behind the other project's builds until the gate became load-based.
- 28 Nov 2026 01:07-01:27 UTC, calib-format (Opus high): 48 requests, 3.6M cache reads, 73k out, 0.89M price-weighted, ended at 144k context (`usage.py`).
- 28 Nov 2026 00:40-01:03 UTC, panel-ui (Opus high): 61 requests, 5.6M cache reads, 90k out, 1.25M price-weighted (`usage.py`).
- 28 Nov 2026 00:11-00:33 UTC, tx-policy (Opus high): 46 requests, 3.1M cache reads, 60k out, 0.74M price-weighted, ended at 106k context (`usage.py`).
- 27-28 Nov 2026 23:59-00:10 UTC, swd-runner (Opus high): 24 requests, 1.4M cache reads, 67k out, 0.58M price-weighted, ended at 92k context (`usage.py`).
- 27 Nov 2026 23:41-23:58 UTC, first-boot (Opus high): 54 requests, 4.0M cache reads, 67k out, 0.87M price-weighted, ended at 119k context (`usage.py`). Resumed once to hold the other SPI2 selects high.
- 27 Nov 2026 23:22-23:36 UTC, rf-switch (Opus high): 49 requests, 3.5M cache reads, 62k out, 0.83M price-weighted, ended at 141k context (`usage.py`).
- 27 Nov 2026 19:55 and 23:08-23:20 UTC, board-io (Opus high): 59 requests, 4.7M cache reads, 54k out, 0.96M price-weighted, ended at 134k context (`usage.py`). Stopped once by the 5-hour limit, resumed after the reset.
- 27 Nov 2026 19:37-19:51 UTC, board-chips (Opus high): 48 requests, 3.7M cache reads, 70k out, 0.97M price-weighted, ended at 141k context (`usage.py`). One network drop, resumed.
- 27 Nov 2026 18:58-19:21 UTC, pin-map (Opus high): 44 requests, 4.1M cache reads, 107k out, 1.14M price-weighted, ended at 160k context (`usage.py`). unicorn installed for it, unused, removed.
- 27 Nov 2026 18:37-18:50 UTC, bsp-flash (Opus high): 36 requests, 1.9M cache reads, 43k out, 0.50M price-weighted (`usage.py`).
- 27 Nov 2026 18:32-18:36 UTC, stock-features (Sonnet): 17 requests, 0.6M cache reads, 18k out, 0.24M price-weighted (`usage.py`).
- 27 Nov 2026 18:00-18:12 UTC, cat-glue: 46 requests, 2.9M cache reads, 45k out, 0.64M price-weighted (`usage.py`).
