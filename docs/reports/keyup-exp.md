# keyup-exp: the HF key-up expander bits, ours against the stock's code (10 Dec 2026)

Brief `docs/briefs/keyup-exp.md`. Static, plus the local reads of 8 Dec (`tmp/txpoll/stock-key-*`) and sitting 1 (`tmp/s1/logs/L0*-stock-*`). V3.7.2 is the SWD backup's app, V3.7.7 is `firmware-V3.7.7/V3.7.7/FW-NEW.bin` (SHA-256 f5886b47fd371b2e...), both at `0x08020000` through `tools/stock-ana.sh` (listings in scratch, deleted). `vendor/PMR-171/FW-NEW.bin` in pmr171-re is V3.7.6 (SHA-256 1102424f5b4dcb31...), not V3.7.7. **No code changed**: the call budget went on the stock's code, and two of the rules need inputs ours' key path doesn't get (see Next).

## 1. Exp 5 bit 14 (tuner relay strobe): per mode, both firmwares
- Every key-up runs the source state with the band check's result (V3.7.2 `0x08047604` `bl 0x0804ee70`, `0x08047608` `bl 0x0805ccc4`): HF is state 0, code 5 (`0x0805cce2`). The latch `0x0805cc00(code)`: exp 6 bit 12 high (`0x0805cc0c`), exp 6 bits 0-3 = code (`0x0805cc20`), exp 5 bit 14 low (`0x0805cc2a`); then **if code is 5, `ts+0x142` is not 1 and `ts+0xb3` is 2, it returns with the strobe held low** (`0x0805cc2e`-`0x0805cc44`, ts = `0x2405d3a0`, literal `0x0805cc68`); else wait `0x0805cbf4` (`0x080203b4(10)`, its unit not read), exp 5 bit 14 high (`0x0805cc52`), exp 6 bit 12 high (`0x0805cc5c`).
- V3.7.7 `0x0805ce20` is the same, with `ts'+0x13e` for `+0x142` and ts' = `0x2403e7a0` (`0x0805ce4e`-`0x0805ce64`); wait `0x0805ce14`.
- `ts+0xb3` is the mode byte, 2 = CW (`bw-cat-trace.md:28`); `ts+0x142` the VSWR scan's keyed flag (`protect-trace.md:6`). So: **CW holds the strobe low the whole key-up; every other mode (and a VSWR scan in CW) pulses it low, wait, high**. Key source doesn't enter.
- Unkey: source state 2 (`0x08047684`) runs the latch for code 6 then code 4 (`0x0805cd1e`-`0x0805cd26`): two pulses, strobe high after each.
- Reconciled: sitting 1 (FM, CAT) pulsed: agrees with the code. 8 Dec (the basis of `expander.h:91`-`:92`, `txswitch.h:45`-`:46`, `txswitch.c:161`, the brief's `:163`; `tx-cal-2.md:5`) held it low: the code does that only in CW; that reading's mode isn't in its files (they don't read `ts+0xb3`), so whether it was CW is not known (inference: it was, or the hold has a path not read).
- Ours (`txswitch.c:161`): low for the whole key-up in every mode; unkey writes 6, 4, then the strobe high (`:259`-`:261`): no latch between 6 and 4. Not changed: needs the mode at the key path (a fork change) and a pulsed unkey.

## 2. Exp 1 bits 8-10: by the PTT source byte `ts+0x1c`
- At every key-up, after the band switch (or straight there when `0x24033d80` is 1), `0x0806d524(ts+0x1c)` (`0x08047616`-`0x0804761a`): 0 → `0x0805eec8(3, 1)`, 1 → 7, 2 → **no write** (`0x0806d524`-`0x0806d53a`). V3.7.7 `0x0806e5f4` the same (`0x0806e5f4`-`0x0806e60a`). Unkey doesn't write them (`tx-static.md:26`).
- Writers of `ts+0x1c` (V3.7.2): 1 by the mic press `0x08095294` (and `0x0804ce20`, `0x08094ac4`, `0x08094bd0`); 2 at `0x08094ecc` just before CAT TX on `0x08094308`, also `0x0803a292`, `0x08057c2a`, VOX `0x0806bf82`; 0 at `0x0809494a` just before CAT TX on. Which CAT port each serves: not read.
- Measured: sitting 1's stock CAT key-ups read `ts+0x1c` = 2 (word `0x2405d3bc` = `0x00491e02` in every block of L05, L06, L08), exp 1 bits 8-10 stayed 0: agrees with the code. 8 Dec mic: 1 (`0x00491e01`), bits 8-10 = 7: agrees.
- Ours (`txswitch.c:171`-`:172`, `txsw_source`): `source & 3` 0 (CAT, link, tune, and a paddle without dah) writes 1. Not changed: the stock's 2 comes from the CAT path, but ours' source can't tell CAT from tune or the paddle, and the stock's tune and paddle values are not read.

## 3. Exp 0 bit 3: not settled
- The TX/RX switch `0x080473e8` makes no call of `0x0806d21c` (its 15 call sites, none in `0x080473e8`-`0x080477ff`). Sitting 1 (FM CAT) read it low keyed, 8 Dec (mic) high keyed. Which routine clears it on the FM key-up: not read (the 2-callers `0x0802fd6c`, `0x08051b52`, `0x080526bc`, `0x08052716`, `0x08056320`, `0x0806d280`, `0x0806d332`, `0x0806d3c8` not traced). Ours unchanged.

## 4. Exp 2 bit 3 in receive after an unkey: not a key-up op
- The stock's unkey clears bits 3 and 4 (`0x0806d174`) as ours does (`txsw_unkey`); the 1 back in receive comes from the frequency set's `0x0806cfc4` (inference, exp-decode § 3), outside the key-up and unkey ops. Ours unchanged.

## Checks
No code changed: no build, no host test run. Nothing under `vendor/` or `swd/` committed.

## Keyed read to confirm (coordinator's next key-up, stock)
One HF key-up in CW and one in USB, each by mic and by CAT, reading `0x2405d3a0+0xb3`, `+0x142`, `+0x1c` and the exp caches: CW keyed exp 5 bit 14 = 0, USB keyed = 1; CAT `+0x1c` = 2 with exp 1 bits 8-10 unwritten; exp 0 bit 3 per mode.

## Next
1. Key path: pass the mode (CW or not) in the source byte from the fork's key-up glue; HF key-up: code, strobe low, then (not CW) wait and strobe high; unkey: code 6 low/high, code 4 low/high. Needs an op or glue wait for `0x080203b4(10)` (read its unit first). Fix `expander.h:91`-`:92`, `txswitch.h:45`-`:46`, `txswitch.c:161`.
2. Exp 1: a CAT source code (the stock's 2: no write) separate from tune and paddle; read the stock's `ts+0x1c` on TUNE and the paddle first.
3. Exp 0 bit 3: trace the 2-callers above for the FM key-up.

## keyup-exp-2 (10 Dec 2026)
Brief `docs/briefs/keyup-exp-2.md`. Main `57f38a8e` (txswitch, tests), `bd21c052` (tx-cal-2 note), `c860b32b` (panelsim stub); fork `d937719f`. No device, no key-up.
- **Read 1, the wait**: `0x080203b4` is the HAL's delay: it reads the tick word `0x24001e64` (`0x080203a8`), adds the byte at `0x24000000` and waits till that many ticks pass. That byte starts as 1 (the data copy's source `0x08131638`, from the reset handler's literals `0x08030424`-`0x08030428`), and `0x08020324` sets SysTick from 1000 / it: a 1 ms tick. So the latch's `0x080203b4(10)` waits 10-11 ms; ours waits 11 ms (`txswitch.c:61` `strobe_wait_ms`).
- **Reads 2-3, `ts+0x1c` on TUNE and on the paddle: not settled.** The writers (§ 2) sit in routines not traced back to a TUNE or a paddle caller within the budget. So tune, the link and the paddle keep ours' source 0 (exp 1 bits 8-10 = 1); a key-up with the PTT/dah line held keeps 1 (7).
- **Strobe** (`txswitch.c:159`-`:165`): code, strobe low, then the wait (`TXSW_OP_WAIT`) and the strobe high, except on HF with `TXSW_SRC_CW` (held low, as `0x0805cc2e`); VHF/UHF code 7 always pulses. Unkey (`:261`-`:268`): code 6, low, wait, high, then code 4 the same. `TXSW_MAX_OPS` 16 (`txswitch.h:16`: the unkey is 14). Fork: `pmr171_txswitch_glue.c:88` CW is `ts.dmod_mode == DEMOD_CW` outside the SWR sweep's scan (`Pmr171SwrSweep_Scan`, ours' VSWR scan flag); `:169` the wait on the cycle counter (`Pmr171Expander_WaitMs`, any context). Comments fixed: `txswitch.h:45`-`:49`, `expander.h:91`-`:93`, `tx-cal-2.md:5`.
- **PTT source**: `txsw_source_ex` (`txswitch.c:286`) gives `TXSW_SRC_CAT` (2: no exp 1 write, the row's `exp1_src[2]`) for CAT's PTT, over the dah line. Fork: `RadioManagement_Request_TxOnCat` (`radio_management.c:2060`) from the FT-817 CAT (`cat_driver.c:50`) and the PMR-171 CAT (`pmr171_cat_glue.c:277`); passed to `Pmr171TxSwitch_KeyOps` (`:1588`).
- Not changed: the stock's latch also raises exp 6 bit 12 before and after (`0x0805cc0c`, `0x0805cc5c`); ours doesn't write it (brief item 3). The stock's VOX writes 2 (`0x0806bf82`); ours' VOX is still source 0 (not in the brief). Which CAT port the stock's 0 write (`0x0809494a`) serves: not read; both of ours' CAT paths give 2.
- **Tests**: `test_txswitch_fill.c:55` CW, USB, FM x mic, CAT, tune, paddle: the key-up's ops in order with the wait, and the unkey's; VHF/UHF in CW pulsed. Changed expectations, each for `0x0805cc52` (key-up pulse) or `0x0805cd1e`-`0x0805cd26` (unkey pulses): `test_txswitch.c` (HF order tests given `TXSW_SRC_CW` to keep their order, the rest +2 ops, unkey 9 to 14), `test_txswitch_fill.c` (the same), `test_keyup_ops` re-recorded (a script checked every list is the old one with the pulse after op 1; hash `0x968fdac1`). All three pass; 12 mutants (each new line out, the CW test widened or narrowed, the CAT and CW bits dropped, the wait 0) all caught.
- **Checks** (main `c860b32b`, fork `d937719f`): `tools/build-uhsdr.sh firmware-pmr171` rc 0, 36 warnings, flash guard 59/0 failed, layout, EEPROM, NOR and pins ok, bank 1 72352 B free; `firmware-pmr171-rx` rc 0, 36 warnings, the same checks ok, bank 1 146868 B free. Host: test_txswitch, test_txswitch_fill, test_keyup_ops pass; test_txsweep and test_txc_glue (they use txswitch) pass. Full `make check test` and panelsim: the coordinator's.
- **Keyed read to confirm on ours**: an HF key-up in USB by CAT: exp 5 bit 14 high keyed, exp 1 bits 8-10 as in receive; in CW by the mic: bit 14 low keyed, bits 8-10 = 7; at the unkey, exp 6 bits 0-3 end at 4 with bit 14 high.
