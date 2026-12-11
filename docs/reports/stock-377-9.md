# stock-377-9: V3.7.7's addresses for the SWD rows (11 Dec 2026)
Brief `docs/briefs/stock-377-9.md`. Static only, no device. Code commit `49890085`.
Method: V3.7.2's sites from `tools/stock-ana.sh xref` (the SWD backup's app); each site's code window found once only in V3.7.7 (`FW-NEW.bin`) with call targets and literal offsets masked (and, for a ts field, the use instruction itself), then the V3.7.7 literal or instruction read. A scratch matcher outside the repository; deleted. Counts are sites matched; unmatched sites (changed code nearby) are not counted, and none disagreed unless said.
## Addresses (V3.7.2 → V3.7.7)
- Key map `0x2405d988` → `0x2403ed84` (high): 10 of 11 literal sites (the set and clear routines `0x0806dc98`, `0x0806dcfc`), all `0x2403ed84`; it is ts+0x5e4, the -4 rule.
- SPI4 table `0x24000ca4` → `0x24000ca8` (high): 2 of 3 sites in `0x0806b7f8`.
- PLL object `0x2405d208` → `0x2403e608` (high): 3 of 8 sites; same move as ts (`0x1ec00` lower); stock-377-8 names `0x2403e608` too.
- EEPROM copy `0x2405d994` → `0x2403ed90` (high): the copy routine `0x0806e200` ↔ `0x0806f2a0` is the same code (base literal, `movw r2, #0x49a`, store byte at ts+0x24d/+0x24e ↔ +0x249/+0x24a); V3.7.7 loads `0x2403ed90` at 3 sites (`0x0806f1d8`, `0x0806f22e`, `0x0806f2a4`) as V3.7.2 does `0x2405d994` at 3.
- Flags: `0x2405e1ec` → `0x2403f5ec` (stock-377; 16 sites here); its +1 stays +1 (12 use sites) → `0x2403f5ed`; `0x24016f8c` → `0x240185c0` (6 of 12 sites, the frequency set `0x08046fd4` ↔ `0x08047670`); `0x2400dd04` → `0x2400dd24` (12 of 43 sites), its +8 and +0x14 unchanged (2 and 3 use sites) → `0x2400dd2c`, `0x2400dd38`. High.
- ts fields (use sites, V3.7.2 offset → V3.7.7): +0x1d (4), +0x1f (3), +0x4c (4), +0x64 (4), +0xb3 (89; one more matched a `movs`, a false match) unchanged; +0x1e6 → +0x1e2 (3), +0x1f8 → +0x1f4 (5), +0x24e → +0x24a (2 and the copy routine), +0x45a → +0x456 (28), +0x5a2 → +0x59e (7), +0x5bd → +0x5b9 (3), +0x5cf → +0x5cb (10). High.
- Correction to stock-377-6 § 1: `0x2400dd24` is V3.7.7's FHSS block itself, not 0x20 past it (`0x2400dd04` is V3.7.2's).
## Not known
- A/B saved copy (`ab_saved`, V3.7.2 `0x30000fdd`): not known for V3.7.7. The start-up restore `0x0804e17e`-`0x0804e182` ↔ `0x0804e6e6`-`0x0804e6ea` copies byte +0x89 of r5 to ts+0x1f, and r5 is `0x2401773c` + 0x74 × index (`0x0804e102`-`0x0804e106`; V3.7.7 `0x24018d6c`, `0x0804e66a`-`0x0804e66e`), while `0x30000f54` (V3.7.7 `0x30001c54`, 20 sites) is r4 there. So V3.7.2's `0x30000fdd` (= `0x30000f54`+0x89, exp4-setting) looks not to be the byte this routine reads: inference, r4 and r5 not traced to `0x0804e17e`. Settles: read the restore whole in both images.
- The other ts offsets (only those listed are in the table; `stockaddrs.ts_field` refuses the rest).
## Code (`49890085`)
- `tools/stockaddrs.py`: V3.7.7 gets keymap, ts, tsoff (the 12 offsets above), spi4, pll, eeprom, flags; ab_saved None. V3.7.2 gets the same names with run.py's old values. New `ts_field(version, off)`.
- `tools/swd/run.py`: `stock_select` sets every stock address from the table (ts fields through `ts_field`), rebuilds the save-poll loop and the watch forms (they were built at import with V3.7.2's key map and expanders). On V3.7.7 stock-ram, keys, eeprom-cache, save-poll, watch keys and watch bt now run; tune refuses (ab_saved not known).
- `tools/swd/test_run.py`: `test_stock_v377_refuses_what_it_does_not_know` now checks tune's refusal (stock-ram and keys run now); new `test_stock_v377_reads_its_addresses`, `..._watch_reads_its_addresses`, `..._tune_addresses`.
## Checks
- `tools/capped.sh python3 -I -m pytest -q tools/swd`: 259 passed (256 before, 3 new), on the tree of `49890085` (the run started before the commit was made; no file changed between).
- Each of the 18 new V3.7.7 table lines (keymap, ts, the 12 tsoff entries, spi4, pll, eeprom, flags) taken out one at a time: the `stock_v377` tests fail each time.
- Docs not updated here: `docs/device-runs.md` and `docs/reports/stock-addrs.md` still say no run.py row runs on V3.7.7.
