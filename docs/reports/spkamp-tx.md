# spkamp-tx: the speaker amp off while keyed, as the stock does it

Brief `docs/briefs/spkamp-tx.md`. Source: `docs/reports/stock-377-7.md` § 1 (74ed992f), V3.7.2 `0x08051880`.

- Done (master-side 3a910ac7, fork 52f35178): `txsw_spk_key` puts exp 0 bit 3 low as step 0 of the key path, before any TX pin, in every mode but CW and DIGI (`0x08051ad2`-`0x08051ae4`, `0x08051b50`-`0x08051b5a`); `txsw_spk_unkey` sets it high as the unkey's last step (`0x080518bc`-`0x080518c2`). Source plays no part. The row carries it (`spk_tx_off`, `spk_exp` 0, `spk_bit` 3: PMR-171 only; other rows leave the amp alone). Glue: `Pmr171TxSwitch_KeyOps` and `UnkeyOps`; ours' `DEMOD_*` 0-6 are the stock's mode numbers 0-6 (`uhsdr_board.h:45`), mapped one by one.
- Unkey level, my choice: back to what it was before the key-up (the expander's output shadow), or on if ours' volume code asked for it while keyed. The stock sets it whenever it cleared it; ours differs only when the amp was off at the key-up (before the first volume write, or after the power-off cut), where it stays off as ours' audio state has it.
- Other writers: only `Pmr171Expander_SpeakerAmp` (volume update, `ui_driver.c:3384`) turns the bit on; it now asks `Pmr171TxSwitch_SpkMayOn()` and leaves the write to the unkey while keyed. The power-off cut (`pmr171_expander_glue.c:287`) only clears it; no other `expander_set*` write touches exp 0 (search). The exp 0 bit 5 panel reset keeps bit 3 through the shadow.
- Key-up failure: the amp step is step 0, so an exp 0 write failure refuses the key-up before any TX pin (`txsw_key_failed`); the unkey's steps then run and put the amp back.
- `TXSW_MAX_OPS` 18 to 19 (the unkey's 18 steps plus the amp's; a static assert holds it). No DAC, drive, PTT pin, TX range, TX lock, SWR trip or protection step changed: the tests compare every other key and unkey step to the list before.
- Tests (`firmware/test/test_txswitch_fill.c`): USB, LSB, AM, FM, CW, DIGI by each of the 6 key sources at 14.2 and 145 MHz: the bit keyed, another writer keyed, the bit after the unkey, the other steps unchanged; plus off-before, asked-keyed, a second key-up, a refused key-up, no room, a row without it. Mutants (each under `tools/capped.sh`): 12 of 12 lines taken out fail the test; `TXSW_MAX_OPS` back to 18 fails the build's static assert. One line no test could catch (`s->restore = 0` at the unkey) was dead and is gone.
- Not host-tested: the glue's mode map and amp read (fork code, no harness).
- Runs: test_txswitch, test_txswitch_fill, test_keyup_ops (26 lists, hash 0x9dfa5581), test_txsweep pass on 3a910ac7.
- Builds: see Next.
- Keyed read to confirm on the radio (stock-377-7 § 1): exp 0 bit 3 keyed by mic in USB 0, in CW 1, after each unkey 1; the same keyed by CAT in FM (0).

Next: the two image builds, then this report's build line.
