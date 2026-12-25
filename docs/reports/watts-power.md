# Power in watts: what keys, and the review's findings (25 Dec 2026)

Two jobs: `watts-power` (the drive, channels, CAT's percent, the link) and `watts-fix` (what its TX review found, on top of `watts-screen` at 7d2c2fff8). No radio was used, nothing was keyed, and no firmware or panel simulator has been built from it. The code of `watts-fix` is d0b32d6dc; baf954166 adds checks to its test only.

Paths: `P/` is `uhsdr/mchf-eclipse/drivers/pmr171/`, `ui/` is `uhsdr/mchf-eclipse/drivers/ui/`.

## How it works
1. **Watts or a step, whichever was set last.** Id 989 holds the watts with a mark an older build reads as steps. A step at or under the watts on every band is kept beside them.
2. **Channels.** Byte 5 with its top bit set is watts (46 figures); byte 2 is a level under them. The VFO keeps its own form.
3. **CAT percent.** Id 1014, "100 % means 20 W", off by default. Off, 0x28 is the stock's step.
4. **The link.** STATE tells the watts set. A STATE_SET sets the field that changed since the last STATE on that link (`docs/protocol.md`).
5. **Power is keyed as set.** Setting a power ends the tuner's lowest step as a floor. It holds only for a power an older build stored with Low power off.

## The review's findings
1. **A heat or duty cap coming down while keyed in watts: fixed** (`P/pmr171_txprotect_glue.c`). Every lower cap sets the drive again. Before: 1,133 of 1,664 key-ups over a cap. Now 0.
   The other caps, by reading and the random run:
   - Hot-held lowest step: the same line, 0 over. Heat, duty and hot-held caps never loosen while keyed.
   - Watt protection: its one setter refuses a figure under the watts in use, keyed or not, so it can't come down on them.
   - 20 W hold, 80 m cap, 0.55 ceiling: constants, in every drive worked out.
   - Supply: read only in receive, so it doesn't move the drive while keyed. The review's 1.07 dB for a supply that rises during a key-up stands.
   - SWR: a trip unkeys. UHSDR's step-down isn't compiled for this radio.
2. **One step down from low watts: gone with the power keyed as set.** 9,810 cases (both ranges, ten bands, every mode, 0.1 to 20 W, empty and filled tables): 0 give more. Nothing changed in the code. The power key still wraps from step 1 to the top, as it does in steps, and 1 W can have step 1 beside it.
3. **Watts over the watt protection on a filled table: fixed** (`tx_factor`), for a channel's watts and the VFO's own coming back. Before: 6,210 cases. Now 0.
4. **A sweep over the watts set: fixed.** `Pmr171EepromCal_PwrWTune` gives a step's watts as the carrier it is keyed as. The carrier for an outside tuner took the same path and is fixed too. 13,690 cases, 0 over. A step the user picks in Tune power is still keyed as picked.
5. **The two rules with no test:** both have one now (5a and 5b below). With finding 1's fix the first tick's set-again is needed only for the unkey, which gives the drive back.
6. **Notes:** nothing changed.

The report's old claim, "steps match batch 11 to the bit through the glue", is now shown by batch 11's own code: 25,200 steps with the band set, half of them under a cap at step 5, 0 differ.

## Older builds
`test/pwr_old.sh` unpacks test.13, test.14 and batch 11 (4a008bef8) from git and runs their own code on what this build stores.
- **This build's settings and channels there:** 9,660 for each, none read as watts, none drives more.
- **Their stored power here** (an update), and a file's watts set on the same filled table: 36,864 cases for each. None drives more than batch 11. Against test.13 and test.14, only AM does (5,182 cases with the steps). Batch 11 changed AM on purpose (955d22e69).
- **A settings file on a band not measured.** Their Power in watts keyed the power step there, and the file doesn't hold the step. So the power there is not known. The app now restores such a file's watts only when they are less than the watts in use, and otherwise names the row as left out. It knows the file by its Low power row. This is two lines in `web/settings.js`, which is `watts-app-2`'s file.

## Tests on d0b32d6dc, 0 failures (`test_pwrcap_glue` on baf954166 too)
- `test_pwrcap_glue` (new, 973,077 checks): the protection's own hold and tick over the real drive code. It ends with a random run: 57,870 key-ups, 260,262 ticks, 61,530 caps coming down while keyed. 0 over a cap, the protection or the power set; 0 rises nobody asked for.
- `test_pwrfloor_glue` (631,910), `test_pwr_b11`, `test_pwr_t14`, `test_pwr_t13`, `test_tuner_glue`, `test_rmsteps_glue`, `test_chanui_keyed`, `test_txprotect`, `test_banddrive`, `test_wattset`, `test_setstate_glue`, `web/test/settings-oldwatts.test.js`.
- **One check changed:** `test_pwrfloor_glue` compared a sweep's step with the drive of the mode in use, up to 1.2 times over. It now compares it with the carrier the sweep keys, with no allowance.
- **Fails, not from this job:** "web/settings-table.js is up to date with settings.c". The Low power row went in `watts-screen`; `node tools/settings-table.js` writes the table again.

Each rule undone in turn, exit codes (1: the test ran and failed):
- Caps in watts (finding 1): `test_pwrcap_glue` 1. The drive given back at the unkey (5a): `test_pwrcap_glue` 1, on baf954166.
- A set ends the floor (finding 2): `test_pwrcap_glue` 1, `test_pwrfloor_glue` 1. The protection on a filled table (finding 3): `test_pwrcap_glue` 1.
- The sweep as its carrier (finding 4): `test_pwrcap_glue` 1, `test_pwrfloor_glue` 1. The power after a settings load (5b): `test_pwrcap_glue` 1.
- A step driven one too high: `test_pwrcap_glue` 1, `test_pwrfloor_glue` 1, `test_pwr_b11` 1. The app's rule for an older file: its test 1.

## Look at
1. `P/pmr171_tuner_glue.c` has two changed lines, which is `watts-screen-2`'s file.
2. A channel's step under watts an older build set doesn't end them, as in batch 11.
3. An older build with Low power off can key more than the watts set only if its own store says so: a power set here turns Low power on in the store.
4. On V/UHF and 27 MHz the drive is the step kept beside the watts.
5. A user's own table refuses watts under 1 W at the key-up.
6. Builds before test.9 don't know byte 5: one that changes a watts channel's level leaves the watts.

## Not tested
- Restoring a real file on a radio, and a real restart on a channel.
- The time the step search takes on the radio at a channel recall.
- The panel simulator: one stand-in was added, not built.
- Two apps on two links changing the power at once.

## Next
1. The build: `fw watts-fix test_wattset test_wattstab test_pwrtab test_pwrfloor_glue test_pwrcap_glue test_chanui test_chanui_keyed test_chanrecall_glue test_setstate_glue test_vfoctl_glue test_settings test_fmapp test_meters_glue test_tuner_glue test_rmsteps_glue test_banddrive test_txprotect`. `make test` runs the older builds' three after `test_pwrfloor_glue`, whose file they read.
2. A TX review of baf954166. `armsyn.sh` since 7d2c2fff8: 19 files, 0 errors, on e5a057bd7.
