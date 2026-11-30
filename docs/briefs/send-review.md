# send-review: can FT8 and FT4 sending key TX wrongly, run on, or starve the protections

Agent: pmr171-dev, Opus xhigh (a review of a path that keys TX with no hand on the radio, before an image with it is flashed). Call budget 32, hard: about 24 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 11:31 UTC by the coordinator. Read only, both repositories.

## Why

`ft8-tx` (`docs/reports/ft8-tx.md`) lets a phone or laptop make the radio call CQ, answer and send on FT8 and FT4, and `decoders-glue` (`docs/reports/decoders-glue.md`) adds NavTex, DSC and Hell receive in the same main loop. The radio must never key past the rules in `docs/reports/tx-policy.md`, must stop sending when told or when nobody is there, and the SWR trip, TOT and PTT handler must still run every 10 ms.

## Read

- Both reports, and what the merges brought in: here `git diff bb520d6^1 bb520d6` (ft8-tx) and `git diff 18917ef^1 18917ef` (decoders-glue); in `uhsdr/` the same for `df5d8e93` and `489cf871`.
- Whatever code those reach: `firmware/ft8/fx_run.[ch]`, `firmware/decrx/`, `firmware/oproto/`, the fork's FT8 and decoder glue, the TX entry and `pmr171_txpolicy_glue.c`, UHSDR's audio TX path the send uses. Open by function.
- The ELFs from the coordinator's merge check in `build/uhsdr/` (`fw-i40h7-pmr171.elf`, `fw-i40h7-pmr171-rx.elf`), with `arm-none-eabi-nm` and `objdump`, to confirm what's linked. No builds of your own.

## Questions, each answered yes or no with the evidence

1. **The TX check:** does every key-up the send path asks for go through the same entry and checks as CAT TX (hardware bound, TX lock, region, the TX range)? Can it key in any mode but USB with USB audio, or on a frequency the check refuses?
2. **Stopping:** does sending stop on Stop, on the watchdog (1-30 min after the operator's last command), on a link drop, on a protection trip, at the TOT, and on a refused key-up, with no retry loop? Can the auto-sequence run on by itself (answer forever, re-call CQ without a command)?
3. **Control:** do FT8_STATION and FT8_SEND need control and the accept prompt? With no callsign, does nothing send?
4. **Timing and load:** can tone generation, the FT8 slices or the decoders' drain (up to 1024 samples a pass) delay the 10 ms SWR trip, TOT or PTT handler? Is anything fed or computed during TX that shouldn't be? Name the longest pass you can find.
5. **Audio:** can the send path put out audio at the wrong level or past the slot (late start limits 1500 ms FT8, 750 ms FT4)? Does TX audio stop before the key-up is released?
6. **Receive-only image:** with `-DPMR171_RX_ONLY`, are there no send symbols (`fx_tx_`) and is every send refused with code 14?
7. **Memory:** do the decoders' ring (about 32 KiB) and the FT8 arena (0x30008000-0x30047FFF) overlap anything, DMA buffers included?

## Report

`docs/reports/send-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, and its evidence (file and line, or an address in the ELF). End with a one-line verdict.

## Leave alone

No code changes, no device calls, no builds. `send-web` works in `web/` meanwhile.

## Done when

The report is pushed on branch `send-review` (worktree `~/Work/pmr171-wt/send-review` from local `master` `31afca7` or later; the fork, read only, at its `uhsdr/`). Hand back at most 8 lines.
