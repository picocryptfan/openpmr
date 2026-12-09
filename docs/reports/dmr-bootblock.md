# dmr-bootblock: the DMR module's boot block, vendor file to config store (DMR job 3)

Brief `docs/briefs/dmr-bootblock.md`. Started 9 Dec 2026, 11:53 UTC. Running record; final at the end.

## 1. Where the block is (the owner's files, read only; hashes and offsets only)
- Form 0 (SHA-256 `743515b9...`, the design's) is in plain bytes, as one 2048-byte window: `vendor/PMR-171/FW-NEW.bin` and `V3.7.6/FW-NEW.bin` (the same file, SHA-256 `1102424f...`) at 0xCD7B0; `stick-original/FW-NEW.bin` at 0xCBB98; `swd/dump-20261127-124626/flash_2M.bin` at 0xEBB98. Not encoded: the window's own hash matches.
- Form 3 (`5348d6ac...`) is not in any file as is: it is form 0 at the same offset with the bytes at 0x34C and 0x352 set to the one pair of values (of 65,536) whose hash matches, found by the tool.
- The rolling sums (rsync's weak sum, a 32-bit hash) of forms 0 and 3, 0xDA1C6175 and 0x87D660F6, are in the tool so only candidate windows are hashed: 4 files in 10 s, down from 127 s.

## 2. Host tool
- `python3 -I tools/dmrboot.py FILE... [--send PORT] [--form 0|3]`: prints each form's offset; `--send` does HELLO, CONTROL (answered on the radio), then BEGIN, CHUNK (512 bytes), END per form and a STATE read. Writes nothing to disk. Tests: `python3 -I tools/test-dmrboot.py` (made-up blocks, a pty fake radio for `--send`).

Next: firmware/dmrboot module and tests, oproto 0xC0-0xC3, fork store record and glue, web app, checks.
