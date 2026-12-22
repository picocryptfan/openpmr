# OpenPMR user's manual (draft)

This is the manual for OpenPMR, open-source firmware for the Guohetec PMR-171, and its companion app. It is written from what is merged on `master` on 20 Dec 2026, the code the next firmware build (test.13, the 1.0 candidate) is made from. The last firmware build out is 1.0-beta1-test.11; test.12 (21 Dec 2026) was an app-only build. A pull request that isn't merged is marked "coming" and numbered, and this manual is refreshed again once the candidate's pull requests have merged. Nothing in it has been checked on a radio unless a section says so.

OpenPMR is a test build today. It has run on two radios. Read [Before you start](01-before-you-start.md) first, and keep a way back to stock.

## Chapters

| Chapter | What it covers |
|---|---|
| [1. Before you start](01-before-you-start.md) | What you need, how this manual marks what works, the model limit |
| [2. Installing, updating and going back](02-install-update-back.md) | USB stick, the app's cable update, going back to stock, update errors |
| [3. Keys and screens](03-keys-and-screens.md) | Every key, the panels, the main screen, the Apps grid |
| [4. Settings](04-settings.md) | How to change a setting, each group, what is hidden and why |
| [5. Transmitting](05-transmitting.md) | TX lock, TX range, region, power, the tuner, your first key-up |
| [6. Protections and their messages](06-protections.md) | Each protection, when it acts, what the screen says |
| [7. Modes and apps](07-modes-and-apps.md) | Voice, CW and data modes, the apps, their state |
| [8. The companion apps](08-the-app.md) | The web app and the desktop app: starting, connecting, what each page does |
| [9. When something goes wrong](09-troubleshooting.md) | Known issues, what to send in a report |
| [10. What it doesn't do yet](10-what-it-doesnt-do-yet.md) | Every feature that works in part, is coming or is for a later version |

## How each state is written

| Word | Meaning |
|---|---|
| works | Seen working on a radio. |
| built | In the firmware or app on `master`, tested on a computer, not yet seen on a radio. |
| in part | Works, with a limit. The limit is in the same line. |
| coming | In an open pull request, not merged. The number is given. It is not in any build yet. |
| later | Planned for a later version, or left out for now. Nothing is built. |
| gap | The sources for this draft don't say. A line starting "Gap:" marks the spot. |

Lines about transmitting end in `<!-- TX -->`, as in the other public docs, so each can be settled after a test.

## Gaps in this draft

Every gap is marked "Gap:" in its chapter. In short: the full list of Apps grid tiles, the screen layout of each protection message, the key-by-key behaviour of a few holds (AF, NR), Settings defaults the sources only call "factory", the Windows steps, and anything about the Q900 and TBR-119 (neither has been tried).

## Where this comes from

Each section ends with a comment naming the files it was written from. Those files are the check: where this draft and the radio disagree, the radio wins and the draft is wrong.
