# review-dfu: review of the web app's USB flasher (`web/dfu.js`, `web/dfu-ui.js`)
Brief `docs/briefs/review-dfu.md`, branch `dfu-web` from `3ee0e66f`. No device, no USB. K = known (code read, a test), G = guess (RM0433, AN3156 and the datasheet from memory, not to hand).

| Item | Verdict | How known | Fix |
|---|---|---|---|
| 1. Write address: pointer set to 0x08020000 before each run, block = 2 + offset / size, each block's address and length checked inside sectors 1-9 | sound, once the size is the device's | K code; address rule AN3156 (G) | none |
| 1. Transfer size: 1024 assumed when the descriptor gave none (a device on 2048 would then put blocks up to 0x0825F800, over sectors 10-15), and any size taken (one not a multiple of 32 programs a flash word twice) | bug | K code, mock | `f5577b60`: refused unless the device gives a power of two from 32 to 32768 |
| 1. A short last block: placed by the device's own size (ST's USB library) or by the block's length (AN3156 wording)? | risk, G | code | `93657737`: whole blocks only, 0xFF past the image |
| 1. Erase only the 5-byte form at a sector start in 1-9; no 0x92; only "@Internal Flash" selected, never option bytes | sound | K code, guard tests | none |
| 1. Layout parser: "16*128Kg", "08*128Kg,08*128Kg" and extra spaces pass; "128 g" (bytes), a trailing "/", two flash alts refuse; two regions ("/0x08000000/08*128Kg/0x08100000/08*128Kg") also refuse | sound; risk: if the H743 ROM lists its two banks as two regions, connect stops there | K code; ROM string G | none until device test 2 shows the string |
| 2. Refused or short UPLOAD: stopped before any erase, but said "USB read stall", and a failed second backup kept the first in `dfu.js` | bug, minor | K code | `67f58e49`: plain message, backup cleared |
| 2. State after a failure: a vector-write failure said "blank"; a failed restart said "Nothing on the radio has changed"; a failed first erase leaves the old table | bug | K code | `d4d1add2`: each now true; recovery text per state |
| 2. Backup: each block's length and the 0x120000 total checked, kept in IndexedDB before the box enables; not read twice; saving the file not enforced | sound; risk: with no IndexedDB it is memory only | K code | none |
| 2. After a failed write, connecting again needs a new backup, which becomes the one the page offers on reopening (the broken flash) | risk | K `dfu-ui.js` 102 | none (offer the last startable one) |
| 3. Erase covers sectors 1 to last, only those; body read back before the vectors, vectors after | sound | K code, "the order" test | none |
| 3. Leave at 0x08000000, only after the vectors match; whether the ROM's jump (clocks, USB interrupt) lets the stock bootloader start | risk, G | usb-cable §2 | `d4d1add2`: the page says to turn it off and on if it doesn't restart |
| 3. Polling honours bwPollTimeout; the 20 s cap covers an H7 sector erase (about 2-4 s, G); a long reported poll was slept in full | bug, minor | K code | `6c9b985f`: sleep held to the cap |
| 3. The 5 s per-request timeout, if the ROM answers no GETSTATUS during an erase | risk, G | none | none (device test 2 times it) |
| 4. Write needs the image's checks, a backup and the tick; progress per step; "Done" only after verify | sound; the tick stays set if the file changes | K code | none |

Tests on `67f58e49`: `node --test web/test/` 196 pass, 0 fail (5 new, named `review:`, each failing on the old `dfu.js`); `tools/mockup-shot.js` rc 0.
Device test 2 must check: the ROM's alt strings and layout (one region or two); its wTransferSize; whether it places a block by its own size or by length, and takes gaps in block numbers (blank blocks are skipped); the leave's zero-length DNLOAD (block 0 here) and whether the jump to 0x08000000 starts the stock bootloader and our image; how long GETSTATUS takes during a sector erase against the 5 s timeout; a read-protected chip's answer to UPLOAD; a cable pulled mid-write and the recovery.
Next: coordinator review and merge of `dfu-web`; the two "none" risks in rows 5 and 9 wait for device test 2 or the owner.
