# The screens of the built-in channel lists (25 Dec 2026)

Branch `world-list`, from `world-read` (e18a0eaa2). Job 4 of the design. Tested on a computer only: nothing was tried on a radio.

## What is in
- **The page of lists** (0940c5b1b, 7f2f9e9bb): BAND held from the VFO opens it on the list used last, My channels after a start. Then come the lists of the Region setting and the rest under a heading for each type. It follows the setting at the next 10 ms tick, and the line selected stays on its list. With no region set there is no region group.
- **A word beside a list's name** tells apart lists that share one ("Airport weather by voice" is six lists): its type in the region's group, its part of the world in the rest. It is left out where the name leaves no room.
- **A list**: the knob, UP, DOWN, MENU, BAND, A/B and digits as the design says. LEFT goes back to the page. The design's place ("Canada only") shows on the bottom line.
- **"?"** is explained once, at the top of the list: "? 1 source".
- **RIGHT on a built-in channel**: "Copied to CH035", "Already in My channels: CH035" (same frequencies, mode and tone, as the app compares) or "My channels is full". An answer stays 4 s.
- **Restart**: one of the user's own channels is back too, with ids 1016 to 1018 and no new id. Mode value 6 marks it. The check covers both frequencies, modes and tones. Name, skip and power are left out: they are edited without the radio going to the channel again. A channel cleared or changed gives the VFO.
- **A fault or crash restart** comes back on the channel of the last save. The settings save themselves about 10 s after a change, so a channel picked just before a crash can be missed. A channel change now makes that save due, as a dial move does.
- Manual 03 and the changelog (cf0e8780e).

## Choices to check
1. UP moves the line down and DOWN moves it up, on the page too, as the channels list always did.
2. A digit that comes more than 2 s after the last one starts another number. Where a list has a number twice, the first is found.
3. The app's channel scan, started while the radio is on a built-in channel, still runs over My channels.
4. Saving the VFO takes one press more (BAND held, MENU, MENU), as the design says.

## Tests, on c202f38e3
- 0 failed: `test_worldchan`, `test_chanui`, `test_chanui_keyed`, `test_uikeys`. On 7f2f9e9bb's code, 0 failed: `test_chanrecall_glue`, `test_memmap`, `test_chansets`, `test_undercover`, `test_pwrwords`.
- `armsyn.sh` plain, dev and rx, since e18a0eaa2: 26 files, 0 errors.
- 29 rules broken one at a time in a copy: 27 caught, one of them (LEFT back to the page) only after its test was mended, since it crashed there first. Not caught: a heading with no lists (no region has one in this table), and an index past 999 in the store (a second guard behind it also gives the VFO).
- Tests changed because the behaviour did: BAND held now opens the page first, digits reach a list, a user's channel is kept for the start.
- Simulator: 14 new scenes (`wl*`), each picture looked at, nothing cut or overlapping. `wlpage` also measures every list and channel's text against its place. The 12 older list scenes that `check.py` names and `bandtip` pass too; five of those needed the extra MENU press. The whole `check.py`, its keyboard runs and the full host suite were not run.

## Not known
- Flash and RAM: until the queued build ends. The copy (`chanui_copy`) is kept in bank 1, since it writes the store.
- How long the 1000 channels take to count when the page opens, on the radio.

## Next
1. The queued build's sizes and layout check.
2. Job 5, `world-scan`: hold LEFT or RIGHT on a built-in channel says "Scan: My channels only" until then.
