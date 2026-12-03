# pf2-fix: inline channel erase again, one-pass save, autosave skips transfers, Oproto per pass

Job pf2-fix, 3 Dec 2026. Main `parity-fix-2`, fork `parity-fix-2` (`mchf-eclipse/`). No device.

1. **Inline erase again** (fork 651b09d2, main e73c5900). Removed: `Pmr171Flash_ChanEraseStart`/`ChanErasePoll`, `bg_erasing`, `Pmr171Chan_EraseBusy`/`EraseFinish` (the TX wait in `RadioManagement_SwitchTxRx`), the queued saves and ext refusals during an erase, the power-off wait, the autosave's and PTT's erase-busy gates. Kept: the corrected bank 2 comment (now on `Pmr171Flash_ChanErase`), the guard checks, `pmr171_flash_ready` clearing SER/SNB, the bank-2-idle wait in `pmr171_fw_read_n` (one SR2 read now). Retry cap in `chanstore`: N = `CHANSTORE_ERASE_TRIES` 3 failed erases in a row, then no more tries till the next boot; word `pmr171_chan_erase_stuck` = that sector (12 or 13), 0 none. Test `t_erase_cap` in `test_chanstore` (10 services, 3 erase calls).

Next: item 2 (one-pass save).
