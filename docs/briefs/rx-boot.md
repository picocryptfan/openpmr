# rx-boot: the full UHSDR image, receive only, ready for its first run on the radio

Agent: pmr171-dev, Opus high (code that runs on the radio and writes its flash). Call budget 45, hard: about 8 for reading, 22 for code and tests, 6 for builds, the last 9 for the device plan, docs and the report. Written 30 Nov 2026 05:30 UTC by the coordinator. Building lane, both repositories.

## Why

The boot test image ran on the radio (`docs/reports/first-boot-2.md` § After the merge: text on the screen, heartbeat at stage 6), and the restore works. The full image (`tools/build-uhsdr.sh firmware-pmr171`) has never run on the radio. The owner is at the radio and wants it working as a radio: screen, keys, the knob (now `encoder-2`'s decoder), receive and audio. The first run has to be receive only, and every stall has to say where it stopped.

## Read only

- `docs/reports/first-boot.md` and `first-boot-2.md` (the stage words, the fault record, the `heartbeat` row), `docs/reports/full-pins.md` (the pins cut from the full image), `docs/reports/bsp-flash.md` (the flash guard).
- `tools/build-uhsdr.sh` (the targets and their checks), `tools/check-pmr171-pins.py`, `tools/check-pmr171-layout.sh`, `tools/check-pmr171-eeprom.sh`, `build/merge-check.sh`.
- `docs/device-runs.md`: the `heartbeat`, `core-state`, `verify-app`, `verify-store`, `restore-app` and `flash-boot-test` rows. Search, don't read the whole file.
- The fork: the TX entry (`RadioManagement_SwitchTxRx`), `drivers/pmr171/pmr171_txpolicy_glue.c`, and every other path that can key: PTT input, CAT and link TX requests, the tune key, the VSWR scan, CW keying, the DMR gate.

## What to do

1. **A receive-only build:** `tools/build-uhsdr.sh firmware-pmr171-rx`, the full image with `-DPMR171_RX_ONLY`.
   - Every TX request is refused before it reaches `RadioManagement_SwitchTxRx`, with the reason "receive-only image".
   - No TX-side pin is set up or written. `check-pmr171-pins.py` passes on its ELF, as it does on the boot image.
   - The DAC is never started, the BK4819 TX writes stay refused, and the DMR gate refuses.
   - Its checks run in the target: the layout check, the EEPROM no-write check and the pin check. The flash guard refuses sectors 0, 14 and 15.
   - Add the target to `build/merge-check.sh`, with the pin check wanted to pass.
2. **Where it stops:** the boot test's words at `0x20000000` (magic, stage, loop counter, fault record), carried into the full image.
   - Stages at least: clocks; the bus and the expanders; the panel; the PLL and receive; audio; the main loop running.
   - The HardFault and other fault handlers fill the fault record.
   - `heartbeat` decodes the new stages. Its tests use the stand-in.
3. **Watchdog and boot:** say whether the stock bootloader or option bytes start a watchdog (the guards read `IWDG1_SW 1`), and make sure our image can't be reset by one in a loop. The image starts at `0x08020000`, where the stock bootloader jumps.
4. **Flash writes and the restore:**
   - List each sector the image can write at run time: the config store, the channel store and its first-boot copy from sector 14.
   - The restore puts back every one of them from the backup and checks it. That's `restore-app` plus a store restore for sectors 10-13 if the image writes them, never 14 or 15.
   - `flash-boot-test` takes the full ELF too (or a new `flash-image` row), with the same read-back.
   - Tests on the stand-in.
5. **The device plan** in `docs/device-runs.md`, for the coordinator to run with the owner:
   - The order: verify-app and verify-store, write, heartbeat, the owner's checks, restore, verify.
   - The owner's checks are short, one line each: the main screen draws; the knob tunes, clockwise up, one step a detent, no hop back; BAND, MODE and the digits; 7.1 MHz LSB on the antenna, audio from the speaker and the S-meter moving; FM broadcast or 145 MHz NFM if receive works there.
   - Never press PTT. The image refuses TX anyway.
6. **Report** `docs/reports/rx-boot.md`, at most 50 lines: what the flag cuts, each check and its result, the sectors written and restored, the stages, what's untested until the device run, and the commits.

## Leave alone

- No device calls: no `openocd`, no runner commands against the probe. The coordinator runs the plan with the owner's OK.
- No config ids.
- No change to the TX path of the normal `firmware-pmr171` image beyond what the flag needs.

## Checks

On the final commits:
- `make -C firmware check test`
- `~/Work/.venv/bin/python -m pytest -q tools/swd`
- `tools/build-uhsdr.sh firmware-pmr171-rx`, then `firmware-pmr171`, one at a time. Before each build, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. The warning counts stay as they are, or the report says why.

## Done when

Branch `rx-boot` is pushed in both repositories, with the checks passing: worktree `~/Work/pmr171-wt/rx-boot` from local `master` (`c0548bb` or later, with encoder-2), and the fork's at `~/Work/pmr171-wt/rx-boot/uhsdr` from local `pmr171` (`ff037c18`). Hand back at most 10 lines.

## After

The coordinator merges, runs the merge check, and has an Opus xhigh review read the flag's cuts and the flash writes. Then the owner's OK, and the device plan.
