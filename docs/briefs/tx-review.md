# tx-review: tx-protect's and bus-fixes' changes reviewed before any image with them is flashed

Agent: pmr171-dev, Opus xhigh. Call budget 34, hard: about 24 for reading and tracing the paths, the last 10 for the report, the commit and the process check. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 20:33 UTC by the coordinator. Owner's decisions: `STATUS.md` § Decisions in force. `docs/reports/tx-protect.md` § Findings for the review, `docs/reports/bus-fixes.md`.

## Why

tx-protect put the SWR trip, the PA temperature and battery limits and the TX timer into every key path, and bus-fixes closed codec-review's five findings on the soft I2C bus that carries the calibration EEPROM. TX lock is off by default on our firmware, so these limits are what keeps a key-up from harming the PA. Each needs a review that isn't the author's before an image holding it is flashed, and each TX key-up on the device needs the owner there.

## Read only

- `docs/reports/tx-protect.md`, `docs/reports/bus-fixes.md`, `docs/reports/codec-review.md` (all short), `docs/reports/protect-trace.md` and `docs/reports/protect-trace-3.md` if merged (what the stock does), `docs/stock-firmware.md` § 3 (the VSWR-THRESHOLD, TOT-TIMER and TX protection rows).
- Here: `firmware/txprotect/` and `firmware/test/test_txprotect.c`; bus-fixes' changes: `git diff f5317e4^1 f5317e4` (`tools/check-pmr171-eeprom.sh`, `tools/build-uhsdr.sh`'s new tail test, `tools/eeprom-negtest/tail_writer.c`).
- Fork, branch `pmr171`: `git -C uhsdr diff 93dcae97..babf2b2f` (tx-protect's whole change), then `git -C uhsdr diff babf2b2f..4c331176` (bus-fixes' whole change), then by function: `drivers/pmr171/pmr171_txprotect_glue.[ch]`, `radio_management.c` (`RadioManagement_SwitchTxRx`, `RadioManagement_SwitchTxRx_Possible`, `RadioManagement_Tune`), `ui_driver.c` (the tick and the status text), `pmr171_meters_glue.c` (the SWR result hand-off), `ui_configuration.[ch]` (ids 426 and 437), every caller of `RadioManagement_SwitchTxRx`.

## What to review

Worktree `~/Work/pmr171-wt/tx-review`, branch `tx-review` here, the fork at its `uhsdr/` on branch `tx-review` from `origin/pmr171` (the coordinator makes both and sets the commit identity). No code changes: findings only.

1. Bypass: can any key source (PTT, the dah line, CAT 0x08 and the others, tune, the CW keyer, VOX later, a CAT TX in an interrupt) reach TX without the protection check, or key again after a trip or the timer while PTT is still held? Is the check after the hardware bound and before TX lock and region lock on every path? bus-fixes' fork commit `03e6fb68` handles PTT, CAT and CW key requests from the main loop instead of PendSV: before it, nothing but tune keyed this image (the dummy-oscillator gate), so it is the first image where these paths reach TX. Say what a key-up drives in this image (the Si5351, expander bits, the codec, any PA line), and whether `03e6fb68` should stay, change or go.
2. Fail-safe: does every unknown or out-of-range input (model unset, no table row, battery 0 before the first read, a temperature outside -40 to 125, a TX frequency of 0, a setting out of range, NaN SWR) refuse key-up, and does nothing default to "allowed"? Can a wrapped counter, a tick that stops, or a meter that stops sending SWR results leave a fault unseen while keyed (the stock's own gap: say whether ours closes it)?
3. The trip: bias 0, enables off, expander 2 bits 3 and 4, then unkey. From which context does each write run (main loop or interrupt), and does any reach the soft I2C bus from an interrupt? If the unkey can't happen (`SwitchTxRx_Possible` false), what stays on and for how long? The report's gap (DAC channel 1, PB1 and PA9 not driven by this image): confirm nothing in this image can drive the PA without them, and name what the job that drives TX must add.
4. The SWR trip's time: protect-trace-3 found the stock makes one SWR result per 6 ticks of 10 ms, so 25 in a row trips in about 1.5 s. How often does our meters glue pass a new result, so what is ours in ms? Much faster would cut the owner's ATU off while it tunes; much slower leaves the PA longer on a bad load. Name the fix if it differs by more than half.
5. The timer and the step-down: the 60.00 s limit, counting only keyed, restart at key-up; the power restored at unkey and never raised while hot.
6. Settings: id 426's default of 3 only on the PMR-171 build, id 437 and `EEPROM_FIRST_UNUSED` 438. Does an older store, or a store from the stock, load safely (no out-of-range value used as is)?
7. bus-fixes: the EEPROM check's hole closed (the negative test fails on a real write path named with a tail like `..._softi2c_write`), TX/RX switching kept out of interrupts on this board and what else that gate changed, the codec restart's retry cap, the delay loop's cap, the pin functions static. Anything that could reach the EEPROM at 7-bit 0x50-0x57.
8. The status text's 1 s `HAL_Delay` in the main loop: what stalls while it runs (CAT replies, audio, the protection tick itself), and can it run while keyed?
9. Anything else in either diff that could harm the PA, the board or the calibration.

## Leave alone

No device, no `openocd`, no flashing, no builds unless a finding needs one to confirm (then one, through `tools/build-uhsdr.sh`). No code commits. Commit nothing from `vendor/` or `swd/`, no stock disassembly, no values from this unit.

## Checks

- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- One docs commit of the report, plain one-line message, no trailers; `git push -u origin tx-review`.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.

## Done when

Report at `docs/reports/tx-review.md` (at most 50 lines): findings ranked most severe first, each with file and function, the failure it causes, how likely, and the fix; a verdict line for each of tx-protect and bus-fixes: safe to flash as merged, safe after named fixes, or not safe; what the TX-drive job must add; Next. Hand back at most 15 lines.

## After

The coordinator merges `tx-review` and puts any named fix first in the building lane, before an image with either change is flashed.
