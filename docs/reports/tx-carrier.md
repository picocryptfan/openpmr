# tx-carrier: the stock's TX frequency set (step 8) on key-up, and its undo (9 Dec 2026)
In progress. Done: `firmware/txcarrier` (key-up and unkey write lists), `bk4819_write_keyed`, host tests.
Next: the fork's glue (`pmr171_txcarrier_glue.c`, hooks in `RadioManagement_SwitchTxRx`), then the checks.
