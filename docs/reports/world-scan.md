# Scanning a built-in list, and the old channel sets (25 Dec 2026)

Branch `world-scan`, from `world-list` (08136feca). Jobs 5 and 6 of the design. Tested on a computer only: nothing was tried on a radio.

## What is in
- **A list scan** (51ff0b6cb): hold LEFT or RIGHT on a built-in channel, or start the app's scan there, and that list alone is scanned, round its ends. Data channels are passed over.
- **The priority channel** stays the user's own, with its own number, in a look and at a stop.
- **From the VFO** nothing changed: SET's Scan range, over the user's own channels, also when the last channel used was a built-in one.
- **The link** (SCAN_STATE) gives no channel number for a built-in channel; its numbers are the user's 1000. The protocol says so.
- **Clear channel sets** (037ed286c, mended in 28fe37b7a) takes the place of "Load channel sets". A channel goes only when every field equals what a set of one of the six regions wrote (its store number and band aside) and it has no power, watts, step or DCS code of its own.
- **The texts**: "Clears 137 channels, yours stay: press again", then "Cleared 137 channels". With none: "No old set channels to clear", and nothing is asked. If the store refuses some: "Cleared 139 of 149: try again". The app gets the same words, without "press again".
- **A new radio** starts with My channels empty: nothing writes the sets any more.

## Choices to check
1. The row is "Clear channel sets", not "Clear old channel sets": the longer label is wider than the row's 180 px (`test_settings`).
2. With a built-in list open, a hold says "MENU goes to it, then hold to scan". My channels' list has no scan either.
3. The key line on a built-in channel shows "hold ▶ scan", as the design has it, in place of "hold BAND list".

## Tests, on 28fe37b7a's code
- 0 failed there: `test_chansets`, `test_menuwalk`, `test_chanui_keyed`. 0 failed on the commits before it, whose code they use did not change after: `test_scan`, `test_chanui`, `test_worldchan`, `test_settings`, `test_chan_glue`, `test_pwrwords`, and three web test files (29 tests).
- `test_chanui_keyed` now runs the glue's real scan start, a stand-in before. All 62 lists are scanned once round, up or down, by the key or the app.
- `test_chansets`: six regions, each in an empty store and in one with every channel in use, the other rows byte for byte the same; 17 single changes each keep their channel. The old loading's tests went with the loading.
- Once, outside the suite: every channel of the four earlier versions of the sets, and the 137 in the plan of the 25 Dec load, is recognized. The radio itself was not read.
- 25 rules broken one at a time in a copy: 25 caught. Two needed a better broken version first: one did not compile, one changed nothing.
- `armsyn.sh` plain, dev and rx, since 08136feca: 20 files, 0 errors. Before 28fe37b7a it found an include that broke `pmr171_uiapps_glue.c`; no host test had.
- Simulator: `wlscan`, `setsysold` and `setsysoldd` are new; each picture was looked at, with `wlchan`, nothing cut or overlapping. The count of 137 there is made up; the texts are the real ones.

## After the review: the next version joined, and its Lows (25 Dec 2026)
- `batch-12d` (c45577bb0) merged in at 61940e450: two conflicts, both lists of scenes in the simulator, every scene of both sides kept. The mends are `61940e450..3adee9375`.
- A store with more entries than this version knows keeps its settings, up to 1023, the most a store holds (f59257db7). Read first: nothing else uses the count to choose defaults on the flash store; the save writes this version's own count and leaves later ids alone; a page transfer copies ids 0 to 1022; the tools and the app read by id. Since test.13 ids 437 and 675 gained values, 989 gained bit 15, 996 changed its default and 1013 to 1018 are new: this version reads all of them as it writes them. From here on a setting that changes its meaning needs a new id.
- An 8-bit setting's stored value is now checked whole: 300 was read as 44, in range.
- Clear channel sets says "Cleared 137, priority one too", "a Scan end too" or "Scan channels too". An end counts only with Scan range on two channels, and never at 1 or 1000, which bound a scan with or without a channel.
- The marks' legend is worked out once a list. BAND held and A/B keep a built-in list's place.
- Going back: test.14 knows 1013 entries and test.15 writes 1014, so test.15 to test.14 starts at the defaults too. The manual said the settings stay; corrected (3adee9375). Read from both versions' code, not run.
- On 3adee9375: 15 host tests, 0 failed; 11 mends undone one at a time in a copy, 11 caught; web 928 of 928; `armsyn.sh` plain, dev and rx 0 errors; the whole `check.py` rc 0.

## Not known
- Flash and RAM, and the layout check, on the joined code: until the queued build ends.
- How long the first look at the longest list takes on the radio.

## Next
1. The queued build's result.
2. The review of `61940e450..3adee9375`.
