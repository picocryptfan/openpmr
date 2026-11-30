# coverage-refresh: the coverage table's status column, 30 Nov 2026

Brief `docs/briefs/coverage-refresh.md`. Docs only. Changed: the status column of `docs/coverage.md` (77 rows), the status words in its lead paragraph, and one dated counts line under it.

## Counts

- Before (read from the old text; 13 rows said only `stock` or a custom note): planned 26, not planned 38, other 13.
- After: done on the radio 0, built, untested on the radio 17, in progress 0, planned 47, not planned 13.
- Nothing is "done on the radio": `device-run-1` only read the radio, which still holds the stock image, and the first boot of our image is owed (`STATUS.md`).
- Stock-only rows now say `stock; planned` or `stock; not planned`, by whether a roadmap item exists.
- "In progress" is 0: the one branch running (`send-fixes`) fixes code, and its rows read built.

## Rows I could not settle

- SAM, noise reduction, notch, AGC: marked built because UHSDR's DSP is in the receive image; no report checks it by row.
- SSB, AM, FM and the CW keyer: marked built from the receive image and `cw-cat`; no device run.
- USB audio sound card and audio over Bluetooth: left `planned` (roadmap 28, 45); `audio-out` and `bt-link` are merged but I did not read whether they cover the row.
- RTTY, PSK31, FreeDV 1600/700D: "in today's image" per the row, but no merged item shows them built; left `planned`.
- Rows with host code only (CW trainer, typed CW, QRSS, JS8Call, settings backup) are `planned`, since the radio part is not built; the cell keeps what exists. This is my rule: built means the radio's part is merged.

## Rows that look wrong in another column

- WeFax: roadmap column says `none`, but item 78 names WeFax.
- Grid squares: roadmap column says `none`; `gps` (merged) built it.
- Internet apps (flights and boats): roadmap column says `none`; the cell cites item 85.
- Firmware update with rollback: roadmap column says 49 (settings backup); the firmware update itself is `usb-update` and item 73 for the bootloader.
- Encryption and frequency hopping, band plans: roadmap `none` / `20-30`; the first has no item, so it reads `stock; not planned`.
