# store-v3: CHS2 on master's channel layout 3

Opus high, 11 Dec 2026 UTC. Main `store-v3` (merge 898f1562, tests 4216f600, Makefile 1bbed7d9), fork `store-v3` (merge 6c7c8031, fix 2c42d6fa). No radio, nothing flashed.

- **Came over**: `origin/store-v2` merged in both repositories (main 51 commits, 13 files in conflict; fork 8 commits, 4 files): CHS2, the migration from 10-11 and CHS1, the wrappers, guard 12-13, every fix of the three reviews, Reset store, storedump, the store-run rows. Merge fixes: Reset store's settings key moved to `ST_KEY_NONE + 50` (+8 is master's Low voltage cutoff); `TXR_STORE` (wire 17) added to `txrefuse` for store-v2's `TXP_REFUSED_STORE`, and the web client's text for 17; one `Pmr171UiApps_Up` (both pages); test_flash_store's `case_pg_late` ported to CHS2 (the valid page and its mark are no longer checked).
- **Layout 3** (`chs2.[ch]`): CHS2 layout byte now 0x83 (0x82, store-v2's never-released base, opens read only). The migration reads a CHS1 store of layout 2 or 3, its chan+ext entries included. The base gains an inline map: an inline-form ext packs as 4 bytes, so 1000 channels each with an ext and every setting fit (3,837 words of 4,096). Log entries added: chan+ext of 4 words (inline ext) and of 5 words (any ext), one CRC each; `chs2_put_both` writes one, the glue's `c_store_both` calls it. `chs2_get_ext` copies out.
- **chan-capacity finding 1**: settled for CHS2: any ext goes with its record in one entry, so ERROR 10 always means the channel is as it was.
- **Found and fixed (no review had it)**: the ext reserve counted only today's channels, so exts added before channels could later make a copy too big and refuse every save. Now an ext that grows the next base needs room for every channel, the exts and 64 words: 640 exts of 16 bytes beside 1000 channels (all 1000 when inline).
- **Migration R1**: as store-v2 built it; the CHS1 sector is not marked: CHS2's header wins over a CHS1 one in `chs2_open`, and the CHS1 copy stays for a downgrade until a copy erases it (review 1 finding 3).
- **Reviews**: review 1 findings 1-6 fixed in store-v2's fix jobs (1-2, 4-6) and fix job 3 (3, 6(a)); 7 (old keys stay in 10-11) left for `layout-11` by design. Review 2: 1-3 fixed (fix job 3), 4 not known (needs an SWD read), 5-6 done (fix job 3 item 3). Review 3: 1-5 fixed (fix job 5); 5 leaves whether the bootloader clears RCC_RSR not known.
- **Tests** (main 898f1562 code): test_flash_store 49/49, test_chanstore ok, test_fault 7/7, test_chan_glue 9/9, test_txp_glue all passed, test_txpolicy passed, test_uiapps 67,015 checks 0 failed, the rest of `make test check` passed but for test_uiapps (fixed after). test_chs2 on 898f1562: 40,865 checks, 1 failed: the live words, 3,733 to 3,737 (the inline map's 4 words), expectation changed. New (4216f600): `t_layouts` (migration cut at every step from layout 2 and from layout 3), `t_both` (chan+ext saves, inline and 16-byte, cut at every program; a chan+ext save needing a copy cut at every step), `t_reserve`. On 4216f600: test_chs2 89,877 checks, 0 failed, 457 s (layout 2 migration 3,732 steps cut, 3,731 kept the old stores, 1 the new, 0 bad; layout 3 3,826, 3,825, 1, 0; chan+ext copy 3,833, 0 bad; the inline and 16-byte chan+ext saves 4 and 5 programs, each cut kept the old channel). Its Makefile timeout raised to 900 s (1bbed7d9). `pytest -q tools/swd`: cut at 250 s with 250 tests passed and none failed; the rest not run.
- **RX-only build** (same commits): rc 0, 36 warnings, layout ok, bank 1 145,832 B free.
- **Bank 1**: fork a57da37f (bank2-code report) 75,968 B free; store-v3 (fork 2c42d6fa, main 898f1562) `firmware-pmr171` rc 0, 36 warnings, layout ok, store and guard 0x08180000-0x081BFFFF, bank 1 846,560 B used, 70,944 B free (5,024 B for the store, 5,408 B above the 64 KB floor); sectors 8-9 259,167 B.

## Next
Done: items 1 and 2, item 4 in part, item 5. Left:
1. `make -C firmware test check` on the final commit (test_chs2 alone passed; the rest passed on 898f1562 before the uiapps fix, which test_uiapps then passed alone); `pytest -q tools/swd` to the end.
2. Mutants (none run): each new check with its line taken out (v1 chan+ext accept in `scan_log`, layout 2 in `header_kind`, `s->model->channels` in the reserve, the 4-word chan+ext, the inline bit in `set_ext`).
3. Item 3, the HELLO_ACK CHS2 bit (protocol doc, firmware/oproto, both clients): not started.
4. `tools/swd/run.py store-check` reading CHS2 with `test_run.py` cases: not started; then `tools/capped.sh python3 -I -m pytest -q tools/swd`.
5. Panelsim (detached, over 10 min): not run. The web client's test for code 17 not run.

Radio run (the owner's OK): `tools/swd/store-run.sh` on a radio whose store is layout 3 with chan+ext entries: every setting, key, channel and ext came over; then a chan+ext save, a restart, and a downgrade to master's build (CHS2 read only, CHS1 kept).

## store-v3-2
Written 11 Dec 2026 (store-v3-2). Main 55432604 and 7e40a981, fork 5fc062ac.
1. HELLO_ACK bit 30, the CHS2 store (55432604, fork 5fc062ac): `chs2_in_use` (an active CHS2 copy), `Pmr171Chan_IsChs2` in the caps word, `docs/protocol.md` §2 and §7; web `O.Cap.CHS2` and `storeWords` in the update panel (`upd-store`), `pmr171 fw status` prints a store line. Tests: test_chs2 (t_layouts, before and after the migration), web serial-update.test.js, pmr171 test_fwupdate_cli.py.
2. store-check reads CHS2 (7e40a981): chs2.c's header_kind (base CRC, maps, inline bits), chs2_open's pick (CHS2 before a v1 sector, kept for a downgrade) and scan_log (all six entry kinds); 0x82 named, rc 3, read only. 9 new cases in `test_store_check_chs2`.
3. TX reason 17: the web app already named it (`TX_CHECKS_MORE[17]`, from store-v2); oproto.test.js still asserted it unnamed (line 266, written before store-v2-fix-3), so it failed. That stale line now checks 18 is unnamed (55432604). The `pmr171/` client lists no TX reasons.
Next: mutants (running), the full checks on the final commit, the two builds.
