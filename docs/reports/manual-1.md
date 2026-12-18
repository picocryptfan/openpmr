# manual-1: first draft of the user's manual

Branch `manual-1` from `origin/master` f8288b8e, docs only, about 35 calls. Brief: `~/.local/state/openpmr/briefs/manual-1.md` (stable-plan, "Docs and the manual"). Public text: the owner must OK it before it merges.

## What is written

`docs/manual/`, an index and nine chapters. Each section ends with a comment naming its sources. Lines about transmitting end in `<!-- TX -->`, as in the other public docs.

| File | Content | Main sources |
|---|---|---|
| README.md | index, the state words (works, built, coming, gap) | stable-plan |
| 01-before-you-start.md | what it is, model limit, what you need, TX lock default | README, tester-guide |
| 02-install-update-back.md | stick install, cable update, going back to stock, what each way keeps, error codes | install.md, tester-guide |
| 03-keys-and-screens.md | every key (short and hold), nine panels, main screen, Apps grid | `firmware/uikeys/uikeys.c`, stock-firmware §1 |
| 04-settings.md | how to use, the 11 groups with values and defaults, hidden settings | settings-app §1, hidden-settings |
| 05-transmitting.md | TX lock, TX range, region, power steps, Power meter scale, first key-up, tune carrier, tuner | tester-guide, release notes test.11 |
| 06-protections.md | each protection, its limits and screen text; 40 refusal texts; coming | `firmware/txprotect`, `firmware/txrefuse` |
| 07-modes-and-apps.md | where each mode stands | README, coverage |
| 08-the-app.md | start, connect, what it does, command line | tester-guide |
| 09-troubleshooting.md | known issues, report, licence | README |

Coming, never written as done: the watt protection (#61), the PA temperature limit (#48), power in watts (#53). Chapter 4 mentions #48, chapter 5 #53, chapter 6 #61 and #48.

## Conflicts between the sources (follow the code or the later text; the owner decides)

1. TX lock default: settled by the code (coordinator, 16 Dec 2026). `pmr171_release.h:8` sets `PMR171_TX_LOCK_DEFAULT` 1 in a tester build (the owner, 4 Dec 2026), 0 otherwise. The manual says off by default, and that test builds start with it on. CHECK mark dropped.
2. USB stick size. `docs/install.md` and the tester guide's "What you need" say 8 GB or less; the tester guide's later paragraph says 32 GB or less. The manual says 32 GB and marks `CHECK`.
3. Handset volume default: the design table says 73, README says 64 since test.10. The manual says 64.
4. `docs/settings-app.md` §1 says "nothing here is built" and its group table is the design, not the build. Chapter 4 says so. Names and ranges may differ on the radio.
5. The tester guide (test.8) says Crypt and hopping is UHSDR's menu; README (test.9) says it is in Settings. The manual follows the README.
6. `docs/install.md` says "not yet tried"; README says the stick install worked both ways on 7 Dec 2026. The manual follows the README.

## Gaps left marked ("Gap:" in the text)

- The full list of Apps grid tiles and their numbers.
- What AF hold and NR hold do exactly; which keypad holds send which A-CALL slot; a USB keyboard on OpenPMR (the stock's list only).
- Settings defaults the design calls "store"; shown as "factory" with no number.
- Wide open's outer limits; whether a supply reading trips while keyed; the longer meaning of a few refusal texts; the screen layout of each protection message.
- Which "built" modes have decoded a real signal on the radio, beyond those named.
- Windows steps for the app; the `.deb` and AppImage install steps; the app's other pages.
- A user's step-by-step SWD recovery.
- No screenshots.
- Nothing on the Q900 and TBR-119: untried.

## Defaults I chose

- Protection numbers (PA 71/64 °C, supply 5.50/5.52 V, 18.01 V HF and 17.51 V VHF/UHF, 25 results in a row, 0.5 s latch) are taken from `firmware/txprotect` on master, not from a doc. #48 changes the PA temperature.
- The refusal and trip texts are the strings in `firmware/txrefuse/txrefuse.c` and `txprotect.c`. Their layout on screen is not checked.
- No person is named. Services and tools are named only where a step needs them (Chrome, Chromium, Edge).
- TX range described as the CLAUDE.md three choices; nothing is said about TX outside the ham bands, and nothing restricts TX but the user's range and lock.

## What to check on the radio

1. Every key's short and hold action on the main screen against chapter 3's table, and AF hold, NR hold.
2. Each panel's rows and ranges.
3. Settings group names and numbering against chapter 4; the Power meter scale row.
4. Each protection's screen text against chapter 6 (receive-only checks of the refusals: TX lock, region, TX range).
5. TX lock's state on a fresh test-build install (on) against the manual.
6. The Apps grid's tiles and numbers.

## Checks

Docs only. No build, no radio. `git status` clean after the push.

## Next

The owner reads the draft and settles the conflicts above. Then fill the gaps from a radio session and add screenshots from the release build.
