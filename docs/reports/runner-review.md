# runner-review: master's SWD runner, with runner-fixes, for the flash and the restore

Brief: `docs/briefs/runner-review.md`. Read only: here `d74b1ec` (the runner as merged in `260d080`), fork `14f82dea` and `eab2844b`, the installed `openocd` 0.12.0-01004 (`strings`, its `stm32h7x.cfg`), and the four real write records of 30 Nov 2026 (`~/Work/pmr171-re/swd/runs/20261130T025216Z`, `025257Z`, `025408Z`, `033257Z`), grepped for openocd's write lines only. No code changes, device calls or probe sessions. `pytest -q tools/swd` on `d74b1ec`: 134 passed (3 min 52 s). Written 30 Nov 2026 08:50 UTC.

## 1. Sectors 0, 14, 15 or the EEPROM reachable? No. Lists unchanged or tighter? Tighter
- Note. `check_bound` (sectors 1-13, `run.py:335`) runs per part in `prepare` (`:787`), `write_cmds` (`:580`) and on each `flash write_image` with its file's size (`:631-634`); `restore-store` ends at sector 14's start (`:236`, `:781`). The receive-only ELF is one part, sectors 1-5. A write row's only register write is the IWDG refresh (`:67`, `:627`); nothing reaches the I2C chip.
- Note. `WRITE_OPS` is unchanged (not in the merge); the new read session must equal `WRITE_READS` exactly (`:249`, `:590-593`); the write session lost its two reads. Write rows are still checked by prefix only (`:624-628`, no `fullmatch` as for read rows), so `mdw`, `mdb`, `sleep` and `echo` stay allowed though unused. The commands are built inside and paths go through `tcl_path`; tighten when next touched.

## 2. Can the read session halt or write? No. Going on after it fails: right for restores, not for `flash-boot-test`
- Note. `init`, three `mdw`, `shutdown`. `init` runs `stm32h7x.cfg`'s examine-end handler (its lines 167-198: `DBGMCU_CR`, the watchdog freeze bits), debug-unit writes every session makes; no halt, no memory write. After a 60 s timeout kills openocd, the write session's `init` should recover or fail before `reset halt` (a guess, not tested).
- **Fix before release.** A failed read session goes on to the write (`:1804-1820`, `:1862-1866`). For a restore that is right. For `flash-boot-test` it writes our image over a link that just failed (the 02:26 UTC failures, `device-runs.md` § Known limits) with `IWDG1RSTF` unknown. Make `flash-boot-test` stop, exit 3 with nothing written, when the read session fails or `RCC_RSR` isn't read. Not blocking: plan steps 1-2 prove the link just before, and nothing in the plan can start the IWDG before step 3 (boot-review-2 § 4).

## 3. `IWDG1RSTF`: right register and bit, no halt, stops every write row? Yes
- Note. `RCC_RSR` `0x580244D0` is RCC `0x58024400` + `0xD0`; bit 26 is `RCC_RSR_IWDG1RSTF_Pos` (fork `stm32h743xx.h:15974`), read in the read session (no halt). All three rows go through `run_write` (`:1989-1990`), which exits 3 with "power the radio off and on, then run <row> again" before the write session (`:1866-1871`).
- Note. The stop needs the flag still set when read: the fork clears it nowhere (no `RMVF` or `CLEAR_RESET_FLAGS` outside the HAL at either commit); the stock bootloader and app are not checked. `iwdg-reset`'s `SFTRSTF` check would show a stock that clears it.

## 4. `dtcm-reset`'s words match both images? Yes
- Note. `0x2001FF00` holds `FAULT_MAGIC` `0x464C5431`, n, ~n (`pmr171_fault.c:15-16,51-53` at `eab2844b`; `:16-17,61-63` at `14f82dea`); the rx ELF holds `0x2001FF00` twice and the magic three times. `0x2001FF0C`: `eab2844b` never reads it; `14f82dea` only compares it with "WDG1" (`:96`), so `0x5AA5C33C` never stretches the IWDG.
- Note. The test words are a valid fault count of 1 (`count_get`, `:44-47` at `eab2844b`): an image booted before a power-off starts one fault nearer `PMR171_FAULTS_CLOSE` (3, `pmr171_fault.h:8`), which keeps the channel store closed (`pmr171_chan_glue.c:104`). The power-off after a reset session covers it.

## 5. The right restore after a failure, stores first? Yes. "Nothing written" after an erase began? Never
- Note. `next_after_failure` (`:1846-1859`): no "wrote" line, all the row's sectors; n lines, parts 1 to n+1; `restore-store` first if any sector is 10 or above. `restore-app` (two parts, 1-9) and `restore-store` (one, 10-13) name their own restore in every order; the rx image (one part) names `restore-app`. "Nothing written" appears only in the `IWDG1RSTF` stop, before any write session; a timeout keeps its partial output (`:445-451`).
- **Fix before release.** The readback-differs line (`:1888`) names `restore-app` for `flash-boot-test` whatever its sectors; a normal image reaching sector 10 needs `restore-store` first. Not the rx image (sectors 1-5), and plan step 6 runs both anyway.
- Note. The real `restore-app` printed "wrote 0 bytes from file .../write-1.bin" for sectors 8-9 (blank in the backup), then "verified 262144 bytes" (record `025216Z`, lines 51-53; again at `025408Z`). The count still takes it; `verify_image` and the read-back carry the proof.

## 6. Every stand-in line from the real openocd? No: one real line missing, none made up that a pass rests on
- **Fix before release.** The real openocd prints "auto erase enabled" before every "wrote" line (all four records; the string is in `/usr/bin/openocd`), and `runner-fixes` took it out of the stand-in as never printed (`runner-fixes.md:10`). The runner ignores the line, so no verdict changes, but the stand-in should print it, and "nothing before its erase" (`device-runs.md:72`) is not shown: the records can't tell whether it comes before the erase or with the result.
- Note. The other lines match strings in the binary ("wrote/verified/dumped %", "checksum mismatch - attempting binary compare", "open failed", "init mode failed (unable to connect to the target)", "breakpoint set at", "shutdown command invoked", "halted due to"); the stand-in drops the timing tails, which the regex allows. "Error: stand-in failure", "Error: jimsh" and "Error: stand-in: sectors" are injected faults the runner reads only by their "Error" prefix (`first_error`, `:493-497`).

## 7. The 7 steps with master's runner in a safe order? Yes. Can the plan switch? Yes
- Each write step gains the read session and the `IWDG1RSTF` stop; a failure now names `restore-store` then `restore-app`, step 6's order. The fallback to `2888676` (§ Plan) is moot: master's reads can't stop a restore.
- Note. Step 6 assumes the rx image doesn't write sectors 10-13 between `restore-store`'s `reset run` and `restore-app`'s halt (not checked here); step 7's `verify-store` would catch it.

Docs out of date: `device-runs.md` § Plan (the `f7f1308` runner, the `2888676` fallback) and `:72` ("nothing before its erase"); `runner-fixes.md:9-10` (openocd "never prints auto erase enabled").

Verdict: master's runner is safe for the receive-only flash and its restore, and the plan can switch to it; before release, stop `flash-boot-test` on a failed read session, name the readback restore by sectors, and give the stand-in "auto erase enabled".
