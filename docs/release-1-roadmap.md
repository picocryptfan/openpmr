# Release 1: the first public release

Written 3 Dec 2026 02:25 UTC by the coordinator, after the owner's "We got a ton of interest so lay me out a roadmap for the first release". A proposal until the owner says yes. It covers the first release and 1.0: `docs/roadmap.md` keeps the full list. What 1.0 stable means is set in the section "1.0 stable" below (16 Dec 2026); it replaces this document's earlier line that 1.0 stays the whole of `docs/coverage.md`, which now comes in 1.x.

## Where we stand
Brought up to date 16 Dec 2026 from `docs/reports/stable-plan.md`, README and `docs/reports/power-run-16dec.md`. The 3 Dec text it replaces said no key-up, no stick install and no kept settings had been tried.

- Our image runs on the radio: screen, spectrum, waterfall and receive audio (the owner, 1 Dec 2026: "The sound is great"); on 15 Dec, receive and audio on 80, 40 and 20 m, and every mode set and read back by CAT and by the link (README).
- TX has been keyed on the radio: FM on 40 m, step 25, read 23-25 W on the owner's meter (STATUS, 15 Dec). On 16 Dec the owner measured FM and CW at step 25 on every HF band from 160 m to 10 m (`docs/reports/power-run-16dec.md`, through an external tuner): FM gave 14 W on 160 m, 27 W on 80 m and 19 to 23 W on 60 m to 10 m; CW gave 4 to 22 W, lowest on 30 m and 15 m, where the external tuner could not tune, so those two may not be the radio's output. SSB, AM and the digital modes are not measured. The SWR trip was seen acting: on 60 m at SWR 4 it tripped very quickly (16 Dec). The other protections are merged and never seen to act.
- Installing by USB stick and going back to stock V3.7.2 by stick were done on 7 Dec 2026 and checked byte for byte against the radio's original backup; the update over the cable from the app and from `pmr171 fw update` on 6 and 7 Dec (README). Each way twice, with sectors 0, 14 and 15 and the EEPROM read after each, is still to run on the candidate's file.
- The Linux desktop app connects, controls and updates the radio (README). Not known: a Windows build, and test.11's web app on the radio.
- Of the rows of `docs/coverage.md` with a state (75, counted in stable-plan): 0 done on the radio, 31 merged and host-tested, 7 in progress, 30 planned, 7 not planned.
- Not yet tried on the radio: the tuner's relays, VHF and UHF TX, settings kept after power-off, the power meter's scale set.
- So the release still waits on tests on the radio, which need the owner's time, more than on code.

## 1.0 stable (the owner's answers, 16 Dec 2026)

`docs/reports/stable-plan.md` (PR #49) proposed what 1.0 stable should mean and what must be finished. The owner answered its questions on 16 Dec 2026 (about 05:10 UTC): "1. Yes. Including the changes above. 2. Yes. 3. Yes 4. No. 5. Yes, but what is our current time limit? 6. Yes 7. Yes. We should also review we are using the storage efficently." The changes above: "We can use our method of tuning if its reliable." and "Swr trip appears to work." Also: "The 80m limit can remain until we have figured out heat protections. But ideally I want our power output setting in watts to decide the power output in bands".

What that settles:
- **1.0 is the core** below; the rest of `docs/coverage.md` comes in 1.x, one finished feature per release. Our own tuner search may be the default once the radio shows it reliable. The SWR trip was seen acting (60 m, SWR 4, 16 Dec).
- **The phone app and Bluetooth control come after 1.0.** The web app and the Linux and Windows desktop apps are in 1.0.
- **VHF and UHF TX are in 1.0** (vu-trace, test row 21, then the job that sets the confirm).
- **No tester gate and no clean window.** The 2-week window with 5 to 10 testers is dropped, and so is a one-week wait with no new bugs (the owner, 22 Dec 2026: "We won't do the 1 week bug free wait."). 1.0 is tagged after the candidate's tests pass on its exact file and Aram has checked the finished TX work, on the owner's word (`LAUNCH.md`; `CONTRIBUTING.md`: a release goes out when both maintainers agree). Phase F below stays the way to bring in testers for the first public release, with no required length.
- **A duty-cycle limit and temperature derating are in 1.0** (`pa-derate`, after the heat run). The TX timer today stops a key-up after 40 to 60 s or 2, 3, 5 or 10 min, or is off; its default is 60 s (setting 437). No duty-cycle limit exists yet.
- **UHSDR parts are rewritten before 1.0 only where a fault was seen on the radio.** The rest of work-plan phase 2 comes after 1.0.
- **A tuner match memory per part of a band, and a review of how the storage is used**: job `tuner-memory` (brief `docs/briefs/tuner-memory.md`).
- **The 80 m limit is gone** (30 Dec 2026, `docs/reports/full-power.md`): 80 m has the drive of its step, as every band. The aim is that the power setting in watts decides the output on every band (`pwr-table`, `pwr-watts`).

What 1.0 stable means: a release for any PMR-171 owner, not only testers, installed from the Releases page by USB stick with no SWD probe. Owners can rely on:
- going back to stock by the same stick, with their calibration and stock settings untouched;
- receive on every band and mode the stock covers;
- TX in SSB, CW, AM, FM and the digital modes on every band their TX range allows, at the watts they set, within 10 % of an outside meter (`docs/reports/power-watts.md`'s check), VHF and UHF included;
- every protection (SWR, watts, PA temperature, supply, TX timer, duty cycle and derating) seen to act on the radio;
- the tuner doing what the stock's does, with our search as the default once it is shown reliable, and a match memory per part of a band;
- full control from the laptop apps over USB, and the web app;
- settings and channels kept through power-off, with the storage reviewed;
- a manual.

Must be finished, by area (state: the stable-plan's, 16 Dec; "not known" where it said so):
- TX and protections: watts set on every band; CW gave 4 to 22 W by band against FM's 14 to 27 W at step 25 (16 Dec 2026, `docs/reports/power-run-16dec.md`; cause open); 10 m FM (issue #15); one always-on watt limit (`watt-protect`); the PA temperature limit setting (`pa-temp-limit`); the supply trip (`supply-guard`; a supply-current stop is not needed, the owner's yes to Q45, 20 to 22 Dec 2026); each refusal shown without keying (`protect-forced`); channel power at any step (`chan-power`); dots after a key-up; the TX range's three choices seen on the radio (not known).
- Power meter: the forward scale (setting 876) set; reflected power and SWR shown where today about 1.0 shows where 1.9 was real; one power setting in watts on every band (`pwr-table`, `pwr-watts`, `pa-record`), 20 W on each band within 10 %.
- Tuner: rows that differ from the stock (tuner-plan §1); the relays tried on the radio; `tune-ui`, `link-tune`, `tuner-auto`; the match memory.
- Receive and modes: the receive rows owed (STATUS Pick up here); the S-meter against a known signal; the decoders that showed nothing (PSK31, APRS, NAVTEX; JS8 never decoded a real signal); sideband free in every mode and kept through power-off; the settings store's first start after an install.
- Apps and link: the web app on the radio (not known); keypad entry and RIT/XIT over the link; every setting from the app (work-plan phase 5.1).
- Updating and recovery: test-record Group A on the candidate's file; the flash room (the store move, then `layout-11`); an unknown board running receive only.
- Docs: the manual; README's lists; this roadmap and `docs/coverage.md` kept current; the release tools' gaps (`docs/release-checklist.md`).
- Sign-off: the co-maintainer (aramder) has checked the finished TX work before 1.0 is tagged, as both maintainers agreed (#49).
- CI (issue #9): the two firmware builds and the host tests run on each pull request; radio tests stay as they are, run by hand.
- Testing: the radio rows owed (tx-plan §2 rows 1-21, tuner-plan §2 rows 1-8, power-watts' per-band rows, the heat run), then the must-pass set on the candidate's exact file.

Can wait for 1.x or later: the phone app and Bluetooth control; Ethernet and remote over the internet; hopping and encryption on air (parked by the owner until after a stable release, TX hops stay refused); DMR jobs; our own Hamlib driver; the 30 planned coverage rows, one finished feature per release; more power or a PA limit above 70 C; tests on a TBR-119 or Q900.

Order of work and the radio sittings: `docs/reports/stable-plan.md` § 4 (nine sittings with the owner at the radio, each key-up told to the owner first).

## Beta 1 now: TX working and every app (8 Dec 2026)

The owner, 8 Dec 2026: "We need to do a release first with tx working and all the apps we have built so far." Published so far: only test.5 and test.6, both pre-releases; test.7 and test.8 were built, not published. No build has switched TX yet: `Board_EnableTXSignalPath` has been a stub since 27 Nov 2026 and the mic PTT isn't read (`docs/reports/ptt-trace.md`).

TX, in order, each step after the one before:
1. tx-static (running): the stock's PTT input and its TX switching sequence, from the stock files.
2. ptt-pin and tx-switch (Opus high): read the mic PTT and switch TX as the stock does; tx-indicator (running): the on-screen TX sign and every refusal shown.
3. An Opus xhigh review of the TX path, traced end to end with file:line (GUIDE §5).
4. With the owner there, the P6 wires secured: the stock keyed with SWD reads to confirm the pins, then our build.
5. T0-T8 of `docs/test-record.md` on our build, each key-up with the owner's OK.

In the build: the radio's apps on master (ABOUT, GPS, FT8, TEXT, APRS, HFSS, VSWR, LINKS, KEYS, A-CALL, MUSIC, DMR), the web app, the desktop app (`app/`), battery-colour, the `development/` folder (hidden settings, hardware dump). Held out: store-v2 until its device run passes (the owner's OK). Then `docs/release-checklist.md` steps 1-7; the tag needs both maintainers' agreement (`CONTRIBUTING.md`) and publishing needs the owner's word.

## The owner's decisions (3 Dec 2026)

- "You can have agents working on features getting them ready while we put effort into tx tests and USB flashing. As long as its safe to recover to stock via USB we will release it"
- Of frequency hopping and encryption: "We will keep and improve it"

## The plan: Beta 1

The owner and the coordinator work on the TX tests and USB flashing; agents get features ready beside them. Beta 1 goes out once going back to stock by USB is proven safe. The release notes list each feature as tried on the radio or not yet. A beta, not 1.0, because no one but us has used it yet.

A second gate, recommended, which holds unless the owner says otherwise: the TX protections pass on the radio before release, since going back to stock can't undo a damaged PA.

## What Beta 1 holds

Must pass on the radio before release:

1. **Install and the way back:** our image by USB stick, and the stock back by the same stick from Guohetec's own `FW-NEW.bin` (kept locally), each done twice. Sectors 0, 14 and 15 and the serial EEPROM unchanged after each (read over SWD). On a board it doesn't know (an unknown variant, an expander missing), our image runs receive only. The stock is one firmware for all three models (`docs/reports/board-check.md`), so a TBR-119 or Q900 built like a PMR-171 reads as one: Waiting on me 24.
2. **TX protections, unlocked by default:** the TX range's three choices (filters as the default), TX lock and region; the filter relays matching the stock's; power per band at each step from the unit's calibration; the SWR, temperature, battery and TOT trips each seen to act.

Ships as ready, each marked tried on the radio or not:

3. **Receive:** 160 m to 70 cm in SSB, CW, AM and FM, plus broadcast FM; the unit's calibration (S-meter, frequency); the noise tools (both NRs, NB, manual notch); the new screen as the mockup; settings and channels kept after power-off.
4. **Transmit:** the tuner, the SWR sweep, the CW keyer.
5. **Control from a laptop, no other software:** the web app over USB-C (control, settings, spectrum and waterfall, channel backup); CAT for Hamlib, flrig and the stock PC software; USB audio.
6. **Frequency hopping and encryption, kept and improved:** key slots, the Keys screen, the hop pattern and the cipher between our radios and apps; tried on air once there is an SDR or a second radio (Waiting on me 22).
7. **FT8 and FT4**, and whatever else the agents finish in time.

Later betas: updates by cable from the web app (device test 1 decides); Bluetooth control and the phone; JS8, APRS and FreeDV; the LAN; data modes; the rest of `docs/coverage.md`. TBR-119 and Q900 once a unit can be tested.

## Phases

| phase | what | who | done when |
|---|---|---|---|
| A. the base | image AA on and the Image Z checks; device test 1; the first stick installs and the way back, twice each | owner there, about 3 short sessions | each works, or its fix is in |
| B. features, beside A to D | the agent jobs below | agents, no owner | each merge check passes |
| C. receive | each band and mode, the noise tools by ear, power off and on | owner listening, about 2 sessions | the receive rows pass |
| D. transmit | relays checked over SWD with no key-up; then at the lowest power, the stock first and ours after, each key-up with the owner's OK: power per band, each trip, the tuner, the sweep | owner there for every key-up, about 3 sessions | the TX rows pass |
| E. candidate | a build from tagged commits, the stick file with its SHA-256, source archives of both repositories, the must-pass set run on that exact file (steps: `docs/release-checklist.md`) | coordinator; the owner's OK to flash it | every must-pass row passes |
| F. testers | the candidate and its source to 5 to 10 owners from the interest, for 1 to 2 weeks; each bug becomes a test row (no required length for 1.0: 16 Dec 2026) | the owner picks them | no open bug that bricks, loses settings or keys TX wrongly |
| G. public | a name, public repositories or a source mirror, README, install and back-to-stock guide, known issues, a bug form, the post | the owner's word (`LAUNCH.md`) | the owner says go |

## Agent jobs for Beta 1, in order

1. Now: tuner-2 (the tuner's search, TUNER_STATE; restarted after the 3 Dec stop) and keys-screen (the Keys screen, the fork's key messages, the web key page).
2. Board check: how the stock tells the PMR-171, TBR-119 and Q900 and their board variants apart (static, from the three stock files), then our image runs receive only on any board it doesn't know. Opus high.
3. Tuner on the radio: the fork glue, menu rows and stored matches, after tuner-2 and the owner's answer on the SWR trip during a tune. Opus high.
4. Hopping and encryption, the next steps in `docs/hop-crypt-design.md` (the hop glue, encrypted data), after keys-screen. Opus high.
5. Must-pass test record: `docs/test-record.md`, one scripted row per item above, from `docs/device-runs.md`. Sonnet.
6. Release checklist: `docs/release-checklist.md` from `RELEASE.md` with our commands; a build that gives the same bytes twice; the source archive script (GPLv3). Sonnet, then an Opus xhigh review.
7. Install and back-to-stock guide from draft to tried, after phase A; known issues. Sonnet.
8. Then `docs/next-jobs.md`'s eight, as features. Fixes found on the radio go before everything.

## From the owner

- The second gate (TX protections pass before release): it holds unless you say otherwise.
- Times for about 9 device sessions, phase A first (image AA's OK and route is already waiting).
- Whether to have a tester round before going public (recommended), and who is in it.
- At phase G: the name, going public and the post (`LAUNCH.md`, STYLE.md).

## After release

The owner, 3 Dec 2026: "push daily updates on the github after release until the project is stabilized".
- Each day with changes: the source pushed and a beta build published, after the merge check and the no-key-up device rows pass on our radio. A TX path change waits for its TX test with the owner there. No update on a day without changes. Every build with its source and SHA-256 (GPLv3).
- A daily routine, set up at release, does the build, the checks and the notes; testers' bug reports become test rows.
- Stable: the owner dropped the 2-week gate (16 Dec 2026, "4. No"). No one-week clean window either (the owner, 22 Dec 2026, quoted above). 1.0 is tagged once the "1.0 stable" list above holds, the candidate's tests have passed and Aram has signed off the TX work, on the owner's word (`CONTRIBUTING.md`). Then releases go back to `RELEASE.md`'s pace, one per finished feature.

## When

Power steps 26-30 go into 1.0 only after Aram's harmonics check (the owner, 21 Dec 2026).
