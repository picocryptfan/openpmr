# manual-2: the manual brought up to master for test.12

20 Dec 2026, branch `manual-1` (pull request #65). Brief `~/.local/state/openpmr/briefs/manual-2.md`. Docs only: no build, no radio, no SWD. First commit merged `origin/master` into the branch (a merge commit, no conflicts); the merge base was `07961821`, 248 commits behind.

## What changed, per chapter

- Contents page (`README.md`): the date, a new state table (works, built, in part, coming, later, gap), chapter 10 and the app chapter's new title.
- 1: what the manual describes (master on 20 Dec, test.12's base), the states, and the tester TX lock default as `pmr171_release.h` has it.
- 3: the Power panel's rows (Power step, Watt protection, TX range, Tune power), A/B hold refused while keyed or tuning, a state line for the keys, the screen and the Apps tiles, the voice keyer as coming.
- 4: 13 groups (A-CALL and Broadcast FM added, each described), Watt protection as one always-on row (default 25 W), PA temp limit row, Links and Radio rows as the table has them, the hidden table gains the removed watt rows, the PA panel's Range and Drive, and CAT in sandbox; the row about a second TX switch outside the bands removed (the owner's wording rule).
- 5: range 1 to step 25 with the CHANGELOG's warning, since-test.11 and coming lists for power, meter and tuner, a state table for every transmit feature.
- 6: the SWR trip's keyed-time rule, the PA temperature limit, one watt protection and its two screen lines, trips pushed to the links, "Fixed since test.11" and "Coming" rewritten.
- 7: every mode has a state word, the sideband rules after #72 (CW has no sideband), coming and later lists.
- 8: now both apps, with a state table, the web page's sections each with a state, the stock backup section, the SWR sweep view, the safety lines, coming list.
- 9: known issues refreshed from the README and CHANGELOG.
- 10 (new): works in part, built, coming (open pull requests by what they do), later, not planned.

Commits (each checked with `git show --stat`): the merge `c304045e`; then one per chapter group in `git log manual-1` (contents page with 1 and 3, 4 and 5, 6, 7, 8, 9, 10), then the chapter 4 row removal and this report.

## Defaults I chose

- Kept the states of the existing draft and added "in part" and "later" to match the brief's three kinds.
- Where the brief says TX lock is off by default and the code says tester builds start with it on (`PMR171_TX_LOCK_DEFAULT 1` in `pmr171_release.h`), I followed the code and said so in chapters 1 and 5.
- Auto tune at SWR stays off by default: pull request #135's own description (18 Dec) says so, though its title says on at 2.0.

## Not known (not in the manual as fact)

1. Whether test.12's release header will still start TX lock on.
2. Which web app pages ran on a real radio beyond connecting, control, settings read and the update; whether test.11's web app ran on one at all.
3. Whether the stock-radio backup has been tried on a stock radio.
4. Whether TX lock, TX range and Region were seen working on a radio.
5. Settings defaults marked "factory", and every Settings row not in the list of changed rows: chapter 4's tables were checked against `firmware/settings/settings.c` for names and ranges of the rows I changed only. My extraction matched 227 of 241 rows, so a few rows were not compared.
6. The full Apps grid tile list, and what AF hold and NR hold choose.
7. Items taken from commit subjects, not from reading the code: #178 (no 3 s wait), #162 and #172/#173 (CAT key-up on unplug, serial lines), #187 (AFSK receive), #191 (tune on FM from 28 MHz), #195, #154 and #157 (A-CALL and trip reports), #134 (V/UHF watt reading). Check against the code before test.12's notes.
8. Whether #97 (CW has no sideband) is still needed: #72's merged commits already say CW has no sideband choice. I didn't read #97.
9. FT2: `firmware/ft2/` exists and no doc I read names it, so it is not in the manual.
10. The CHANGELOG's "Not released yet" has two items for 248 commits; it is behind master.
11. Windows desktop build and `start-windows.bat`: not tried; `.deb` and AppImage install steps not in the sources.

## Open pull requests that will change a chapter when they merge (`gh pr list`, 20 Dec 2026)

- 3 and 7: #164, #165, #171, #190 (voice keyer, KEYER app), #170, #179 to #183 (IL2P, FX.25), #130, #158, #176.
- 4: #135 (tuner rows), #188 (hides Freq. calibration), #185 (calibration over CAT), #123 (store errors name their setting).
- 5: #66 and #50 (power in watts, 80 m cap), #98 and #108 (channel recall), #104, #113, #133, #135, #138, #115, #116, #168, #175 (tuner), #107, #150, #163, #198 (meter).
- 6: #102, #107, #163, #198.
- 7 and 8: #160, #166 (SWR sweep read from the radio).
- 8: #81, #95, #96, #99.
- 10: every row of its coming table.
- No chapter yet (CAT and link protocol): #122, #125 to #128, #144, #151, #189, #196, #197, #199.

## Next

Check the "commit subject" items (7) against the code, then re-read chapters 4 and 5 against `settings.c` and the test.12 notes before the pre-release goes out. Chapters 2 and 9's install and recovery steps were not re-read against `docs/install.md` this run.
