# count-freeze: going back to test.14 or test.15 keeps the settings

Each save now writes the entry count as 1013, test.14's own, whatever the highest setting id is. test.14 and test.15 load every default when the count is above their own, and save those over the user's settings. The count stays at 1013 for all of 1.x (`PMR171_STORE_COUNT`), and it is a save's last write. Tested on a computer, not on a radio.

## What differs
The three settings tables, compiled for the radio and compared as numbers: 662 rows in test.14, 663 in test.15, 669 here. Only the rows marked * have another range or default. For the rest, each changed line that names a stored value was read in the code.

| Setting (id) | Saved here | test.14 | test.15 |
|---|---|---|---|
| *Power in watts (989) | bit 15 and the watts | out of range: the step (10) | the same |
| Power step (10) | the step set, or one under the watts in every band and mode | that step, no more drive, but for a step on 17 and 12 m (below) | the same |
| *Low power (996), default 1 here, 0 there | 1 after any power set here | kept: the step isn't raised to the tuner's lowest | the same |
| *100 % means 20 W (1014), Power set by (1015) | 0 or 1 | not read | not read |
| TX lock (169), TX range (490), region (433) | as set | kept | kept |
| Watt protection (673), SWR trip (426), PA temp limit (878) | as set | kept | kept |
| *TX timer (437) | 62 to 65: 2 to 10 min | 60 s; 40 to 60 s and off kept | the same |
| VOX (506), Tune power (313), own compressor (655) | as set | kept | kept |
| *Hold TUNE (1013) | 0 or 1 | not read | kept; about 5 W there, 7 W here |
| **10 m and 6 m TX (1012)** | on as 0x81 | **off** (as 1: FM voice on 10 m at about 15 W at any step) | **off** (the same fault) |
| **TX audio from (5)** | USB I/Q as 0x84 | **mic** (as 4: full drive at any power set) | **mic** (4 is safe there) |
| **Antenna tuner (566)** | on as 0x81 | **off** (as 1: tunes with 9 to 12 W on 20 and 17 m) | **off** (1 is safe there) |
| **Compressor level (167)** | OFF as 0, and 1 in id 500 | **0** (as OFF: no limit on loud audio) | **0** (sounds as OFF does) |
| *A-CALL mode (675) | 3, HELL | CW | CW |
| *Power table marks (995), channel in use (1016 to 1018) | as set | not read | not read |

The four in bold are why the count alone wasn't enough: test.14 or test.15 would have sent more, or with less protection, than here. Both read a value the same way, so what is out of range for one is for the other. Here nothing changes: each is read back as it was, and an older version's own values still load.

What an older version saves replaces these. After coming back here, the tuner and 10 m and 6 m TX stay off until switched on. A radio started here and never saved still has the older count.

## The step beside watts, and a cut save
- **Worked out at every save**, from the power table, its marks, the bands' own rows and Watt protection as they are then, for the VFO's own power while a channel is in use too. Before, it stayed as it was when the watts were set: points saved later that read higher gave up to 2.46 times the drive there. With the calibration not read and points in the table, or on a board with no built-in table, it is step 1.
- **17 and 12 m, power range 1, watts:** a steady carrier goes to the drive window's lower edge here, and the older versions have no such guard. The step is now under that edge too where the watts go to it. Eight powers of the new test needed it.
- **A step set as a step** can't be lowered for them: the same stored value is the user's step here. In 124 of the test's 25,200 steps, 4 and 5 on 17 and 12 m at range 1, both older versions give up to 1.22 times the drive here. Another store id could hold the user's own step, but the older version would then give less on every band.
- **TUNE in CW and FM** is held to the step rule since the second review: up to 1.11 and 1.26 times this version's drive before. **The radio's own steady tones in USB** are not: on 17 and 12 m at range 1 an older version can drive them up to 2.9 times harder than this one (250 to 300 Hz; 1.15 at 1500 Hz), never over the watts set. A step low enough for them would cut the power on every band.
- **V/UHF at range 1 with table points saved** can come back one step lower after a restart, for 22 figures from 1.1 to 3.6 W, and after Watt protection is lowered: the save works the step out more strictly than the setting does.
- **After a power table point is saved** the radio takes the new step at once. Only V/UHF runs on it here, and it would have changed at the next start.
- **The count goes in by itself** after every other value is in. A first save over test.15's or test.14's store that is cut, or that loses a write, leaves the count it found. test.14 then refuses test.15's store, as before; else each setting is that version's own or the safe one. A store with no count gets one even when a write failed, or nothing saved in it would be read.

## Left as it is
- **A channel's watts** become the step worked out when the channel was saved. Points saved after that which read higher can give more there until the channel is saved again (known issue 33 says so).
- **A compressor at 0** that an older version saved is OFF here if it was OFF here before: id 500 still says so.
- **A held TUNE in test.14** uses the radio's own tuner, whatever Hold TUNE and the tuner are set to here. **A backup** put back there brings the tuner, 10 m and 6 m TX, USB I/Q and OFF as plain values. The texts say both.
- **Regional in test.14** ends at 7.3 MHz in Region 3, not 7.2, and doesn't refuse a mode that is too wide for part of a band; test.15 and this version do. No stored value can change that: the default, Filters, is wider still.
- **test.14's and test.15's faults** that hang on no setting come back with them, as before (known issues 32, 35, 43).
- **10 m power table points** measured in test.14 after going back aren't marked again when you return: the mark is set once.
- **From test.15 to test.14** everything still starts at its default: test.15 writes 1014.

## Tests
- `run-stepback` (`make test` runs it): 90 stores saved by this version's whole save, and 188 first saves over a test.15 or test.14 store, the power cut at every write, before it and in its middle. Loaded by this version, test.14 and test.15, each with its own rows, load and store code from its tag: 0 checks failed. test.14 took 82 of the cut ones and refused 106. The older stores are written by hand, not by the older versions' own save.
- `pwrold_t15`, `pwrold_t14`: 9,660 powers in watts, 6,648 more whose table, marks, rows or Watt protection changed after they were set, and 25,200 steps: none gives more there, but the 124 steps above, which have a line and a limit (1.22) of their own.
- `test_pwrfloor_glue` 1,842,919 checks (`tune_under`: TUNE in CW and FM at 191 figures, five tables; either pair of `step_under_win` undone fails it, 6 and 27 checks), `test_pwrcap_glue` 1,227,812, `test_drivewin` 2,919,085, `test_save_result` 23 of 23, `test_pwr_b11`, `pwrold_t13`, `test_chanui_keyed`, `test_calhold`, `test_restart_save`: 0 failed.
- `test_save_result`'s "no count at all" is asked before its first save now: the save writes the count.
- `tools/merge-check.sh` runs them with `NEED_TAGS=1`: a missing tag of test.14 or test.15 fails there. A plain `make test` still skips them with a line.

Each line undone in a clone, exit codes (1: the test ran and failed):
- `run-stepback`, by the program for here / test.14 / test.15: the count in its table row 1 / 1 / 1; the save stores the step as it is in RAM 1 / 1 / 1; the count written after a failed write too 1 / 0 / 0; no count for a store with none after one 1 / 0 / 0.
- `pwrold_t15`: the step not worked out again 1 (2,341 powers give more there), Watt protection left out 1 (178), the drive windows left out 1 (8).
- `test_pwrfloor_glue`: the calibration not read and the step kept 1, a saved point that leaves the step in RAM 1. `test_chanui_keyed`: the VFO's step as it was, on a channel 1.
- Tags left out: `run-stepback` and the two power tests' lines end in an error with `NEED_TAGS=1`, and in 0 without.
The first round's undone lines are in this file at cac1343c6.

## Look at
1. The tuner and USB I/Q would be safe in test.15, but come back off and on the mic there too.
2. `docs/public/release-notes-test15.md` is corrected: test.15 to test.14 starts at defaults. The published page still says the settings stay.
3. `tools/check-store-ids.py` now takes the free ids under 432 and refuses 7, 330 to 353, 553 (but for its own name), 672, 674, 876 and 990 with the reason. Id 500 is used, for the compressor's OFF.
4. Not done on a radio: set TX lock on, region, TX range, Watt protection, SWR trip and 5 W, and switch off and on. Put test.15 on and read them: the same, a step for the 5 W, the tuner and 10 m and 6 m TX off. Put this version back and read them again.
