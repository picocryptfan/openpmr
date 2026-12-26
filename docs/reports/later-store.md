# later-store: what 1.0 must hold about a store written by a later version

Branch `later-store`, from master 748c18e67. Not tried on a radio. Host tests and the ARM syntax check only; the firmware build is queued.

## 1. The rule and its tests (66c272fa2)
- The rule is a comment in `firmware/chanstore/chs2.h`: a store with this version's own header (0x83, 1,024 ids) is its own, whatever else is in the log.
- `test_chs2 later` (21,963 checks, also part of the whole run) writes a later version's store by hand and reads it back, before and after this version's own copy.

| In the later store | What happens here |
|---|---|
| Ids 1024 and up; key slots past 4; a record, an ext or both for a channel past the model's | Skipped with no note, everything known read, saves work. This version's next copy leaves them out |
| Any id under 1024 | Kept, through copies too |
| An unknown entry type | Skipped with no note while it is last. A good entry after it counts it as a lost save, so a later 1.x must not add one |
| 2,048 ids or layout 0x84 in the header | Read only: the older copy's settings, or none |
| A base one word longer | Damaged, nothing used |
| A copy cut before its header, higher ids already in it | The older copy, whole. A cut inside the header word: damaged |

- Each skip was taken out in a copy (`chs2.c`: the id, the key slot, the three channel checks, the unknown type, the count of ids, the layout, the base's length). All 9 fail the test with exit 1; with none taken out it passes.

## 2. A value out of its range stays until its setting is changed (381859a93, simplified in 1b2d59ccf; 50c68ec90 and 0d4ac52b1 are one line each)
- **How:** a save skips a row when loading its stored value gives another value than the stored one, and that value is what RAM holds now. The load itself is asked (`UiConfiguration_RowOut`), so the rule can't drift from the ranges. Once the user changes the row, RAM differs and the row is saved as before.
- **What runs** is always RAM, loaded with the same safe values as before. The app, the screens and CAT's own commands read RAM. One read took the raw store: UHSDR's FT-817 EEPROM read (0xBB, 0x8000 and up). It now answers with the value in use (`UiConfiguration_ReadInUse`). For a setting stored in the form test.14 and test.15 can't read (0x81, 0x84), it now gives 1 or 4 instead.
- **RAM:** two flags, 2 bytes, no buffer, so nothing in DMA memory.
- **Load defaults** and a store with no record of ours write every value. The start with frequency defaults writes every mode. Reset store erases both sectors, as before.

**Never kept, written as before:**
- **Power step, Tune power, the steps' marker, watts, Low power.** The first four are read by each other: a later version's watts left beside a step set here could be more power than was set. Low power out of range loads as on here but off in test.14 and test.15, which then raise a low step.
- **The dials.** They have no range of their own in the store. One this radio can't tune is replaced at the first save, as before.
- **Values the radio itself changes after the load:** the one-time markers, UHSDR's band-edge set (follows the region), the filter memory of the mode in use, and the mode memory of the band in use when the start mode differs.
- **The tuner memory** (72 ids, not in the settings table) is written whole at each stored match.

**Limits**
- Picking the value already shown changes nothing, so the later version's value stays. An app restore that sets the same value is the same case.
- A UInt8x2 value and a mode with its digital mode are one setting: changing one half saves both.
- TX lock out of range loads its default. That is on in the tester builds and would be off in a build with `PMR171_TX_LOCK_DEFAULT` 0. Not changed here.

**Every writer of the settings**

| Writer | Way in |
|---|---|
| Autosave, its count and its turn-over; power off; the update's and the link's restart; UHSDR's own save | All `UiConfiguration_SaveEepromValues`: table rows through `KeepsRow`; modes, filter memories and transverter offsets through the three `_Kept` writers |
| A change in the app, CAT or a restore | Sets RAM; the autosave writes it |
| Load defaults | RAM, then a save with everything written |
| The entry count | Straight in, 1013, the save's last write |
| Calibration import (`pmr171_eepromcal_glue.c`), tuner memory (`pmr171_tuner_glue.c`) | Straight in, their own ids |
| `run.py` | Writes no settings of its own: whole images and sectors |

- **An app restore with a value out of range:** refused as before, by the page for number rows and by the radio (`menuwalk.c`, `MW_ERR_BAD`). A backup made here holds the value in use, not the kept one.

## 3. A protection row past id 1018
Not a check in 1.0, as nothing here would use it. `txpr_row_lost` asks the saved count, which stays test.14's 1013. So it is right only for rows test.14 has: a new row at 1013 or up never counts as lost, and one at a free id under it counts as lost in every store that never had it.
- A new row needs a mark in a second id, saved beside it: lost when one is there without the other, never saved when both are missing. 1.0 leaves both ids alone through saves, copies and Load defaults (`t_later`, `case_newer_store`), so it needs no more than that. The rule is in `ui_configuration.h` at `PMR171_STORE_COUNT` and at `txpr_row_lost`.
- The build stops if either row that uses the check today (Watt protection 673, Low power 996) moves to 1013 or up.

## 4. What test.14, test.15 and test.16 see
The store's form is the same. `run-stepback` now has test.16 beside the other two, and puts 17 values out of range (and two that are not kept) under 30 of its 90 stores, before two starts and saves here. Loaded with each version's own code from its tag, all three run the same TX lock, TX range, region, Watt protection, SWR trip, TX timer, power, tuner and 10 m and 6 m TX as this version does. `case_newer_store` reads the old values back after a save.

## Tests
Run at 0d4ac52b1, each through `tools/capped.sh`:
- `test_chs2` whole: 174,467 checks, 0 failed. `test_save_result` 24 of 24, with the new `case_keep_unknown` (11 out-of-range values in table rows and 6 outside it, through the save, the autosave, power off and the restart). `run-stepback`: here, test.14, test.15 and test.16, 90 stores and 188 cut first saves each, 0 failed.
- `test_ft817ee` (three builds), `test_restart_save`, `test_restart_glue`, `test_chanui_keyed`, `test_digisrc`, `test_txprotect`, `test_calhold`, the store-id and save-result scripts and `settings-rows-check.py`: 0 failed.
- The other binaries that read a file changed here, `test_fmapp`, `test_menuwalk`, `test_pwrcap_glue`, `test_settings`, `test_txp_glue`, `test_uikeys`, `test_catptt_glue`, `test_cwside`, `test_fdvtail`, `test_ft817mode`, `test_pttrefuse`, `test_stopkeys`, `test_tuneoff`, `test_flash_store`, `test_chan_glue`: 0 failed.
- `armsyn.sh`: 54 files, 0 errors. `test_calhold` failed once before 0d4ac52b1: it took a forward declaration for the function it reads.
- Not run here: panelsim and the full suite (the merge check's).

Lines taken out in a copy, each failing its test with exit 1: a row never kept, kept though changed, kept after Load defaults (rows and modes), Low power kept, Tune power kept, watts kept, a load that forgets the forms stored for the older versions, an offset or a mode never kept, CAT giving the kept value. A filter memory never kept: exit 1 in the first run (381859a93, the same line); the second run of it ran out of its 100 s on the loaded computer.

## The TX review (26 Dec 2026): no High finding, two changes made
1. **A stored TX lock that is neither 0 nor 1 loads as on in every build** (`UiConfiguration_ReadNotOld`). Before, a kept 2 ran as on in a tester build and as off in a build whose default is off. The default stays for a store with no lock in it. Test: `case_keep_unknown` with a default of off.
2. **A value over 255 in a row of 8 bits is never kept** (`UiConfiguration_KeepsRow`), and `chs2.h` says a later 1.x stores none. test.14 and test.15 read the low byte alone: a kept 0x100 gave TX lock off there, 0x102 Wide open, 0x10A an SWR trip of 10, 0x132 50 W. Test: `later_store`'s second set, eight such rows, 270 checks fail with the line taken out.
- Low power comes back on at each start while Watt protection's value is one it doesn't know. On master the first save ended that. The direction is less power.
- Not changed, as on master: USB control out of range loads as Allow, its default.
- After the two changes, 400 random stores of the 22 transmit rows load as on master in every row but Low power (the reviewer's run). `test_save_result` 24/24, `run-stepback` 4 of 4 with 0 failed, `test_calhold`, `test_ft817ee`, `test_restart_save` pass, ARM syntax 0 errors.

Not tried on a radio.
