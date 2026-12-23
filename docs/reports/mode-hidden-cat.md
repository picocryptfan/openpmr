# mode-hidden-cat: CAT and the link set modes hidden from the Mode key

Brief: `mode-hidden-cat` (22 Dec 2026, the owner's yes to question 93). No radio, no key-up.

## Found
- Stock CAT 0x0A and the link's STATE_SET bit 2 both go through `Pmr171Cat_ModeApply` (`pmr171_cat_glue.c`). It passed UHSDR's enable (`RadioManagement_IsApplicableDemodMode`: the "CW on Mode" and "Digital on Mode" bits of `ts.demod_mode_disable`) to `cat_rsel_set`, and `cat_mode_applies` (`firmware/cat/cat_dispatch.c`) refused CW and DIGI when it was off.
- FT-817 CAT's mode set (`cat_driver.c`, `FT817_MODE_SET`) reads no hidden list: it sets CW with "CW on Mode" off already (from reading the code; no host test covers it). Its keyed rule is #311's.
- The channel list's `set_mode` (`pmr171_chanui_glue.c`) still reads the enable. That's #98's work, not changed here.

## Done
- 76f46117c, tests first: with CW and DIGI hidden, `test_cat` failed 2 checks and `test_catmode` failed 1400 of 65535.
- 92678dfec, the fix: `cat_mode_applies` and `cat_rsel_set` drop their `enabled` argument. CW and DIGI always apply. LSB, USB and AM are unchanged, and NFM still needs the FM path (I/Q shift on). The glue no longer reads the enable. All users were checked with `git grep`: `cat_dispatch.c`, the glue, `test_cat.c` and `test_catmode.c`.
- 3bc289c80, docs: the manual's "on Mode" row and `docs/protocol.md`'s modes line.
- Unchanged: the keyed rules (CAT 0x0A is dropped while keyed and the link's STATE_SET checks `txrx_mode`). The Mode key's path (`RadioManagement_NextNormalDemodMode`, `IsApplicableDemodMode`) is untouched. This job didn't check whether the PMR-171's Mode list reaches it, and no host test covers the skip.

## Tests (on 92678dfec)
test_cat passed; test_catmode 840 pairs, 32775 checks, 0 failed; test_catfreq_glue, test_catptt_glue and test_setstate_glue ok. The firmware build is queued (`fw mode-hidden-cat`), with its result not known.

## Overlaps
#98 (channel recall: the channel side of the same rule), #311 (FT-817 keyed mode set, `cat_driver.c`). This job changed neither file.
