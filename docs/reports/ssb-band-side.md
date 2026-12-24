# ssb-band-side: voice SSB on the band's recommended side (22 Dec 2026)

The owner's yes to #239's question 2: voice SSB goes to the band's recommended side (`uk_sb_rows`) on every band change and every jump into another band; a hand pick of LSB or USB holds until the band changes. Based on #239's head 6877e3e2 (Aram's latest review: APPROVED at that head); merges after #239.

## Done
- Test first, dca6c684 (`test_modeset_glue`): voice USB on 20 m, CAT/STATE_SET jump to 7.15 MHz with 40 m's memory in USB: LSB; a USB pick held over a keypad jump and a CAT jump inside 40 m; keypad jump into 20 m from USB with 20 m's memory in LSB: USB; the band list from a 20 m LSB pick to 40 m: LSB, the pick saved in 20 m's memory; a band key back to 20 m: USB; the band in use picked again: the pick held; the A/B swap on 20 m: VFO B's LSB held; FT8's LSB pick across a band change held; CW stays CW across a jump. On dca6c684 (code of 6877e3e2): 3 failed (lines 330, 341, 344).
- Fix, 4d3b9e4c: `Pmr171ModeKey_BandSide` (SideAt, plus voice SSB on `Pmr171ModeKey_SsbSide` when the demod is LSB or USB and the mode left doesn't keep its side in the demod) used by `band_to`'s jump path; `Pmr171ModeKey_BandNew` used by `UiDriver_SelectBandMemory` only when the band index changes, so the band in use, the A/B swap (`BandDemod`) and the restart (`SbLoad`, `SideAt`) keep the side in use.
- Changed assertion, named for review: `test_modeset_glue.c:265` (sb-digi round 2) expected the band memory's voice USB on 40 m after a band change; under the owner's new rule it is LSB, so the check now expects LSB. The test's purpose, DIGI's LSB kept after the jump, is unchanged. The old "plain SSB keeps its own mode on a jump" block (USB carried to 40 m) is replaced by the new test above.
- Manual: `docs/manual/07-modes-and-apps.md`, the modes paragraph.

## Defaults chosen
- "Band" is UHSDR's band (`ts.band->band_mode`). A jump into general coverage (no ham band) keeps the side in use, as before.
- A channel recall (`pmr171_chanui_glue.c` `set_cat_mode`): every stored record names LSB, USB or a mode with no side, so no recall "names no side"; a stored LSB or USB still applies as stored (brief vs code: none to change).
- The link's STATE_SET tunes first, then applies its mode, so an app's explicit LSB or USB wins over the band's side.

## Tests (on 4d3b9e4c)
- test_modeset_glue: ok (0 failed); test_modekey_glue: ok (0 failed; its restart test covers voice LSB on 20 m left alone). Only these two binaries build the changed functions (firmware/Makefile). No full suite (merge check runs it).
- Firmware build: queued in the coordinator's build queue, not run by this job.

## Not done
- Radio, receive only: voice USB on 20 m, band key to 40 m: LSB; pick USB on 40 m, keypad to 7.2 MHz: USB; restart: USB; band key to 20 m and back: LSB.

Next: the queued firmware build's result, then the radio row above.
