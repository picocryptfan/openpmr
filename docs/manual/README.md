# OpenPMR user's manual (first draft)

This is the manual for OpenPMR, open-source firmware for the Guohetec PMR-171, and its companion app. It is a first draft written on 16 Dec 2026 from what is merged on `master` (the 1.0-beta1-test.11 build). Nothing in it has been checked on a radio unless a section says so.

OpenPMR is a test build today. It has run on one radio. Read [Before you start](01-before-you-start.md) first, and keep a way back to stock.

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
| [8. The companion app](08-the-app.md) | Starting it, connecting, settings page, backup |
| [9. When something goes wrong](09-troubleshooting.md) | Known issues, what to send in a report |

## How each state is written

| Word | Meaning |
|---|---|
| works | Seen working on a radio. |
| built | Written and tested on a computer. Not yet seen on a radio. |
| coming | In an open pull request, not merged. The number is given. It is not in any build yet. |
| gap | The sources for this draft don't say. A line starting "Gap:" marks the spot. |

Lines about transmitting end in `<!-- TX -->`, as in the other public docs, so each can be settled after a test.

## Gaps in this draft

Every gap is marked "Gap:" in its chapter. In short: the full list of Apps grid tiles, the screen layout of each protection message, the key-by-key behaviour of a few holds (AF, NR), Settings defaults the sources only call "factory", the Windows steps, and anything about the Q900 and TBR-119 (neither has been tried).

## Where this comes from

Each section ends with a comment naming the files it was written from. Those files are the check: where this draft and the radio disagree, the radio wins and the draft is wrong.
