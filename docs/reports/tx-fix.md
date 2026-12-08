# tx-fix: tx-review-2's findings 1, 2, 4 and 7 (8 Dec 2026)
Brief `docs/briefs/tx-fix.md`. Main from 6a172455, fork from 3ca6874e, branch `tx-fix` in both. In progress.

## Findings
- 1: `txsw_move_refused` (`firmware/txswitch/txswitch.c`); tests in `test_txswitch_fill.c` fail with the band compare taken out (2 FAIL).
- 2: `txsw_tune_step`; test in `test_txswitch.c` fails with `tx_on` taken out (1 FAIL).
- 5: `docs/hardware-unknowns.md` row 48.

## Next
Fork: glue `Pmr171TxSwitch_MoveRefused`, ChangeFrequency's TX branch, `Tune`, `PaOff`, the key-up clamp; pin check; builds and checks.
