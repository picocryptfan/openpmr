# bus-fixes report

Job: `docs/briefs/bus-fixes.md`, 29 Nov 2026. Here branch `bus-fixes` from `36afd45`; fork branch `bus-fixes` from `origin/pmr171` `babf2b2f`. No device, no openocd, no flashing.

Brief and code differ (item 2): on the base, with the Si5351 found, nothing switched TX/RX from the main loop. `USE_HIGH_PRIO_PTT` compiles out the main loop's `RadioManagement_HandlePttOnOff` calls, and its only other caller (PendSV, `UiDriver_TaskHandler_HighPrioTasks`) is gated by `RadioManagement_SwitchTxRx_Possible`, false under `PMR171_BOARD` because `Si5351a_ReadyForIrqCall` returns false. PTT, CAT TX and CW never keyed (tune did: `RadioManagement_Tune` runs from the main loop), and tx-protect's unkey never got past `SwitchTxRx_Possible`. I followed the brief's intent (switching from the main loop) in its own fork commit, `03e6fb68`, so it can be dropped alone. The review should look at it: it makes PTT, CAT and CW keying reachable in this image for the first time.

## Items

1. EEPROM check 2 (`tools/check-pmr171-eeprom.sh`), here `6a92508`. Writer names now come from `nm --defined-only` (everything after the first `.` cut: `.constprop`, `.isra`, `.part`, `.lto_priv`) and from every `DW_AT_name`/`DW_AT_linkage_name` in `objdump --dwarf=info`, plus the old whole-string search. Negative case: `tools/eeprom-negtest/tail_writer.c` (`SerialEEPROM_Detect` called by `X_SerialEEPROM_Detect`), linked as a small ARM ELF by `tools/build-uhsdr.sh firmware-pmr171` (`eepromtail`), which first checks that the ELF holds the name only as a tail. Before: the old check reports no writer in it. After: `EEPROM writers in the image: SerialEEPROM_Detect`. Passes the new `fw-i40h7-pmr171.elf`, fails `fw-i40h7.elf`; about 1 s per ELF.
2. No TX/RX switching from an interrupt. Fork `a4462431`: under `PMR171_BOARD`, `RadioManagement_SwitchTxRx_Possible` returns false when `__get_IPSR() != 0`, whatever oscillator was found. In thread mode it keeps the switching-enabled, codec bus free and not-already-switching tests and drops the oscillator test, since the main loop is the bus's only user. Fork `03e6fb68`: under `PMR171_BOARD` the PendSV call is compiled out, and the two upstream main-loop `HandlePttOnOff` calls (as often as possible, and in the 10 ms block) come back. What it gates: PendSV's `HandlePttOnOff` (normal PTT; CAT PTT and CW/RTTY/PSK through `RadioManagement_Request_TxOn/Off`, i.e. `ts.ptt_req`/`tx_stop_req`), and tx-protect's `Pmr171TxProtect_Unkey` (main loop, retried each tick). It has no other caller. Tune is not gated by it. Rule line added to `pmr171_expander_glue.h`: interrupt code reaches the bus only through the codec write's claim.
3. `Codec_RestartI2S`, fork `9b7b47a6`: under `PMR171_BOARD` a write dropped as BUSY makes the restart owed (the whole restart if the write of 0 was dropped, otherwise only the write of 1). `Codec_RestartI2S_Retry`, called from the main loop's 10 ms block, tries again, at most 100 times (1 s). A NACK is not retried (as before, counted). Here `ebaaf9b`: a panelsim stub for it (its main build failed to link without one: 2/5 scenes, then 5/5).
4. `Pmr171I2c_Delay`, fork `f52cf666`: the wait also ends after 4 n loop passes (n = the half bit in cycles, 2400 at 480 MHz). Each pass reads the counter, which takes at least one cycle, so a running counter always ends the wait first. A cap hit adds 1 to `pmr171_i2c_stalls`, declared next to `pmr171_codec`'s counts in the glue header and shown after the NAK count on the codec info line when it isn't 0.
5. The six `Pmr171I2c_*` pin functions are `static` (still `noinline`), fork `f52cf666`. The build links, so nothing outside the glue called them, and the pin check still finds them (it reads function symbols of any binding).

Items 2 to 5 have no host test (fork code). They are covered only by the builds and checks below, with no device run.

## Checks, here `ebaaf9b`, fork `03e6fb68`

- `make -C firmware check test`: all ok. hamlib 33/33 (7 answers differ from the radio, as before). pytest 18 passed. panelsim 5/5, 0 new warnings. `tools/pinmap/check.py` 84/85 pass, IDR 4/4.
- `both`: 5 and 38 warnings. `firmware-pmr171`: 37 warnings (37 at the base). One is in a changed file, `ui_driver.c:5929` `samples` set but not used, which is upstream code I didn't touch. Layout, EEPROM, pins (42) and SAI 15/15 pass; EEPROM negative tests pass on both the upstream ELF and the tail case. negtest: 5 pin problems. boot: rc 0, 4 warnings, pins 11 ok.

## Docs out of date

None found. `docs/reports/codec-review.md` describes the base, as it should.

## Next

The coordinator: decide on fork `03e6fb68` (main-loop PTT), then merge the fork first. The Opus xhigh review covers this diff with tx-protect's.
