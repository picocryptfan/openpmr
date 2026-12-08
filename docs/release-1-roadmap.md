# Release 1: the first public release

Written 3 Dec 2026 02:25 UTC by the coordinator, after the owner's "We got a ton of interest so lay me out a roadmap for the first release". A proposal until the owner says yes. It covers the first release only: `docs/roadmap.md` keeps the full list, and 1.0 stays the whole of `docs/coverage.md`.

## Where we stand

- Our image runs on the radio: screen, spectrum, waterfall and receive audio (the owner, 1 Dec 2026: "The sound is great"). Image Z is on it; image AA waits on the owner's OK.
- Of the 77 coverage rows: 0 done on the radio, 19 built and host-tested but not tried on it, 8 in progress, 42 planned, 8 not planned.
- Never yet tried on the radio: a key-up, an install by USB stick, going back to stock without SWD, settings kept after power-off.
- So the first release waits on tests on the radio, which need the owner's time, more than on code.

## Beta 1 now: TX working and every app (8 Dec 2026)

The owner, 8 Dec 2026: "We need to do a release first with tx working and all the apps we have built so far." Published so far: only test.5 and test.6, both pre-releases; test.7 and test.8 were built, not published. No build has switched TX yet: `Board_EnableTXSignalPath` has been a stub since 27 Nov 2026 and the mic PTT isn't read (`docs/reports/ptt-trace.md`).

TX, in order, each step after the one before:
1. tx-static (running): the stock's PTT input and its TX switching sequence, from the stock files.
2. ptt-pin and tx-switch (Opus high): read the mic PTT and switch TX as the stock does; tx-indicator (running): the on-screen TX sign and every refusal shown.
3. An Opus xhigh review of the TX path, traced end to end with file:line (GUIDE §5).
4. With the owner there, the P6 wires secured: the stock keyed with SWD reads to confirm the pins, then our build.
5. T0-T8 of `docs/test-record.md` on our build, each key-up with the owner's OK.

In the build: the radio's apps on master (ABOUT, GPS, FT8, TEXT, APRS, HFSS, VSWR, LINKS, KEYS, A-CALL, MUSIC, DMR), the web app, the desktop app (`app/`), battery-colour, the `development/` folder (hidden settings, hardware dump). Held out: store-v2 until its device run passes (the owner's OK). Then `docs/release-checklist.md` steps 1-7; the tag and publishing need the owner's word.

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
| F. testers | the candidate and its source to 5 to 10 owners from the interest, for 1 to 2 weeks; each bug becomes a test row | the owner picks them | no open bug that bricks, loses settings or keys TX wrongly |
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
- Stable, as proposed: 2 weeks with no bug that bricks, loses settings or keys TX wrongly. Then releases go back to `RELEASE.md`'s pace, one per finished feature.

## When

No date until the first key-ups on our build. (A labelled guess of the timing stood here until 8 Dec 2026; removed under the never-guess rule.)
