# legacy-temp: the meters own the PA temperature read; UHSDR's LO temperature probe off the Bluetooth lines

Agent: pmr171-dev, Opus high (the PA temperature feeds the TX protection). Call budget 55, hard: 8 for reading, 35 for steps 1-4 and their tests, 12 for the build and the report. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Past about 150k tokens of context with work left: commit, push, write what's left at the end of the report and stop. An xhigh review follows.

Why: the owner wants every old UHSDR piece purged or rewritten, and Bluetooth to phones is the owner's first link priority. UHSDR's LO temperature probe (MCP9801, not fitted) runs `MX_I2C1_Init` on PB6/PB7, which on the PMR-171 are USART1, the Bluetooth module's lines.

Worktree `/home/user/Work/pmr171-wt/legacy-temp`, branch `legacy-temp` in both repositories (main 6077e3ab, fork 108d2787: `menu-out`'s heads, UHSDR's menu already out). Read `docs/legacy-purge-next.md` §1 (the PA temperature, the four steps, the job line), then the files it names by grep and ranges, and `pmr171_bt_glue.c` around its USART1 set-up.

Do steps 1-4 of §1 exactly as written there, one test each, each shown failing before (say the edit). Also: say from the code whether `MX_I2C1_Init` or the probe ran before or after the BT glue's USART1 set-up on today's image (so whether Bluetooth was hit), and make sure nothing touches PB6/PB7 but the BT glue on the PMR-171 after your change, with a check that fails if `hi2c1` is linked into the PMR-171 image. The menu's TCXO items are already gone with the menu: confirm.

TX refused while the PA is hot or its temperature unknown, and the fan rule, exactly as today. TX Lock's default and the TX range's default stay as they are; every protection holds.

Other jobs run beside you: `menu-out` (its review), `js8-hb`, `store-v2`. Stay out of their files. No device, no `openocd`, no USB serial port, no key-up. Leave `STATUS.md`, `README.md`, `CHANGELOG.md` alone. Scratch under `$CLAUDE_JOB_DIR/tmp/lt-*`. Every run through `tools/capped.sh`.

Checks, yours: `tools/build-uhsdr.sh firmware-pmr171` (rc 0, warnings at most 36 from the build log's own count, layout ok, legacy guard ok, bank 1 free stated; ELF to `/home/user/Work/pmr171-open-source/build/flash/legacy-temp-<fork hash>.elf`, checked to exist), the meters, txprotect and lights tests, the legacy check and its negative test. The whole panelsim and `make check test` are run by the coordinator. Commit and push after each step, in both repositories where both change. Report `docs/reports/legacy-temp.md`, at most 20 lines, with the radio steps (no TX: start-up rows, the PA temperature in the app as it warms, the fan, Bluetooth pairing and CAT from a phone). Hand back at most 4 lines. Written 8 Dec 2026 by the coordinator.
