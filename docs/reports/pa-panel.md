# pa-panel: the PA key's panel sets the real TX power step (10 Dec 2026)

Brief `docs/briefs/pa-panel.md`. Branch `pa-panel` in both repositories, based on usb-control (main 6e6cee47, fork 3929cc77).

## What changed
- Power panel (PA press): one row, "Power step" 1-25, default 5 (a fresh store's step), held at the ends, no wrap (`firmware/uikeys/uikeys.c`, new source `UK_SRC_PWR`). The glue loads it from `RadioManagement_PowerStepSet` when the panel opens and sets it with the new `RadioManagement_SetPowerStep` (fork `radio_management.c`), which the link's STATE_SET now calls too (`pmr171_oproto_glue.c`): one setter, held to 1-25, false and nothing changed when the board is not in steps. It sets `ts.power_level` through `RadioManagement_SetPowerLevel`, as the app's change did, so it is saved the same way. TX rules and protections untouched (no file under txswitch, txcarrier, txprotect changed).
- While the panel is open, `pwr_poll` redraws the row when the step changes elsewhere (the app, CAT). The main view's "PA L n" and the app's STATE read the same `ts.power_level`.
- Range: ours has no power range. CAT 0x2C's range (`pmr171_pwr_range`, RAM only) only scales the next CAT 0x28 and moves no power, so the row went. Drive: the drive is the stock's rule at the step (`Pmr171EepromCal_HfFactor`), no setting of its own, so the row went. Both in `development/hidden-settings.md` § 2.
- PA hold (`UK_A_PA_RANGE`): now nothing (keys plan says "H or L range"; with no range in ours there is nothing to switch). The enum value stays, unused.
- Commits: main 02461d11, fork 8fd2c6e3.

## Tests
- test_uikeys and test_uikeys_rxonly: 12,530 checks, 0 failed. Each fails with its line changed: source back to NONE (3 failed), range 1-20 (4), the hold back to PA_RANGE (2), default 8 (1).

## Next
- Panelsim scene `papanel`, then the checks, build, device read.
