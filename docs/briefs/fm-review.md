# fm-review: can broadcast FM or the bigger config store key TX, reach the EEPROM, or lose settings

Agent: pmr171-dev, Opus xhigh (a review of an audio switch beside TX-side lines, and of the config store, before an image with them is flashed). Call budget 30, hard: about 22 for reading and small probes, the last 8 for the report. Written 30 Nov 2026 08:37 UTC by the coordinator. Read only, both repositories.

## Why

`broadcast-fm` (`docs/reports/broadcast-fm.md`) drives the FM chip on the soft I2C bus beside the Si5351, switches the FM audio with expander lines two of which are TX-side (exp 5 bits 9 and 13), and refuses TX while FM is open. `store-grow` (`docs/reports/store-grow.md`) doubles the config store to 1023 ids on the PMR-171 so FM can save its settings (ids 513-522). If either is wrong the radio could key with the FM source switched in, write the serial EEPROM, or lose its settings at a page transfer.

## Read

- Both reports, and the merges: here `git diff a5623ae^1 a5623ae` and `git diff 1cc923d^1 1cc923d`; in `uhsdr/` `git diff 28e28762^1 28e28762` and `git diff 14f82dea^1 14f82dea`.
- Whatever code those reach: `firmware/fmchip`, `firmware/expander` (the TX-side mask and `expander_fm_audio`), the fork's FM glue and its soft I2C calls, the TX entries (`RadioManagement_Request_TxOn`, `_Tune`, `_SwitchTxRx`), `misc/v_eprom/uhsdr_flash.c`, `misc/config_storage.h`, `ui_configuration.c`, the fault path's watchdog (`drivers/pmr171/pmr171_fault.c`).
- An ELF only if you need one: `tools/build-uhsdr.sh firmware-pmr171` once in your worktree (the script holds a machine-wide lock, so it waits its turn).

## Questions, each answered yes or no with the evidence

1. **TX with FM open:** can any path key TX while FM is open or half open (PTT, CAT, the link, the Bluetooth mic, tune, CW, VOX, a timer)? Is the refusal flag set before the first expander change and cleared only after the hold is released, on every close path (the user's close, 20 bus failures, a failed open)?
2. **The TX-side lines:** can exp 5 bits 9 or 13 be left in FM's state when TX could key: after a close, a bus give-up, a fault, a reset? Does the hold stop every other writer (the receive filters, the TX path) from changing them while FM holds them, and release them cleanly?
3. **The bus:** does every FM write and read go only to 0x11? Can a held bus, a failed transfer or a retry reach the serial EEPROM or disturb the Si5351 (a call from an interrupt mid-transfer, a stuck SDA)?
4. **Close and audio:** exp 0 bit 14 on close differs from the stock: does ours leave the receiver's audio right? Can a close leave the FM source in, or the speaker muted?
5. **The store:** with 1023 ids, can a page transfer lose, reorder or corrupt a record, or read an old store (ids up to 494) wrongly? Can the transfer's time meet a watchdog (the fault path starts the IWDG)? Can anything here write sectors 0, 14 or 15? Is every other board's store format untouched?
6. **Stored values:** can a bad stored FM value (frequency out of band, volume out of range, a preset) do harm at start-up, or make FM tune outside 64-108 MHz?
7. **The link and the receive-only image:** can the menu walk or SET_VALUE open FM or change its settings during TX? Is FM in the `-DPMR171_RX_ONLY` image, and does that matter?

## Report

`docs/reports/fm-review.md`, at most 50 lines. Each finding has a severity: blocks a flash of an image with it, fix before release, or note, and its evidence (file and line, or an address in the ELF). End with a one-line verdict.

## Leave alone

No code changes, no device calls. `settings-fork` runs meanwhile in the fork's settings and menu files: read, don't wait on it.

## Done when

The report is pushed on branch `fm-review` (worktree `~/Work/pmr171-wt/fm-review` from local `master` `5169a20` or later; the fork, read only, detached at `14f82dea` at its `uhsdr/`). Hand back at most 8 lines.
