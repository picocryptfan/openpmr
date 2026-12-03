# Release 1: the first public release

Written 3 Dec 2026 02:25 UTC by the coordinator, after the owner's "We got a ton of interest so lay me out a roadmap for the first release". A proposal until the owner says yes. It covers the first release only: `docs/roadmap.md` keeps the full list, and 1.0 stays the whole of `docs/coverage.md`.

## Where we stand

- Our image runs on the radio: screen, spectrum, waterfall and receive audio (the owner, 1 Dec 2026: "The sound is great"). Image Z is on it; image AA waits on the owner's OK.
- Of the 77 coverage rows: 0 done on the radio, 19 built and host-tested but not tried on it, 8 in progress, 42 planned, 8 not planned.
- Never yet tried on the radio: a key-up, an install by USB stick, going back to stock without SWD, settings kept after power-off.
- So the first release waits on tests on the radio, which need the owner's time, more than on code.

## The recommendation: Beta 1

A beta that holds only what has passed on the radio: unlocked TX with every protection, the new screen, better receive and laptop control. Each later piece ships in the next beta as it passes (`RELEASE.md` §1: a release goes out when a feature is finished). A beta, not 1.0, because no one but us has used it yet.

## What Beta 1 holds (every row passes on the radio)

1. **Install and the way back:** our image by USB stick, and the stock back by the same stick from Guohetec's own `FW-NEW.bin` (kept locally), each done twice. Sectors 0, 14 and 15 and the serial EEPROM unchanged after each (read over SWD). On a board it doesn't know (TBR-119, Q900, an unknown variant), our image runs receive only.
2. **Receive:** 160 m to 70 cm in SSB, CW, AM and FM, plus broadcast FM; the unit's own calibration used (S-meter, frequency); the noise tools (both NRs, NB, manual notch) heard working; the new screen as the mockup; settings and channels kept after power-off.
3. **Transmit, unlocked by default:** the TX range's three choices (filters as the default), TX lock and region; the filter relays matching the stock's; power per band at each step from the unit's calibration; the SWR, temperature, battery and TOT trips each seen to act; the tuner and the SWR sweep; the CW keyer.
4. **Control from a laptop, no other software:** the web app over USB-C (control, settings, spectrum and waterfall, channel backup); CAT for Hamlib, flrig and the stock PC software; USB audio.
5. **FT8 and FT4** on the radio and in the web app, if they pass in time; otherwise Beta 2.

Beta 2 onward, in this order unless the owner moves them: updates by cable from the web app (device test 1 decides); Bluetooth control and the phone; JS8, APRS and FreeDV; hopping and encryption on air with the Keys screen (they need an SDR or a second radio: Waiting on me 22); the LAN; data modes; the rest of `docs/coverage.md`. TBR-119 and Q900 once a unit can be tested.

## Phases

| phase | what | who | done when |
|---|---|---|---|
| A. the base | image AA on and the Image Z checks; device test 1; the first stick installs and the way back, twice each | owner there, about 3 short sessions | each works, or its fix is in |
| B. the code, beside A | the agent jobs below | agents, no owner | each merge check passes |
| C. receive | each band and mode, the noise tools by ear, power off and on | owner listening, about 2 sessions | the receive rows pass |
| D. transmit | relays checked over SWD with no key-up; then at the lowest power, the stock first and ours after, each key-up with the owner's OK: power per band, each trip, the tuner, the sweep | owner there for every key-up, about 3 sessions | the TX rows pass |
| E. candidate | a build from tagged commits, the stick file with its SHA-256, source archives of both repositories, the must-pass set run on that exact file | coordinator; the owner's OK to flash it | every must-pass row passes |
| F. testers | the candidate and its source to 5 to 10 owners from the interest, for 1 to 2 weeks; each bug becomes a test row | the owner picks them | no open bug that bricks, loses settings or keys TX wrongly |
| G. public | a name, public repositories or a source mirror, README, install and back-to-stock guide, known issues, a bug form, the post | the owner's word (`LAUNCH.md`) | the owner says go |

## Agent jobs for Beta 1, in order (before `docs/next-jobs.md`'s eight)

1. Running now: sweep-head (the SWR sweep screen) and tuner-2 (the tuner's search, TUNER_STATE).
2. Board check: how the stock tells the PMR-171, TBR-119 and Q900 and their board variants apart (static, from the three stock files), then our image runs receive only on any board it doesn't know. Opus high.
3. Tuner on the radio: the fork glue, menu rows and stored matches, after tuner-2 and the owner's answer on the SWR trip during a tune. Opus high.
4. Must-pass test record: `docs/test-record.md`, one scripted row per item above, from `docs/device-runs.md`. Sonnet.
5. Release checklist: `docs/release-checklist.md` from `RELEASE.md` with our commands; a build that gives the same bytes twice; the source archive script (GPLv3). Sonnet, then an Opus xhigh review.
6. Install guide from draft to tried, after phase A; a back-to-stock page; known issues. Sonnet.
7. Fixes found in phases A, C and D go before all of these as they come.

The Keys screen moves to Beta 2, with hopping and encryption on air.

## From the owner

- Yes or changes to Beta 1's scope. If you say nothing, agent jobs follow the order above.
- Times for about 9 device sessions, phase A first (image AA's OK and route is already waiting).
- Whether to have a tester round before going public (recommended), and who is in it.
- At phase G: the name, going public and the post (`LAUNCH.md`, STYLE.md).

## When

No date until the first key-ups, which will find things. A guess, labelled as one: with a device session every day or two, a candidate in about 3 weeks, and public about 2 weeks after the tester round starts.
