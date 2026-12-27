# A sum over the whole firmware image (25 Dec 2026)

Branch `image-sum`, from `batch-12d` (03469980b). Code cf883be72, one more test line 4c9e247c2; the review's six mends 7903c8cbe, one more test line 3ec27bde6. No radio, nothing keyed.

## How the end of the image was checked before
- **The last word.** The linker script ends the image in bank 2 with 0xDEADBEEF (`pmr171_image_end`). `Pmr171Fault_StartCount` reads it once at the start, with bus faults ignored. Anything else there: no transmit, "TX off: firmware not complete", 78. It sees a stick write that stopped after the erase. It can't see an older image's last word, or a hole before the end.
- **The build** (`tools/build-uhsdr.sh`) copies the ELF and its plain `.bin`, then runs the layout check, which holds `_ebank2` to the real end. Nothing looked at the bytes as a whole.
- **The update file** (`tools/make-update.py`): test images, stack pointer, reset vector, size, model mark. A file cut short passed. `tools/release-files.sh` and `tools/publish-firmware.sh` check the size, the name in it and its SHA-256 against the manifest.
- **The cable** is whole already: a CRC-32 a block, each word read back, and the SHA-256 of the whole file before and after the vectors are written. A file that was cut short before it was picked passes, since its own SHA-256 is right.
- **The page and the app** (`web/fwimage.js`, `app/src/stick.rs`) repeat `make-update.py`'s old checks. Neither looks at the last word, and neither was changed here.

## What it is now
- **The record**: 32 bytes right after the vector table (0x08020298): "OPMIMSUM", the four addresses of the image's two pieces, a state word and the CRC-32 (zlib's). It is in the first sector with the start-up code, so a new head brings its own record.
- **What the sum covers**: 0x08020000 to the end of `.data`'s copy, and 0x08100000 to past the last word, all but the record's last two words. The gap between the pieces (76 KB now) is not in it: a stick writes it as 0, a probe write of the ELF leaves it blank, and nothing reads it. Sectors 0 and 12 to 15 are not in it.
- **Put in by** `tools/image_sum.py --put`, in the Makefile's link step, so the ELF, `.bin`, `.dfu` and `FW-NEW.bin` carry the same bytes, and tools that compare the flash with the ELF still agree. The same link gives the same sum. It refuses an ELF that loads anything but the two pieces. `build-uhsdr.sh` then checks the ELF and the `.bin`. The boot test image has its own sources and linker script, so no record and no sum; the bootloader and the plain UHSDR images have none either.
- **Told apart**: no record is an older image (exit 3); the state "NONE" is one the tool never saw, a bench link; "SUM1" with the wrong sum, or any other state, is wrong. On the radio "NONE" may transmit, as before, if the last word is there. `make-update.py` takes an older image, and refuses "NONE", a wrong sum and a file that is cut short.
- **On the radio** (`firmware/imgsum`, `pmr171_imgsum_glue.c`): each main loop pass reads 8 KB, 149 passes in all for this size. Nothing of it runs in the start-up. A flash word that can't be read counts as a wrong sum, not as a fault, so it can't restart the radio.
- **One wrong read** isn't believed: the first wrong result, or word that can't be read, starts the whole reading over, once, and nothing is said of it. The second reading drops each cache line first, so it is the flash's own and not what the cache kept. Only a second wrong one is final until the next start.
- **A wrong sum**: no key-up from any source, with 78 and its words, and TX OFF in the strip. Receive, the store, the update screens and the rescue never ask for it.
- **Not known yet** (bank 2 is writing the store, or its status is stuck at busy): that key-up is refused with "TX off: busy, press again", not with 78.

## The time, and a key-up in the first moments
Chosen: nobody meets a wait. A key-up asked for before the sum is known reads the rest first, in the key-up check, before anything switches. So nothing is keyed on an unknown sum, and it needs no line or refusal of its own.
- By reading the compiled loop: 45 instructions a word, about 130 more for each 64 bytes, so about 16 million instructions for 1,219,792 bytes. At one instruction a cycle and 400 MHz that is 40 ms, the least it can be. By arithmetic (the review's), with interrupts and waits for the flash, it is **47 to 100 ms** in all. **The real time is not known** until the radio run: the third word of `pmr171_imgsum_diag` over 400,000 is the ms.
- The most a key-up can wait is that whole time, once, on the first main loop pass; none after the last pass. After a wrong first reading it is up to twice that. How long after the start the last pass comes is not known: the fourth word is its tick.
- What a first key-up in the first second or so after the start loses: it goes out late by what is left of the reading. In voice, what is said in that time isn't sent. In CW nothing is lost: what is keyed is kept and sent late (`cw_gen.c`'s `CwGen_Keep`, read, not run), as with the wait for the carrier.
- Audio runs in interrupts, which are held for one 64-byte read at a time (about 40 instructions and two flash lines). It is done before the first key-up goes out, so nothing of it runs while transmitting.
- `pmr171_imgsum_diag` gives a probe the result, the passes, the cycles (interrupts in them too) and the tick at the end.
- A table, not the chip's CRC unit: no new clock or register, and the host test runs the same code.

## Tests
- `test_imgsum` 78 checks, 0 failed: slices, a key-up first, a byte in each sector, an older tail from each sector on, a sector never written, no sum, the store writing, an unreadable word, once and twice, one wrong byte that only the cache holds, an old fault bit from before the read, a busy bank. The flash is read-only while it runs.
- `test_fault` 23/23: no transmit with a wrong sum though the last word stands; the start still finishes; the screen reads nothing; a busy bank gives busy, and a missing last word still 78. `test_txchain`: busy has its own words.
- `tools/test-image-sum.py` 169/169: make reads the Makefile with the flags of all ten targets of `build-uhsdr.sh`, and of the F4 and F7 images: seven put the sum in, the ones that link its record. A new target fails it until it is listed. Also the tool, `make-update.py`, and the lines that tie it into the build. The update, the rescue and the store don't name the check: that is a search of their source, not a run.
- `tools/test-make-update.py` 32/32, `tools/test-test-images.py` 0 failed.
- 35 lines undone one at a time in a copy of the tree: 34 seen to fail; the 35th (a known result is not read again) had no check, got one, and is then seen to fail too. For the mends: 19 more, 18 seen to fail; the 19th (a piece's third cache line) had a badly placed byte in its test, mended, and is then seen to fail too.
- The ARM compiler over the 168 files changed since the base, normal and receive-only: 0 errors (3ec27bde6).
- A small program linked with the radio's own linker script, with and without link-time optimization: `--put` and `--check` agree on the ELF and the `.bin`. The whole firmware's builds (normal, receive-only, boot test) are queued, not seen yet.
- The build logged as 61e907c4f at 19:21 UTC doesn't count, though it says rc 0: `batch-12d` was merged into the folder at 19:24:38, before its link at 19:25:08, and the tests after it ran the mended files. Its ELF is no commit's.
- On the last build of the base, no interrupt handler reaches the key-up check by direct calls, so none reaches these reads of bank 2. The layout check says so again for the new build.

## What it doesn't do
- An older head (before this) over a newer tail: the older code has no check.
- A head so damaged that its code doesn't run: the rescue, as before.
- The page and the app still take a file that is cut short, by cable too; the radio then says 78. Refusing it there would be a small job of its own.

## On the radio, when it is next allowed
1. Install the build, read `pmr171_imgsum_diag`: result 1, 149 passes or a few more or fewer with the size, and the cycles. About twice the passes means the first reading was wrong. Result 3 on an image the tool calls right: stop.
2. With transmit locked: put a file with one byte changed on it (the tool refuses to make one, so by hand). Pass: "TX off: firmware not complete", receive goes on, and the cable update opens and mends it.

Next: the queued builds, then the receive run above, before any transmit.
