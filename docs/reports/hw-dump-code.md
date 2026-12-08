# hw-dump-code: report

Job hw-dump-code, 8 Dec 2026, branch `hw-dump`; code at 303adc45. Spec: `docs/hw-dump-design.md`, built with the design report's four recommendations.

- Files: `tools/hw-dump/hw_dump.py` 751 lines (cap 900), `tools/hw-dump/test_hw_dump.py` 366, `tools/swd/standin_openocd.py` +16 (RAM file map, `STANDIN_HANG`, `STANDIN_BANNER`; nothing else changed), `CONTRIBUTING-HARDWARE.md` 60, `.github/ISSUE_TEMPLATE/hardware-dump.md` 19 (this branch only). Build table: stock A, sectors 1-9 SHA-256 `d8361fb18ad36a91434e46e113c8bdcadac1ffbefc4cbece6c8322d420811648`, from the local backup (hash only).
- Tests (section 5, all present): refusals x11, RDP 0x55, full run, privacy, clocks, known and unknown build, strings, probe pulled, hang, halted at start and at end, BSY/DBECCERR/SWAP_BANK, `--plan`, allowlist, shared constants. Every run checks the argv log against the allowlist and run.py's openocd arguments. The code came before the tests, so none failed first; instead 24 mutations of the code were run (`$CLAUDE_JOB_DIR/tmp/hwc-mut/mut.py`): 23 made their test fail; the one that passed kept a timeout (8 s), so it isn't a gap.
- Check on 303adc45: `tools/hw-dump/` 25 passed, `tools/swd/test_run.py` 225 passed (250 in 276 s).
- Stand-in run (made-up image): guards ok 3.21 V, rev 0x2003 (V), RDP level 0, flash 2048 KiB; registers 132888 bytes, flash 2097168, ram 1085444; exit 0; summary.md 90 lines, `complete: yes`, `strings: V3.7.6@0x040101`, `known_build: unknown`.
- Choices: the three clock-enable words (AHB2ENR, AHB4ENR, APB4ENR) are read in the guard session, since they decide which areas the later sessions read; the design put them in the registers group. Level 1 exits 2 with a guard-only summary; a halted core at the start exits 3 after the guards. `expanders` gives the 8 object words, since what marks an expander "started" is not known. A tester's script id is its commit when it sits in a git checkout, and always its file's SHA-256.
- Spec conflict: section 3's field list comes to 86 fields (unknown build) or 92 (known), over its own cap of 80 lines; the cap is set at 100 here (`SUMMARY_MAX`). Needs a decision: a higher cap, or fewer fields.
- Not known: whether F_SIZE and DHCSR read on an RDP level 1 chip; what openocd prints when `dump_image` hits a double ECC error (here the flash group fails, exit 1, and `ecc_flags` holds only the read before); run time on the radio; macOS and Windows (not tried); the P6 pin 1/2 order (the guide gives a multimeter check to a 3.3 V point, or a photo first); what clone ST-Links report as target voltage.
- Next: an Opus xhigh review of this branch, then one read-only device run on our unit (runner at Sonnet): time it, and check rev 0x2003, RDP level 0 and `known_build` stock A against our records.

## Fix

hw-dump-fix, 8 Dec 2026, on the review's nine findings. Commits: 3700625d (finding 5 test), 7d0ca45c (docs), 5ad6b096 (script and tests). Each fix was taken back out of a scratch copy and its test failed then (14 of 14 cuts, listed by edit).
1. Printed paths: `say()` prints the home folder as `~`; `first_error` scrubs before cutting to 120 characters (the cut had split the path). Template and guide item 5: what to paste, and to edit an `--out` path outside home. Test `test_paths_printed_with_tilde` (cuts: `say` prints raw; scrub after the cut).
2. `unit_tag` with a damaged key reads `not made: the unit key in ~/openpmr-hw-dump isn't 32 bytes`; `write()` opens with `O_BINARY` where it exists, writes `<name>.<random>.part`, fsyncs and renames. Tests `test_damaged_key_no_path`, `test_key_written_whole_and_binary` (cuts: path back in the field; no `O_BINARY`; part file renamed into place on error). Not run on Windows.
3. Guide, design and checklist: a clone dongle's 3.3V and 5V pins stay unconnected (power outputs); genuine V2 told apart by its plastic case and 20-pin ribbon connector; a voltage refusal on a clone means stop and post a photo. Test `test_clone_pins` (cuts: checklist text; guide text).
4. Design, `--plan`, checklist and guide name C_DEBUGEN, DEMCR = TRCENA, FPB and DWT zeroing, DBGMCU and trace funnel, cleared by a power cycle; the guards read DEMCR, summary field `demcr`. Checked against openocd 0.12.0's source: the installed build's commit 9ea7f3d64 is the 0.12.0 release commit, with the same three files; its `-dirty` local changes are not known. Test `test_connect_writes` (cuts: DEMCR read; plan text).
5. Test `test_gate_refuses_a_write`: a `mww` added to the registers group, exit 2, only the guard session in the argv log (cut: the check before sending).
6. RCC_RSR read in the guards and at the end of the RAM session; `reset_during` is yes on S_RESET_ST or a changed RSR; the design says what it misses. Test `test_reset_flags` (cut: the end read).
7. `run_group` cleans up on BaseException; every output goes through the new `write()`. Tests `test_interrupt_leaves_no_part_file`, `test_summary_whole_or_absent` (cuts: the old except; part file kept).
8. `script` is the file hash only. Test `test_script_field` (cut: a commit added back). 9. `eeprom_cache_tag`, an HMAC with the unit key; `test_privacy`'s old sha256 assertion is replaced by it (a spec change, not a weaker test).
Checks on 5ad6b096: hw-dump and swd/test_run 260 passed; stand-in run rc 0, printed paths as `~`, summary 97 lines (known build; cap 100), no scratch path in it.
For the re-check: the `float()` ValueError in the guards (finding 7's example) is unchanged; a known build's summary is now 3 lines under its cap; an `--out` outside home still prints in full.
Next: an Opus xhigh re-check of this branch, then one device run of the fixed script on our unit (owner's OK).

## Fix 2

hw-dump-fix-2, 8 Dec 2026, on hw-dump-recheck items 1-3. Tests 7ebf4c90 (each failed on 84d5c3fa: Ctrl-C stopped pytest itself, the rest 11 of 12 failed; `C:/Users/Name/x` already passed).
1. 8b081ef9: `main` wraps `run_main`. Ctrl-C prints "stopped: nothing more was read." and exits 130; any other Exception prints `error: <Type>: <first line>` with the home folder as `~` and other paths cut to their base names, exits 1. Both write `INCOMPLETE.txt` once the private folder exists and print the turn-off line once openocd was started. The voltage must be `[0-9]+.[0-9]+` or it's refused (exit 2). Tests `test_ctrl_c_plain`, `test_unexpected_error_plain`, `test_malformed_voltage`; `test_interrupt_leaves_no_part_file` now expects exit 130, not a raised KeyboardInterrupt (the spec change).
2. be81b695: `scrub` matches the home folder with either slash, doubled or not, in any case. Test `test_scrub_windows_forms`. Not run on Windows.
3. a046f5d2: `FLASH_SIZES = {2048: 16 sectors}`; the guard refuses other sizes as before, and the flash read and the allowlist take their size from it. Test `test_flash_read_size_from_guards` (a test-only 1024 entry). No other size added: none is checked in RM0433 here.
Not changed (not named): an expected RunError or OSError after the folder is made leaves no INCOMPLETE.txt (the summary's `complete` field covers group failures); the scrub still has no name boundary, so a home of `/home/al` also scrubs `/home/alice` to `~ice`.
Checks on a046f5d2: hw-dump and swd/test_run 273 passed, 0 failed (338 s). Stand-in run of the script: rc 0, 7 lines, paths as `~`, summary 91 lines (unknown build), no INCOMPLETE.txt; `Target voltage: 3.2.1` gives rc 2 and one plain line. Next: the owner's OK for the device run on our unit.

## Device runs (coordinator, our PMR-171 on test.8, read only)
- 8 Dec 2026 11:09 UTC on d33983f4: rc 0 in 34 s; summary 90 lines, no path or user name; sectors 0 and 15 match the stock backup, 14 the runner's saved copy; diag after: no problems.
- 8 Dec 2026 on c4a69adb (code a046f5d2): rc 0 in 33.1 s; printed paths as `~`; summary 91 lines, complete, not halted, no reset, flash 2048 KiB. Both runs' binaries deleted at once (calibration, RAM with GPS lines).
