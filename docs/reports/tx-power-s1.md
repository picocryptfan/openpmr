# tx-power-s1: the scripts for sitting 1, prepared and dry-run (9 Dec 2026, no device)
Scripts are in `$JOB/tmp/s1/` (`$JOB` = `/home/user/.claude/jobs/8d7d82b5`), local and never committed: `s1.py` (the rows), `s1lib.py` (addresses, Tcl, parsers, the stop rule), `elfaddr.py` (ours' addresses from the ELF: `arm-none-eabi-nm` plus the DWARF from `readelf`; there's no gdb here), `oursKey.py` (`txself3.py` with a 0.3 W forward cap and a stop when TX_STATE goes stale for 0.6 s), `compare.py`, plus copies of `stocksit.py` and `startcheck.sh`. Each row writes `logs/<row>-<fw>-<UTC>.txt` (raw `.ocd`, `.swd`, `.cat` and `.log` files beside it) and checks the file was written. `--dry` prints the openocd commands and CAT frames, and touches nothing.
- **R** `s1.py R --fw ours|stock`: the guards (`tools/swd/run.py probe`, and no other openocd), then one session with the core running. It reads tx-power-b § 4 for that firmware, DMA2 S6, SAI2 A, DAC1 CR/MCR/DOR, GPIOA-K (6 words each: MODER to ODR) and the expander caches (ours: `pmr171_expanders`, from `nm`), plus ours' TX lock, watt limit and calibration state. Output is `name value` lines. Each of ours' 22 addresses is resolved from `fw.1.elf` and checked against tx-power-b's where it gives one; any mismatch is refused. All matched.
- **Q** `s1.py Q --fw ours` | `--fw stock --lbt N`: 40 m, 7.165 MHz, NFM (CAT 0x0A 6), 2 s. Ours keys at step 5, the stock at setting 5 on range 0. A poll runs every 40-50 ms: the S line, the DMA buffer from M0AR (kept to the firmware's buffer: ours `dma` 0x30000000/0x400 from `nm`, the stock's 0x30000300/128 words), and one quarter of R's list in turn. The summary gives keyed peaks per slot (\|s32\|/2^31), the last keyed R values (`k.*`), the radio's W and SWR, the supply voltage (ours only) and the unkey result.
- Q's stops. Ours has all of txself3's: listen first, state as set, path, watt limit, SWR 2.5, no TX_STATE before the key-up, an unkey checked up to 4 times. On top of those it stops at 0.3 W on the radio's meter and when TX_STATE goes stale. Ours refuses to key unless TX lock is 0, the watt limit 5, the limit on, the radio not keyed and the calibration imported. The stock has all of stocksit's: the pre-key refusals, TX timer 40 s, listen first, the trip latch, SWR 2.5, a 0.3 W cap, a poll gap over 0.4 s, 3 stale polls, the CAT unkey 3 times and then the SWD trip. The stock refuses to key unless `ts+0x297` (0x2405d637) reads 0.
- **L** `s1.py L --fw ours|stock [--lbt N] [--start N] [--top N]`: one Q per rung, ours at steps 5-15 (15 is oursKey's own cap), the stock at settings 5-10. After each rung it stops for good at the first of: refused or not keyed, unkey not verified, an SWD error, stale reads or no keyed polls, no reading on the radio's meter, forward 0.3 W or more, SWR over 2.5. Each rung's line goes into `L-<fw>-<UTC>.txt`: W, SWR, raw forward and reflected, DMA peak, supply voltage, factor, stop.
- **V** `s1.py V`: the stock's row-16 bytes and `ts+0x297`. Receive only, no CAT.
- **prep / restore** `s1.py prep|restore --fw ours|stock`. Ours: the originals of TX lock, `pmr171_watt_w[0]` and `pmr171_watt_on` are saved to `logs/prep-ours-orig.json`, then the RAM is set to 0, 5 and 1 and read back. Setting `watt_on` 1 is my choice: without it the limit isn't applied. Restore writes the originals back and reads them back, then sends a CAT frequency change (+1 kHz, then back), waits 10 s, restarts by openocd `reset run`, waits 20 s and reads again. The stock: `ts+0x297` is saved, set to 0 and read back, and restore puts it back.
- **swap** `s1.py swap --to stock|ours`: `run.py restore-all --write`, then prep for the stock. For ours: `run.py flash-boot-test fw.1.elf --write`, then up to 3 restarts until `pmr171_calib_imported` 1, source 1-2 and result 1-2 (`pmr171_eepromcal_glue.h`). `startcheck.sh` is logged on ours only, since it reads test.9's addresses.
- **compare** `compare.py --r-ours F --r-stock F --q-ours F --q-stock F --l-ours F --l-stock F`: a table for avenues 2-7 (sensor null and trim; SAI, DMA and the factor, rx and keyed, with the peak difference in dB; the translate; DAC CR, MCR and DOR; GPIO ports whose MODER or ODR differ, with the XOR; the expander caches; each ladder rung).
- **Tests**: `python3 -I -m pytest -q test_s1.py` passes 26 (the stop rule, the parsers, the ELF lookup, the Tcl, compare on made-up files); `test_stocksit.py` passes 28. A mutation run deleted each of the 7 stop checks in `ladder_stop` in turn, and 1 to 3 tests failed each time.
- **Dry runs**: all 13 rows exit 0, 96 kB in total (`logs/dry/`). R is 2.6 kB ours and 2.1 kB stock; Q 4.0 and 5.5 kB; L 44 and 33 kB; the rest under 1.1 kB each.
- **Where the brief and the code differ**: ours' step isn't 1/20 of FULL. Its factor reads 0.092 at step 12 against 0.193 at FULL (`run-ssb-m5-s12.log`, `full1.log`), which is about 1/25 a step. So step 5 is about 0.2 of FULL by that factor, and L records the factor for every rung.
- **Not known**: how long ours takes to save after a CAT change (10 s is my choice), whether `reset run` leaves the receive path as a power-off would (device-runs, Known limits), and whether a poll this long stays under the stock's 0.4 s gap. If Q stock stops on "poll gap", raise `groups()` from 4 to 6.
- **Order for the coordinator** (the radio runs ours, test.9). Tell the owner before each key-up.
  1. `R --fw ours`
  2. `prep --fw ours`
  3. `Q --fw ours`
  4. `L --fw ours`
  5. `restore --fw ours`
  6. `swap --to stock`
  7. `R --fw stock`
  8. `V`
  9. `stocksit.py rx --band 40m --hz 7165000 --mode NFM --secs 2`, for the `--lbt` value
  10. `Q --fw stock --lbt N`
  11. `L --fw stock --lbt N`
  12. `restore --fw stock`
  13. `swap --to ours`
  14. `compare.py` on the six files.
  Each step is one call, `cd $JOB/tmp/s1 && python3 -I s1.py ...`.
