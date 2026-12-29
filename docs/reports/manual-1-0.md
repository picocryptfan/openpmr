# manual-1-0: the manual and known issues for 1.0

Branch `manual-1-0`, base `695e9733`. Docs only: no code, radio or builds.

## Done

- Chapter 1 has a new "Your first hour". Chapters 2 to 10, the contents page and known issues rewritten or edited.
- Words: manual about 35,000 before, 21,000 after; chapter 5 10,248 to 4,271; known issues 4,730 to 1,660.
- Known issues are grouped (transmit, receive, digital, app, updating) and keep their old numbers, since the changelog, release notes and a code comment cite 4 and 33.
- README.md: one line that counted "45 items" reworded.
- Checks: 146 relative links and anchors in the manual, known issues and the files that point to them, 0 broken. No test reads these files (searched `tools/`, `web/test`, `firmware/test`, `pmr171/tests`), so none was run.

## What was wrong

- TX compressor default: the manual said off; it is 2 (`audio_driver.h`).
- The Apps grid's tiles were listed as unknown; `uiapps.c` has all 15.
- The manual said nothing leaves the computer but lists you open; the app asks GitHub for new firmware once a day, on by default (`fwnotice.js`).
- Chapter 8 described the app before the dashboard; it now follows master, taking from the #301 draft what master has.
- Known issues still listed fixed items and said the USB audio panel drives nothing (the format setting is read by the audio code).

## Left as it was

- Chapter 4's other defaults came from the old settings design and were not all checked against code. Checked: SWR trip 3, watt limit 20 W, PA limit 70, compressor 2, mic gain 15, line in 12, TX bass and treble 4.
- Chapter 4 is still 3,300 words and chapter 3 2,900: they are reference tables.

## Questions

1. WSPR page on a wide screen: the menu has no tile and the bar no entry, and the side list hides once a radio connects (`menu.js`, `nav.js`). By reading only, not run. The manual says to pick it before connecting. Should this be fixed for 1.0?
2. A-CALL's tile says "keys 1-8"; holding a key sends slots 1 to 4 only (`pmr171_uikeys_glue.c`). Which is meant?
3. The stock version check is written as "hold MENU, open ABOUT" from `docs/stock-firmware.md`. Right on your radio?
4. Has the radio's own tuner matched an antenna yet? The manual says no, as the changelog does.
5. The decoder table and known issue 21 say which modes are not yet shown on the air (`<!-- decoder-proof -->` marks them). Update from the decoder job.

## Next

- Review of the draft pull request. When V/UHF transmit is in, fill `<!-- V/UHF TX: fill in -->` in chapters 5 and 10.
