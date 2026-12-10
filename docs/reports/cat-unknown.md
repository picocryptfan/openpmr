# cat-unknown: the eight stock CAT commands whose meaning wasn't known (static)

Brief `docs/briefs/cat-unknown.md`, 10 Dec 2026 UTC. Branch `cat-unknown`: main c38e9f19, fork 8a625fa2. No device. The brief names V3.7.2 and V3.7.7, but `tools/stock-ana.sh` reads only the SWD backup (V3.7.6). So every address here is from that image: dispatcher `0x08057b28`, switch `0x08057b4a`, `ts` = `0x2405d3a0`, d0 = the first data byte. Record offsets count from the channel record (block + 0x24 + 0x74 n, `docs/stock-firmware.md`).

| cmd | stock (case address): what it does | meaning | ours |
|---|---|---|---|
| 0x25 | `0x080582ee`: d0 0-2 sets `ts+0x1e2` bits 7-8 to 3 - d0 (`0x08050af4`), then `0x0803e2e8` (recomputes fields of `0x24016e14` from those bits) and `0x0803ed44` (a refresh chain); d0 3 does nothing. Echo. FHSS on saves and restores the same two bits (below) | not known | echo |
| 0x42 | `0x080587c8`: when d0 differs from `ts+0x22b`, the AF key's long press `0x08055c68` (hold-trace). That handler flips `+0x22b`. Set, it recalls the current channel (`0x080556d0` with block +0x20). Clear, it runs `0x08050df0`. LEFT and RIGHT (`0x0804e1d4`, `0x0804e220`) read the flag. Echo | high: 0 VFO mode, 1 channel mode | **done**: 0 or 1 queues BAND held (ours' VFO/channel switch) when it changes the mode. Nothing in TX, in a scan, with a list or menu up, or for d0 2+ (the stock flips on each). Echo |
| 0x43 | `0x080587e2` → `0x08055e70`: channel index from d1 alone (clamped 0-999, then truncated to a byte; d0 is read but not used). d2-d25 go to record +0x4C-0x65: bytes, big-endian u32s at +0x50 and +0x54, bytes +0x58-0x5F, a u16 at +0x60, bytes +0x64-0x65. Then it recalls the channel if it is the current one (`0x08055f4c`). Echo | high for the target: channel n's DMR fields (+0x50 and +0x54 are the two DMR ids, stock-firmware.md); the other fields' names: not known | echo; not done (ours' DMR channel fields not mapped) |
| 0x45 | `0x080587f2`: d0 clamped 0-7 to the SPI4 PLL object `0x2405d208` +0x23, then `0x0806b7f8` reprograms the PLL from its range table. Echo | not known what +0x23 selects (a receive-LO setting: medium) | echo; not done |
| 0x49 | `0x08058810`: d0 goes to `0x080560f8`. Nonzero: saves `ts+0x50` (frequency), `+0xb3`, `+0x214` bit 7 and 0x25's bits into the FHSS block `0x2400dd04` (+0x0C, +9, +0x13, +0x15) and sets its on byte +0. Zero, with the block on: restores them and clears it. d1-d2 (BE) hop count clamped 1-1000 to +2; d3 != 0 to +0x11; d4 to +0x12. Echo | high for FHSS on or off and the hop count; +0x11 and +0x12: not known | echo; not done: ours' `firmware/hop` not compared (budget) |
| 0x50 | `0x0805884c` → `0x0804964c`: d0 != 0 and more than 12 bytes: three BE u32s (d1-d12) to `0x240172fc` +0/+4/+8, and +0x10a bit 0 set. Then no reply when the first is at most the second, an echo otherwise. d0 0: clears the 0x10c-byte block, or while `ts+0x142` is set, clears it and calls `0x08047784(0)`. Given 1, that routine sets the tune power and keys (`0x080473e8`). A worker (`0x08049700`) steps while `+0x142` is set | medium: a swept range that keys TX (a VSWR sweep, medium) | no reply, as before; **not done: keys the radio** |
| 0x51 | `0x0805886a` → `0x08049404`: more than 12 bytes: 13 to `0x24017408` (just after 0x50's block): three words as sent and a flag byte. Then, for up to 24 items, `0x08043ce0(i, 1)` (a 23-case switch) for each flag set. Echo | not known (works with 0x50's sweep: medium) | echo; not done (it may key: same block) |
| 0x65 | `0x08058a96`: `ts+0x5a` = (d0 != 0), the factory-setup level flag (setup-trace). It opens PA bias editing (pa-study) and changes the low-voltage test (protect-trace). Echo | high: factory setup on or off from the PC | echo; **not done: changes TX and calibration access** |

## Findings for other docs
- 0x43 and 0x44 use the same 26 bytes (`0x2401773c` + 0x74 n + 0x70-0x89 = record +0x4C-0x65), so 0x44 sends the DMR fields, not the frequencies. start-trace §5 and stock-firmware.md (CAT 0x44 lines) are wrong (high, from the offsets), and ours' `chan_summary_wire` follows them. Left for the coordinator.
- dmr-trace's FHSS "key fields" (bytes 9, 0x0C, 0x13, 0x15) are the saved VFO state (`0x080560f8`), not Encryption or IDs.
- `docs/protocol.md` has no stock CAT table (it covers ours). So the settled meanings went in stock-firmware.md's CAT list instead.

## Checks
- `test_cat` on c38e9f19: all passed. Mutants: without `d[0] <= 1`, 2 CHECKs fail; without the TX test, 1. A third mutant, the call emptied, didn't build (-Werror empty body), so that line was not checked this way.
- Builds: running.

Next: build results here; then the coordinator reviews 0x44's reply and the 0x49 or 0x65 decisions.
