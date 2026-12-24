# stock-restore: putting a stock backup back on a stock radio (revert to stock, part 2)

Brief: `~/.local/state/openpmr/briefs/stock-restore.md`. Branch `stock-restore`, from `origin/revert-stock` (5c97159e). Design: `docs/reports/stock-backup.md` § Part 2.

## Done (round 1)
- `ec2dc403`: `web/stockrestore.js` and `web/test/stockrestore.test.js` (new). Writes from a frozen list (0x40 with 32 data bytes: the number, 0x41's 24 bytes, 6 zeros; 0x43, refused above channel 255; 0x54 d0 1). Reads go through `stockbackup.js`'s StockLink. Order: 0x53 must report the backup's model; a fresh read (the before file) goes to `saveBefore` and nothing is written until it resolves; each channel that differs is written and read back with 0x41 and 0x44; the first difference stops the job. DMR fields above 255 and settings that differ are listed, not written (`SETTERS` is empty).
- `f68de9ca`: `web/stockrestore-ui.js` (new), "Put a backup back" in the "Back up the stock radio" section, behind the TX-EN box, through `connectSerial`. `web/serial-update.js`: `stockWaiting()` and `stockStarted()` clear a stock write's mark; an OpenPMR update's mark stays for "Continue the update". `web/dfu-ui.js` and `web/index.html` add "The stock firmware started".
- `12cbe544`: `.github/CODEOWNERS`: `web/stockimage.js`, `web/stockrestore.js`, `web/stockrestore-ui.js`.

## Round 2 (Aram's review at 4f75c7b1, brief `stock-restore-2.md`)
- `0e9275ef` (point 12): `origin/revert-stock` (021a2c67) merged in, 4 commits, one conflict (`web/serial-update.js` STOCK_LOST: both sentences kept).
- `1f0756f9`, code and tests:
  - Point 2: the section is in `<div id="sr-section" hidden>` and shown only when the page's address has `?stock-restore`; without it no button is wired. `web/` had no test-only flag to copy, so this is a new one. The pointer to it in the backup's text moved inside.
  - Point 4: the region is out: `WRITES` holds 0x40 and 0x43 only, and 0x54 can't be built. The summary names the backup's region to set by hand, nothing about what it allows.
  - Point 1: the code says 0x40's layout past 16 data bytes, the tone order and names over 12 bytes are unproven; the 6-zero padding stays. The page section says so too.
  - Point 6: a slot empty in the backup (no frequency, `inUse`) is never written; one that differs on the radio is listed as skipped.
  - Point 5: a stop says the stopped channel was written (a read-back mismatch) or was sent and may have been written (silent, bad echo), to change and save nothing on the radio until the power-off steps are checked, and that the before file goes back the same unproven way.
  - Point 8: the before file is named `...-before-partial-...` and carries a `note` (partial, channels 0-N; stock version not known), with `stock_version` null, not the backup's typed version. Saving is its own button: through the browser's save dialog where it has one (a confirmed save opens Write), else a download, which doesn't; then Write waits for a tick, "I have the before file, or I go on without it". A cancelled save keeps Write shut.
  - Point 7: nothing the stock CAT gives tells stock from OpenPMR or reports a version: OpenPMR answers 0x53, 0x54, 0x2E, 0x41 and 0x44 too (`firmware/cat/cat_dispatch.c`, read, not run). The section's text and the summary say so (`KIND`).
  - Point 9: the mark keeps `ended` once the image was sent whole (cleared when the writer asks for it again or on Continue); "The stock firmware started" shows only then.
  - Point 10: the stock echoes set commands (`docs/stock-firmware.md`, CAT replies), so the whole echo is compared with what was sent; one that differs stops the job (`echo`), without a retry.
  - Point 3: the FT-817 burst-length question is device step 4. "No TX command is sent" holds for what the page builds; whether the stock reads a 40-byte frame as 5-byte FT-817 commands is not known. Since 24 Dec 2026 0x40 goes out in 41 bytes, no multiple of 5.
- `5bf3e3fd` (point 11): `web/stockbackup.js` added to `.github/CODEOWNERS` (not refused).
- Not done: Aram's point 10 also says the plan comes from a read taken before the wait; the brief named only the echo, so the plan still uses the before file's read.
- Failing before: the new tests were written with the change and not run on the old code.

## Tests (on 5bf3e3fd)
- `nice node --test`: stockrestore, stockbackup, serial-update, stockimage 58/58; pages, shell, nav, dfu 54/54. stockrestore has 12 tests, 4 new (bad echo, empty slot skipped, hidden by default, the save dialog); serial-update's stock-mark tests gained the `ended` checks.
- Not run here: the full web suite, web-smoke and the host suite (the merge-check queue). No firmware build.

## Defaults chosen
- The flag is `?stock-restore` in the page's address (also `?stock-restore=1`).
- 0x40 goes out with 32 data bytes, our firmware's length (unproven on the stock).
- Write retries: the link's tries (3 on the page), same values each time; a bad echo is not retried.
- No dependencies added; no permission changes.

## Notes
- Round 1 stopped once at the disk limit and carried on after the coordinator freed disk.
- Docs out of date: `docs/reports/stock-backup.md` § Part 2 says "no code", and its step 4 writes the region; `docs/reports/revert-stock.md` § Left lists the mark and CODEOWNERS items done here.

## Device steps (later, on a stock radio, each with the owner's or Aram's OK; no key-up)
1. Back up twice and compare.
2. Put back one spare channel with made-up values (open the page with `?stock-restore`), read it back, power off, read again; then when written channels reach the channel store.
3. 0x43 below and above 256; the tone order; a name over 12 letters; a DMR channel through 0x40.
4. The FT-817 burst question (`docs/stock-firmware.md` CAT): send one 0x40 frame as the page builds it (41 bytes, no multiple of 5) for a spare channel with TX-EN off, and check that the radio doesn't key and echoes the whole frame.
5. How an unused stock channel reads and how one is cleared.
6. A stock write with the link cut after its end, then "The stock firmware started"; one cut part-way must not offer it.
