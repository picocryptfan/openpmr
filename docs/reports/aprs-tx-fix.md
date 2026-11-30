# aprs-tx-fix: aprs-review's findings on the aprs-tx branch

Brief `docs/briefs/aprs-tx-fix.md` (on `master`). Main `aprs-tx` (master merged first: cf5be95, no conflicts), fork `aprs-tx` from 3ef643bc. Written 30 Nov 2026 by the aprs-tx-fix job.

## Fixes (fork ccc9ac24, ce9bc4fc and 8ce6ad63; tests in `firmware/test/test_aprs_glue.c`, 482034e and 4c716bd)
1. **Finding 1.** A send is refused unless the TX audio goes through the FM branch (`env_fm_path`: not DIGIQ, no digital mode, no CW text, frequency translation on); a beacon turn is skipped the same way, and a send ends (`APRS_S_PATH`) if that changes. Whatever the audio does, a send ends (`APRS_S_TIME`) once `aprs_send_ms(bits)` has passed since TX came on: the bits at 1200 baud rounded up, plus 500 ms. The margin covers the key-up mute that holds the first samples back, a main-loop pass or two and the codec buffers; the longest frame ends by about 3.4 s, inside the 5 s Bluetooth idle. Tests: the helper's values, and a send whose audio never reaches the branch held until the bound and unkeyed by it.
2. **Finding 2.** `Pmr171Aprs_SendFrame` returns `OPE_LISTEN_ONLY` without `env_in_control(port)`, before anything else. Test: no request, nothing held.
3. **Finding 3.** The frequency (`df.tune_new`) is taken when TX comes on, not at `start()`: the key-up sets the dial back to `tune_old` (`radio_management.c:747`). Any change after ends it (`APRS_S_FREQ`). A change between the request and TX on (at most 1 s) is checked by the TX check at key-up.
4. **Finding 4.** Under `PMR171_RX_ONLY` the glue builds only the settings, the name tables and empty `Tick`/`Holding`/`Stop`; the PACKET handler answers `OPE_RX_ONLY` without calling it; the four APRS rows are left out of the menu. The settings stay in the EEPROM table (ids 544-547 unchanged). The rx host test now checks no TX request in 120 s (it used to check a refused request, since the code was there).
5. **Finding 6.** A link send whose key-up is refused after the accepted reply answers ERROR `TX_REFUSED` about the PACKET's seq on its port (`Pmr171Oproto_SendError`, new; `SendFrame` takes the seq). Test: port 2, seq 5, once; none for a send that keyed.
6. **Finding 8.** A change of APRS BEACON never brings the next beacon nearer than the interval after the last beacon key-up. The old test "back on: keyed within 30 s" now checks none within the interval, again after a second change, then a key-up one interval after the last.

7. **The new warning.** The bool-order check failed on 3ef643bc: the glue included `cat_driver.h` after `oproto.h` (`<stdbool.h>`). UHSDR headers now come first (fork 8ce6ad63); firmware-pmr171 is back to 37 warnings, the baseline.

## Checks (main 4c716bd, fork 8ce6ad63)
- `make -C firmware check test` exit 0, no FAIL; glue test 45 checks, rx 2 checks, 0 failed. `make hamlib`: 33 of 33. pytest 35 passed. `node --test web/test/`: 57 pass, 0 fail.
- `tools/build-uhsdr.sh`, one at a time: firmware-pmr171, -rx and -negtest each rc=0, 37 warnings, 0 errors; layout, EEPROM, pins and bool order (90 files, 0 failing) ok; the rx image holds `Pmr171TxPolicy_RxOnlyRefuse`.
- `nm` on the rx ELF: none of `hdlc_tx_build`, `afsk_mod_*`, `bcn_frame`, `Pmr171Aprs_SendFrame`, `Pmr171Aprs_TxAudio`. But `nm` finds no `Pmr171Aprs_*` in the full ELF either (LTO inlines them), so it proves little. DWARF backs it up: the rx ELF has no entry for `Pmr171Aprs_SendFrame` or `TxAudio`, and its 6 entries for the others have no `low_pc`, so no code. Confidence medium; a map-file check would settle it.
- First run (fork ccc9ac24/ce9bc4fc) failed the bool-order check: fixed above.

## Open
- Finding 5 (silence can outlive a send), 7 (busy sense needs squelch above 0), 9 (note): not touched.
- `docs/protocol.md`: PACKET's text should say a refused key-up answers ERROR after the reply (not edited here).

## Next
Review of the fork's aprs-tx at 8ce6ad63 (findings 1-4 fixed); then the protocol.md line above. `build/uhsdr/` in this worktree holds the three images from these builds.
