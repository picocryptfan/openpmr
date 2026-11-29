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

My last message: about 16:59 UTC 29 Nov 2026, "15% used and 3h20 left for reset", after "check agin you should be the only project now" (16:57) and "ok you are project number 1. continue" (14:17), after "forget that, just pause your work for now" (05:23 UTC 28 Nov 2026).

- State: `master` has handoff steps 1-2, `bsp-flash` (flash layout and guard, fork `pmr171` `7f463a88`), `pin-map` (`accbeb6`), the roadmap (`2cbd7a2`) and `board-chips` (`0a50b97`) `board-io` (`9f3b976`) `rf-switch` (`7451b5c`) `first-boot` (`d9329e1`, fork `pmr171` `7c2a3deb`) `swd-runner` (`0eb395c`) `tx-policy` (`fa4c791`, fork `pmr171` `5c00ac49`) `panel-ui` (`883d28e`, fork `pmr171` `af79e11e`) `calib-format` (`24793d9`) `eeprom-guard` (`b92c298`, fork `pmr171` `b09cc94b`) `main-screen` (`509894a`, fork `pmr171` `6e91d40d`) and `full-pins` (`87750d0`, fork `pmr171` `bf604948`) `expander-bus` (`3e924ec`, fork `pmr171` `690da9ff`) `rx-switch` (`a942e5f`, fork `pmr171` `be4d2bb3`) `synth` with synth-match (`809e9d6`, fork `pmr171` `a18d994b`) `audio-sai` (`c0bf955`, fork `pmr171` `348e1fab`) `keys` (`3357c43`, fork `pmr171` `a8e61ed5`) `encoder` (`285a168`, fork `pmr171` `f96ab572`) `spi4-pll` (`2a43ec7`, fork `pmr171` `7135436c`) `eeprom-import` (`d1966f2`, fork `pmr171` `c6221d9c`) `bk4819` (`52950c7`, fork `pmr171` `895f9705`) `pin-pointers` (`25b4dd4`, fork `pmr171` `b95671be`) `exp4-pins` item 1 (`12f72c4`) `exp4-range` (`18521f5`) `exp4-setting` (`2048ddb`, fork `pmr171` `9974ecb9`), `usb-update` (`0556b49`), `swd-reads` (`00b5ce6`), `tune-limits` (`8ae8316`, fork `f333c603`), `cat-trace` (`19b0968`), `usb-trace` (`2c294f7`). Both repositories private and pushed.
- Pin map: `docs/pin-map.md`, 97 pins from the stock image; the TX-side pins wait on an SWD check. The stock bootloader checks only the app's initial stack pointer; our image passes.
- Chips (`docs/reports/board-chips.md`): BK4819 on SPI2, eight PCA9555-class expanders on a soft I2C bus (PH7/PH8, likely band, filter and PA switching), SPI NOR, an accelerometer. Unknown: the SPI4 device (24-bit words, probably a PLL), the codecs, the display bus. Clocks: 16 MHz HSE, SYSCLK 400 MHz. PC13 holds power; battery on PA6.
- Board I/O (`docs/reports/board-io.md`): display ST7789V on SPI2 (select PD7, D/C PI8, backlight PD2, reset on expander 0 bit 5), 320x240. Six direct key pins and four expander key bits, not yet named; encoder and power button not traced.
- RF (`docs/reports/rf-switch.md`): low-pass relays on expander 3 (2.7 to 108 MHz), a band-pass/path bank on expander 7 (13 ranges, 2.7-700 MHz), a Si5351-class synthesizer, the SPI4 chip still unknown. Keying: LEDs, expander groups, then PB1 (HF, guess) or PA9 (VHF/UHF, guess); all TX-side items wait on SWD.
- Boot test (`docs/reports/first-boot.md`): `tools/build-uhsdr.sh firmware-pmr171-boot` builds a 10.8 KB image that holds power, starts the panel and keeps a heartbeat at `0x20000000`; it touches 11 allow-listed pins (the SPI2 selects held high), and `tools/check-pmr171-pins.py` fails the build otherwise. TX code is not in the image. Not run on the radio.
- SWD runner (`docs/device-runs.md`): `tools/swd/run.py <row>`, rows probe, gpio, stock-ram, heartbeat, verify-app (read-only) and restore-app, flash-boot-test (need `--write`, sectors 1-13 only); guards: no other openocd, probe answers, 3.0-3.4 V, Cortex-M7 and ID 0x450, readout protection level 0 for flash rows. 32 tests against a stand-in; not run on the radio.
- TX policy (`docs/reports/tx-policy.md`): `firmware/txpolicy/` checks the hardware bound (fixed, provisional rows 1.8-54, 144-148, 300-400, 420-450 MHz), then TX lock, then region lock; regions ITU 1-3, Canada, US. In the fork: Configuration › TX Lock, Region Lock, Region, all off or none by default, saved (ids 432-433). Not run on the radio.
- Panel (`docs/reports/panel-ui.md`): the ST7789V is UHSDR display type `DISPLAY_ST7789V_SPI` under `-DPMR171_BOARD`; `~/Work/.venv/bin/python -I tools/panelsim/check.py` builds the fork's LCD code on the host and writes the boot and test screens as PNGs to `build/panelsim/`; UHSDR's whole `ui_driver.c` (built for the H7, run under `qemu-arm-static`, 83 stubs) draws the main screen in three more scenes (`docs/reports/main-screen.md`). The touchscreen probe is off on this board; its start-up still drives PA9 (full-pins). The pin check breaks if LTO inlines `boot_pins` into `main` (`noinline` holds it for now).
- Calibration (`docs/reports/calib-format.md`): sector 14 is the stock's user store (channels, APRS, DMR, network; one block, magic 1, no checksum, rewritten whole), sector 15 an older copy; `firmware/calib/` and `tools/calib/` parse it. The calibration is in UHSDR's config store on a 24xx I2C EEPROM, cached by the stock in RAM at `0x2405d994`; ids for frequency 75, S-meter 379, voltmeter 178, PA bias 7, IQ, power per band 97-131, SWR coupling. The stock's setup screen has user, agent and factory levels behind codes.
- EEPROM (`docs/reports/eeprom-guard.md`): a 24xx at 0xA8 (7-bit 0x54, high confidence) on the soft I2C bus PH7/PH8 shared with the expanders (medium-high). With `-DPMR171_BOARD` every EEPROM writer and the probe are compiled out; `tools/check-pmr171-eeprom.sh` fails the `firmware-pmr171` build if one returns. SWD row `eeprom-cache` (read-only) saves the stock's 0x49A-byte RAM copy locally; not run on the radio. Our firmware reads it once at boot, never writes it, and imports the 73 of the stock's 184 calibration settings whose UHSDR meaning and range match (`docs/reports/eeprom-import.md`; setting 435 marks the import); the rest wait on the stock's setup screens.
- Full-image pins (`docs/reports/full-pins.md`): `tools/check-pmr171-pins.py --full` with the allow-list in the fork's `drivers/pmr171/pmr171_full_pins.h`, run by `firmware-pmr171`; 18 pins, no TX-side pin outside `RadioManagement_SwitchTxRx`, no PH7/PH8 yet; `firmware-pmr171-negtest` puts the touch start-up back and must fail. Power hold is PC13 as the stock does; unset key and paddle pins read as released. I2C has no pins, so the oscillator and codec probes time out.
- Expander bus (`docs/reports/expander-bus.md`): `firmware/softi2c/` (PH7/PH8 open-drain, about 100 kHz; writes to 7-bit 0x50-0x57 refused at the bus, reads there with at most two address bytes) and `firmware/expander/` (the stock's start-up table for the eight expanders; `expander_set` refuses moving a TX-side bit off its receive level). The fork runs the start-up and the panel reset from board start-up; the full image touches 20 pins. A 200,000-call fuzz puts no write cycle on the EEPROM model.
- Receive filters (`docs/reports/rx-switch.md`): `firmware/rfpath/` picks the low-pass relays (10 ms coil pulses, unchanged settings not re-pulsed), the band-pass/path pattern and exp 3 bits 2-3 per frequency, only through `expander_set` on expanders 3 and 7. The stock picks its tables by the model id (63, "variant B", likely 6 for a PMR-171) and a value read from expander 6 at start-up ("variant A", 2 on this board, one anchor); the region setting (34) picks overrides. In the fork: "RX Filter Model", unset by default, so no filter switches until it's set.
- Synthesizers (`docs/reports/synth.md`, `synth-match.md`): the Si5351 is on the PH7/PH8 bus at 7-bit 0x60 with a 26 MHz crystal, and is not the receive LO: the SPI4 PLL tunes receive on every range. Our image starts it in the stock's receive state (CLK0 26 MHz, CLK1 22 MHz, likely the BK4819's and the PLL's references; CLK2 off) from `firmware/si5351/` (integer math), and a frequency change writes nothing to it. CLK2 is 4 x the TX IF (Hz, 45-200 MHz, default likely 45 MHz) in transmit only; the stock's plan puts the PLL above the chip's 900 MHz rating for an IF above 150 MHz, for the TX keying job to decide. 0x22 on the bus is an RDA5807-class FM receiver.
- Receive LO (`docs/reports/spi4-pll.md`): the SPI4 PLL on PB10 is a fractional-N part, not yet named (Si4112/Si4133, ADF41xx, LMX257x/259x, ADF435x and MAX287x ruled out), with an 88 MHz reference; the stock copies an 8-range table (to 2400 MHz) from flash at start-up. LO = tune frequency, plus 132 MHz below 64 MHz (HF to a 132 MHz IF): the arithmetic is certain, that it feeds the mixer medium. `firmware/spipll/` builds the words and the fork tunes it beside the Si5351 on every frequency change. The expander 4 step was left out whole; bk4819 and exp4-pins drive its receive bits.
- BK4819 (`docs/reports/bk4819.md`): the stock never reads it and tunes it only in transmit, so in receive it is switched on and never tuned (its receive role: likely none, low-medium). Our image sends its start-up and receive-on after the SPI4 tune, serialized with the display on SPI2, and `firmware/bk4819/` refuses 0x30 with bits 1-3 set and any nonzero 0x36. Expander 4: pin 7 and the band code (9-12 below 60 MHz) driven in receive, `tx_side` now holds pins 8 and 15. From 60 MHz up the stock writes pins 3-2 instead of 12-11, by range and variant A only (exp4-range, high confidence), and ours now does the same. pin-pointers found the step's second argument is a setting byte, not the TX state: it picks pins 15, 7, 8. exp4-setting: it is an A/B toggle (item 4 of a five-item knob panel, saved, also set by a remote command); A gives pins 15, 7, 8 = 0 1 0, B gives 1 0 1, and ours holds A. What A and B select is unknown (likely an RF switch's two lines); no TX path writes it (medium). The pin check now walks code reached through pointers (746 functions, from 552) and fails an exception never seen; exp4-pins: the PG4 read it reported is UHSDR's touch panel code, not the BK4819 bus check (pinmap had that one right); the check now looks past branches for a read's pin and records 14 reads (it missed encoder B before). exp4-setting compiled out UHSDR's touch panel code (its coordinate read could run a touch exchange on SPI2) and made the check record the PE4 read.
- Audio (`docs/reports/audio-sai.md`): the stock uses SAI2 only, 48 kHz: block A master transmit (MCLK 12.288 MHz), block B slave receive synchronous to A, 32-bit I2S, two slots; IQ and audio share the one stream (`CODEC_NUM 1`). One stereo codec, likely in pin-set mode: no control bus. Our image's SAI start-up matches, and `tools/saicheck` (run by `firmware-pmr171`) holds it. Mute and amplifier bits not traced.
- Keys (`docs/reports/keys.md`): a 28-key diode matrix on six lines (PD13, PH6, PB4, PB3, PE5, PE4) plus PC8, PB2 (BAND) and PG9 (MENU), read by our image through `firmware/keys/`; short press under 1500 ticks, long at 1500 (tick taken as 1 ms, a guess). The encoder is PD4 (A, both edges) with PD5 (B), wired on EXTI 4 into UHSDR's dial (`docs/reports/encoder.md`); PD4 stays on the TX-side list, allowed only as that input (the coordinator, 29 Nov 2026), and the negtest proves an output on it fails. Direction and edges per detent are guesses until the SWD read. The power button and nine key codes wait on an SWD read with keys held (list in `docs/hardware-reference.md`).
- Paused by the owner 05:23 UTC 28 Nov to 14:17 UTC 29 Nov 2026. `keys` stopped then at call 13 with only its report pushed (`8bc21ee`); a fresh agent carries on from it.
- Stick update (`docs/reports/usb-update.md`, `docs/install.md` draft): the stock bootloader updates from `FW-NEW.bin` only with the PB2 key held at power-on (BAND by the stock's key table, `docs/reports/keys.md`; the manual says Power; a device run settles it), erases sector 1 up to the file's last sector, never sector 0, no CRC or read-back; `tools/make-update.py` builds and pads our file (568 KB, sectors 1-5). With sector 0 intact the stick can always reinstall.
- SWD reads (`docs/reports/swd-reads.md`): rows `tune`, `keys`, `encoder`, `audio` added, read rows now take plain commands only; the first session is one 39-step checklist in `docs/device-runs.md`, about 50-60 minutes.
- Tuning (`docs/reports/tune-limits.md`): the dial, band keys and knob reach 100 kHz-2 GHz, the stock's own clamp, from `firmware/rfpath/rfp_tune` keyed by model; the SPI4 PLL, the receive LO, is tuned across the whole range in the host tests (the Si5351 is not the LO and stays in its receive state); WFM and a device check remain. UHSDR's FT-817 CAT stops at 999.99999 MHz.
- CAT (`docs/reports/cat-trace.md`): the stock's CRC and framing match ours; it echoes the request for nearly every set command and unknown command (ours is silent), remaps 0x00-0x08 by data byte, answers 0x2D, 0x53, 0x54, 0x66, and 0x67 sets the model id. The addresses in `cat_proto.h` came from `FW-NEW.bin` and are wrong for the radio's image.
- USB (`docs/reports/usb-trace.md`): the stock's USB-C device is UHSDR's OTG_FS composite (CDC-ACM and UAC1, 48 kHz 16-bit stereo, PA11/PA12) with its own ids and strings. Ours needs the ids and strings keyed by model, A5 A5 packets routed to `firmware/cat`, and the USB/SDR audio-or-IQ setting.
- Running: `store-h7` (`docs/briefs/store-h7.md`), pmr171-dev, Opus high, worktree `~/Work/pmr171-wt/store-h7` with the fork at its `uhsdr/`, from the tune-limits merge, started 29 Nov 2026 17:17 UTC. Beside it, `rx-dsp` (`docs/briefs/rx-dsp.md`, roadmap 14, 15, 19), worktree `~/Work/pmr171-wt/rx-dsp`, no fork and no build, started 29 Nov 2026 17:30 UTC. If a report never lands: check the branch against the brief's Done when and restart it from there.
- Next, no device, back to back: `store-h7` must land before any device run of our firmware (its brief: the store's H7 flash writes look unaligned and rewrite programmed flash words). Then `cat-fix` (17, brief written, `firmware/cat` only, no build: the echoes, remaps, band table and missing replies), `adc-meters` (16 and 22's sensing, brief written), `usb-glue` (17-18, fork, builds: usb-trace's change list and cat-stock item 3; brief to write), `audio-out` (11, brief written: speaker and handset volume and mute, since the codec has no bus and UHSDR's volume writes do nothing). TX bound table (20) waits on the PA limits. Device items (4, 5) wait on Waiting on me 1.
- Open: none.

## Waiting on me

1. Device hours and an OK for a read-only SWD run: radio on its battery running the stock firmware, ST-Link on `P6` (it's unplugged now). It saves the stock's copy of the calibration (the flash backup doesn't hold it), confirms the TX-side pins (steps in `docs/reports/pin-map.md` § Device steps) and comes before roadmap items 4 and 5, which also need your OK for each flash write. Default: no device run; no-device jobs carry on.
2. Board photos, next time the radio is open (four received 28 Nov 2026: the MCU and `P6`, the DSP and ADDAC corner, the straps and expander block, and the whole top side; findings in `docs/hardware-reference.md`. Still wanted, sharp and square-on, one chip per shot: the RX, ADDAC, LAN, LO and TX_BASE chips, the expander block's markings, the big QFN on the board's edge, the back of the board and the RF/PA board): both sides of the main board, close enough to read the chip markings, saved to `~/Work/pmr171-re/vendor/board-photos/` (local, never committed). Default: chips from the stock image only (roadmap item 2), slower and less certain.
3. Which name your radio shows on the stock firmware's start-up or ABOUT screen (PMR-171, Q900 or another). If PMR-171, I set "RX Filter Model" to 6 in our image's defaults; if you say nothing, receive filters stay off until an SWD read gives the value.
4. A `/usage` reading (session and weekly percentages), so the pace can match the limits; until then one agent at a time.
5. For release 0.3, not yet: a 50 ohm dummy load rated 20 W or more, and you present for TX tests.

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

## Parked

- GPLv3 compliance letters (handoff, 27 Nov 2026).

## Queue

The one numbered list is `docs/roadmap.md`. The 37 stock gaps are its item 23.

## Routines and reminders

None. Lives only in this session: the `store-h7` and `rx-dsp` agents.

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
