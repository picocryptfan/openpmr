# OpenPMR user's manual (draft)

This is the manual for OpenPMR, open-source firmware for the Guohetec PMR-171, and its companion app. It describes the firmware and app on their way to 1.0. Some of it may be newer than the build you have; the [changelog](../../CHANGELOG.md) says which build has what.

It is written to stand alone: with OpenPMR on the radio, this is the only manual you should need. If you had to look something up in Guohetec's, tell us what was missing.

Start with [Your first hour](01-before-you-start.md#your-first-hour), and keep a way back to stock.

## Chapters

| Chapter | What it covers |
|---|---|
| [1. Before you start](01-before-you-start.md) | Your first hour, what you need, what OpenPMR keeps |
| [2. Installing, updating and going back](02-install-update-back.md) | USB stick, the app's cable update, going back to stock, update errors |
| [3. Keys and screens](03-keys-and-screens.md) | Every key, the channel lists, the panels, the main screen, the Apps grid |
| [4. Settings](04-settings.md) | How to change a setting, each group, what is hidden and why |
| [5. Transmitting](05-transmitting.md) | Your first key-up, TX lock and range, power, VOX, the tuner |
| [6. Protections and their messages](06-protections.md) | What watches each key-up, and why a key-up is refused |
| [7. Modes and apps](07-modes-and-apps.md) | Every mode and whether it has been heard on the air, JS8 and WSPR |
| [8. The companion apps](08-the-app.md) | The web and desktop apps: connecting and what each page does |
| [9. When something goes wrong](09-troubleshooting.md) | Start-up trouble, saved-settings warnings, reporting a problem |
| [10. What it doesn't do yet](10-what-it-doesnt-do-yet.md) | What works in part and what isn't built |
| [11. Sockets, power and battery](11-sockets-power-battery.md) | Every socket and its wiring, the two power sockets, the battery, the microphone's keys |
| [12. Specifications](12-specifications.md) | Frequencies, modes, supply, weight, measured power by band |

## How each state is written

| Word | Meaning |
|---|---|
| works | Seen working on a radio. |
| built | In the firmware or app, tested on a computer, not yet seen on a radio. |
| in part | Works, with a limit that is in the same line. |
| later | Planned for a later version, or left out for now. Nothing is built. |

Lines about transmitting end in `<!-- TX -->`, as in the other public documents, so each can be settled after a test.

## Where this comes from

Sections end with a comment naming the files they were written from. Where this manual and the radio disagree, the radio wins and the manual is wrong: tell us ([chapter 9](09-troubleshooting.md#report-a-problem)).
