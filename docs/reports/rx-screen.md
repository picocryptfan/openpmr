# rx-screen: the black screen and the power-off

Brief: `docs/briefs/rx-screen.md`. Fork `rx-screen` `2202f8a4` (from `a35008c6`); here `rx-screen` `4f62887` (docs), `1d50f5e` (tools). No device calls. Budget ran out before the full checks: see Checks and Next.

## A. Black screen: ours against the stock (code read, no evidence picks one)
- Reset: same pulse on exp 0 bit 5 (high, 1 ms, low, 10 ms, high, 300 ms), before the first panel command (`Board_InitMinimal`: expander start, then `Pmr171Expander_PanelReset`, then `UiLcdHy28_Init`). But the writes are dropped silently when expander 0 did not take its start-up (`EXP_NOT_STARTED`), and exp 0's start-up output is 0, so a failed start leaves the panel in reset or floating. Unchecked so far: the diag had no expander word.
- Init: ours adds a software reset (0x01, 150 ms) before the stock's 0x11; the rest is the stock table (panelsim parses it from the doc). Harmless by the datasheet; not changed.
- SPI: mode 0, soft select, 8-bit, as the stock. Rate: PLL3 P (16 MHz HSE / 16 x 192 / 2 = 96 MHz) / 8 = 12 MHz, the stock 16 MHz. Each byte is one `HAL_SPI_TransmitReceive` with a 100 ms timeout whose status was ignored.
- Selects: the stock raises PB13, PG3, PD6 before each transfer; ours sets them high once (the BK4819 glue raises PB13 after its own frames). Only MISO could clash; writes are unaffected.
- Window and RAM write: 0x2A, 0x2B, 0x2C as the stock (columns as the X range with MADCTL 0x60).
- Fixed: none (nothing in the code is proven wrong). Added to `pmr171_diag`, at its end (words 8-13): expander failed and started masks with exp 0's output; the three reset writes' status, a done flag and the I2C stall count; the last panel command and the command count; bytes sent; SPI2 transfers not `HAL_OK` with the last status and `ErrorCode`; SPI2 CFG1/CFG2 (prescaler, size, mode, master, soft select) and the SPI123 kernel clock after the start-up. Decoder in `tools/swd/run.py` (`screen_lines`), `DIAG_WORDS` 14.
- Tests: `test_diag_decodes_two_reads` (extended), `test_diag_panel_reset_failed` (new).

## What the next run's `diag` settles
- `started` without bit 0, or reset writes not 0: the expander path; the panel never left reset.
- Commands about 20 at start and rising with bytes, no SPI2 failures, mode 0: the bus side is right, so look at the panel's power or reset line by scope.
- SPI2 failures rising, or bytes stuck: the transfer path (kernel clock, pins PI1-3).

## B. Power-off
- The docs: the stock switches exp 2 bits 5 and 6 beside PC13 (power-on: PC13 high, bit 5 low, bit 6 high). The routine named for it (`0x0806cd24`) did not disassemble as a power routine here (the address looks off); the order, PC13's mode and any wait for the release are not settled.
- Done (guess, medium): `Board_Powerdown` drives PC13 low, then `Pmr171Expander_PowerOff` sets exp 2 bit 5 high and bit 6 low (the power-on step undone). Neither bit is TX-side. No host test: it is two calls in glue code.
- Docs: finding B reworded (the off state is the MCU without power; the probe does not power it), and a line in `docs/hardware-reference.md` § Power.

## C, D, E
- `landed` takes openocd's count when it equals the size or the size rounded up to 32 bytes, nothing else: `test_landed_takes_the_count_rounded_to_32_bytes` (694892 and 694912 land; 694913, 694880, 694944, 0 do not), `test_landed_exact_multiple_of_32_takes_only_itself`.
- `docs/device-runs.md` rx-power plan: step 1 starts on the stock, on and awake, with a Power off and on so the stock saves its settings, then `save-store` and `verify-store` again when only sector 14 differs; step 3 reads `diag` at about 5 s; step 8 says off means SWD gets no answer. Finding E gained the save line.

## Checks (tools at `1d50f5e`, fork `2202f8a4`)
- `tools/swd` pytest: the full run on the tests before the symbol-size fix: 157 passed, 7 failed (the test ELF's symbol was 32 bytes, the runner now wants 56); after the fix the diag and landed tests: 20 passed, 1 skipped. The full suite was not rerun on `1d50f5e`.
- `tools/panelsim/check.py`: host build 0 warnings, main build 0 new fork warnings, 2/5 scenes pass. Not checked whether the base also gives 2/5.
- `firmware-pmr171-rx`: rc 2, 1 error: `firmware/ft8/fx_engine.c`: `ft8/constants.h` not found (a file missing in this worktree, not from this change); 26 warnings before it stopped; flash guard 59 checks, 0 failed.
- Not run: `firmware-pmr171`, `make -C firmware check test`, `make -C firmware hamlib`, `pytest` in `pmr171/`.

## Warnings
- If exp 2 bits 5 and 6 are not the power latch, the power-off change does nothing; if their off levels differ from the reverse of power-on, the rail may still stay on.
- New pins: none. Exp 2 bits 5, 6 are expander outputs already written at start-up.

## Next
1. Copy the gitignored FT8 headers (`ft8/constants.h` and its folder) into this worktree, then the full `tools/swd` pytest, panelsim against its base, both builds, `make -C firmware check test`, hamlib, `pmr171/` pytest.
2. A disassembly of the stock's shutdown routine at the right address: the order, PC13's mode, any release wait.
3. Review, then the rx-power plan again with the owner.
