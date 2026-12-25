# watts-app: power in watts in the app, on the link and in the files (25 Dec 2026)

Job 4 of setting power in watts, on `watts-app`, with `watts-fix` (809178816) and `watts-screen` (6d37356b3) merged in. The work is done. The firmware has not been built, no radio was used and nothing was keyed.

## What can now key more or less power than before
1. **The app's power box** sends 0.1 to 20 W to a radio with bit 5 of the second capability word. The radio refuses what its watt protection doesn't allow. An older radio gets a step, as before.
2. **A program on the app's Hamlib server**: RFPOWER sets the same step as before. With the radio's "100 % means 20 W" on (off by default), 1.0 is 20 W and 0 is 0.1 W.
3. **A channel** written, copied, restored or imported keeps its watts, where it became the step under them before. It is sent as watts alone, or as a step with watts 0. An older radio gets the step, or the write is refused.
4. **A settings file**: watts under 1 W are left out on a radio before `watts-power`, which would store them and refuse to key. Watts from a build with the Low power row are restored only when they are less than the watts in use (`watts-fix`'s rule).

The last part of the job (below) changes nothing that is keyed, except what the two merges bring. Their own reports cover that.

## Where to look first
1. `chanui_ext_power_next` (`firmware/chanui/chanui.c`): which of a step and watts wins when CHAN_SET has both. An older app sends back watts it doesn't know beside a step the user changed: the step must win.
2. `wire` in `web/channels.js`: what goes to which radio.
3. `set_level` in `app/src/rigctld.rs`: the percent.
4. `Pmr171EepromCal_LinkDw` (`pmr171_eepromcal_glue.c`) and `send_state` (`pmr171_oproto_glue.c`): only told, never keyed.

## The last part of the job
1. **Merges**: f8097e808 (`watts-fix`), 12923ed30 (`watts-screen`), ec70941b9 (`watts-fix` again). Conflicts in `firmware/Makefile`, `web/settings.js` and `docs/rigctld.md`: both sides kept. The Low power row is gone from `web/settings-table.js`.
2. **The low-power line** (0154030da). STATE ends with two more figures, in 0.1 W: the least power the SWR trip can act on, and the least an auto tune can read a match at. The C, Python and web codecs read them, with one new shared vector. The Power box shows the radio's own line, such as "Under 1.3 W: no SWR trip or auto tune", only when the power is under a limit. A web test reads the words from `tuner.c` and fails if they change there.
3. **Rust**: the app's Hamlib server has no use for the limits, so it reads past them. A new test has STATE at each of its lengths.
4. **The watts in use** (0154030da) now come from `Pmr171EepromCal_KeyedDw`, which the radio's low-power line uses too. Two differences: with watts set it tells that figure, not the table's nearest one, and a step over the 20 W hold or the watt protection now has a figure. `test_pwrfloor_glue` checks it against the drive, to under 0.1 W, on ten HF bands. Its old check wanted the table's rounding, and was changed for that reason.
5. **A wrong reason put right** (a3b3eca20, finding 3 of the review of `watts-fix`): watts left out of an older file's restore were said to have "moved". They now have their own list: "Left out: Power in watts. The file was saved by an older version; set it by hand."
6. **0154030da fails one web test**, a count of the vectors. The next commit puts it right.

## The page at 1280 px
Chromium, with the demo radio made to answer as an old radio, a new one, and a new one set to steps. The label, value and notes were right for all three, with nothing past the edge on the 14 pages opened (tables not measured) and no script errors. The low line showed at 1 W and at step 3. Picture: `~/.local/state/openpmr/watts-app-power-1280.png`. The page was not looked at again at 390 and 820 px with the low line in it.

One thing seen, not changed: a figure over the box's top (25 W, or step 31) is not sent, but it stayed in the box.

## Tests, on 67c885471
- C, 0 failures: the 13 tests in the build line below. `armsyn.sh` since 12923ed30: 40 files, 0 errors.
- Web 867 passed. Rust 119 passed. `pmr171/tests` and `test_usbctl.py` together 991 passed, 2 skipped.
- **Rules undone one at a time**, a test failed for each: in this part 8 of C, 8 of the web, 6 of Python and `usbctl.py`, and 9 of Rust. The hub sending watts had no test, and got one. The earlier parts' runs caught 17 of C and 11 of the app.

## Undone, and no test fails
- Three lines of `LinkDw`: no figures without the built-in table, no "most" on a band by step, and the step given to the "most". In the cases tested the answer is the same without them.
- `and kept` in R4 and R10 of `usbctl.py`: the failed read-back before it already fails the row.

## Not checked
- During a tune on a step of its own, `KeyedDw` works in steps, so a STATE sent then tells the step's watts. Read in the code, not tested.
- `tools/panelsim` was not built on this branch.
- The time the four figures take on the radio is not known.

## Next
The build: `fw watts-app test_oproto test_memmap test_chanui test_chanui_keyed test_pwrfloor_glue test_pwrcap_glue test_helloack_glue test_streams_glue test_chanrecall_glue test_setstate_glue test_vfoctl_glue test_tuner_glue test_wattset`
