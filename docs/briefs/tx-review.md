# tx-review: a safety review of the TX path before the first key-up

Agent: pmr171-dev, Opus xhigh, read only (no build, no radio). Call budget 30, hard: 22 for reading, 8 for the report. Written 7 Dec 2026 16:59 UTC by the coordinator.

The owner keys this radio up into a real antenna (no dummy load, HF through the ATU) for the first time on this firmware, with these changes. Review them as if you'd be the one holding the PTT. Worktree `/home/user/Work/pmr171-wt/tx-enable-2`, branch `tx-enable-2`; the changes are main `git diff 05c2f317 HEAD -- firmware` and fork `git -C uhsdr diff 04e75e15 HEAD` (`tx-enable` then `tx-enable-2`). Their reports, `docs/reports/tx-enable.md` and `docs/reports/tx-enable-2.md`, say what each meant to do: check the code, not the reports.

On the radio, after the flash (coordinator, 16:59 UTC): the import result 1 (imported), source 1 (EEPROM), no bad id; PA bias, CW bias, the power factor and the dBm constant all non-zero and plausible.

Look for, in order:
1. Any way to key up that skips `Pmr171TxPolicy_CheckTx` (PTT, CAT, the link, TUNE hold, the `.` hold, FT8 send, VOX, the keyer), or that keys up while the policy refuses, or leaves TX on after a refusal, an error or a mode change.
2. The calibration import: a wrong type from the table, a value taken from the wrong id or byte order, a range check that lets an unsafe PA bias or power factor through, or any path that writes the EEPROM or flash sectors 0, 14 or 15.
3. The protections (SWR trip, PA temperature, supply) and the TX lock setting: still on every key-up path, with TX lock still defaulting on.
4. The `.` hold's tune carrier and the FT8 send: power level, how long, and what stops them.
5. Anything else that could hurt the radio, the antenna, the ATU or the operator.

Each finding: file and line, what goes wrong, how sure (confirmed by reading, or likely), and the smallest fix. No style notes. Report `docs/reports/tx-review.md`, at most 30 lines, committed and pushed on `tx-enable-2`. Hand back at most 4 lines: the count by severity and whether a key-up is safe to try at low power.
