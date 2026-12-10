# stock-377-7: speaker amp at a key-up, DFM, Mic/Line's codec path, the loader (10 Dec 2026)

Brief `docs/briefs/stock-377-7.md`. Static only. V3.7.2 the SWD backup's app, V3.7.7 `FW-NEW.bin` (SHA-256 f5886b47fd371b2e...), both at `0x08020000` through `tools/stock-ana.sh`, each its own `STOCK_ANA_DIR`; the bootloader with `STOCK_ANA_PART=boot`. Branch targets and literals read from the images with small scripts (scratch, deleted). No code changed. High confidence for the code read unless marked.

## 1. Exp 0 bit 3 at a key-up: cleared keyed in every mode but CW and DIGI (V3.7.2, high)
- The 15 calls of the writer `0x0806d21c` (BL scan of the image), argument by the halfword before: 2 (clear) at `0x0802fd6c`, `0x08051b52`, `0x080526bc`, `0x08052716`, `0x08056320`, `0x0806d280`, `0x0806d332`, `0x0806d3c8`; 1 (set) at `0x08051a2a`, `0x080526b4`, `0x08052708`, `0x0806d38a`; 0 at `0x0806d5ca`, `0x08095670`; r4 at `0x08095686`.
- Not key-up code: `0x0805242c` (both pairs) is called only from `0x08056fc0` ← `0x08057038`, the setup screen; `0x0805624c` is the power-off start (`power-trace.md:12`); `0x0806d250` the start-up; `0x0806d332` sits in the halt `0x0806d304` (`cpsid i`, then a loop on itself at `0x0806d348`), reached from `0x0806d350` when a counter passes 30 while ts+0x146 is set. `0x0806d374` toggles on ts+0x5d7: set → bit 3 high, `0x0803beec(1)`, byte cleared; clear → bit 3 low, `0x0803beec(0)`, byte set (`0x0806d374`-`0x0806d3f0`); its callers are `0x0804e1bc`, `0x0804e270`, `0x08057b28` and CAT 0x0C (`cat-parity.md:15`), none in the TX/RX switch.
- The key-up clear: `0x08051880` (called from the main handler `0x08059c44`) keeps the last TX state in byte `0x2400055e` (1 receive, 3 TX) and sets r4 = 2 on the first TX tick, 0 on the first receive tick (`0x08051880`-`0x0805189c`, `0x080519ea`-`0x080519fa`; ts = `0x2405d3a0`, ts+0xaf the TX flag). With ts+0xaf = 1 and r4 = 2 (`0x0805198c`-`0x08051994`, `0x08051a82`-`0x08051a84`): unless the mode ts+0xb3 is 2 or 6 (`0x08051ad2`-`0x08051ae4`), bit 3 is cleared and byte `0x24033dda` set to 1 (`0x08051b50`-`0x08051b5a`).
- The unkey set: on the first receive tick (r4 = 0, `0x080518a8`), if `0x24033dda` is nonzero, bit 3 is set and the byte cleared (`0x080518bc`-`0x080518c2`, `0x08051a28`-`0x08051a32`). The byte has no other user (`xref 0x24033dda`: those two sites only).
- Modes by number (V3.7.7 name switch `0x08050d70`, names by literal): 0 USB, 1 LSB, 2 CW (CWL/CWR), 3 AM, 4 SAM, 5 FM (WFM/NFM), 6 the digital family (DIL/DIU, RTTY, DTL/DTU, PSK), 7 the ts+0x131 data case (FT8 for one value), 8 DFM. That V3.7.2 numbers them the same: inference (same name function, "DFM" string referenced at `0x08050920`).
- So the stock mutes the speaker amp for the whole key-up in USB, LSB, AM, SAM, FM, mode 7 and DFM, and leaves it on in CW and DIGI; only ts+0xaf and ts+0xb3 enter the choice, so mic, CAT and TUNE alike (inference: each sets ts+0xaf = 1). Not read: whether `0x08059c44` calls `0x08051880` in each of its 7 states; V3.7.7's copy.
- Readings: sitting 1 (40 m FM by CAT, low keyed, `exp-decode.md:21`) matches. The 8 Dec mic reading (high keyed, `keyup-exp.md:20`): its mode is not in the docs; it matches only if taken in CW or DIGI. Its log's mode byte would settle it.
- Ours needs: at key-up, clear exp 0 bit 3 unless the mode is CW or DIGI; at unkey, set it again if the key-up cleared it. Place: `Pmr171TxSwitch_KeyOps` and `Pmr171TxSwitch_UnkeyOps` (`uhsdr/.../pmr171/pmr171_txswitch_glue.c:84`, `:116`); the unkey must write the bit itself, since `Pmr171Expander_SpeakerAmp`'s static `on` (`pmr171_expander_glue.c:259`-`:263`) never sets it twice.
- Keyed read to confirm (stock, then ours after the change): exp 0 bit 3 keyed by mic in USB: 0; in CW: 1; after each unkey: 1.

## 2. DFM: the DMR module's analog FM mode (high for the code, medium for the meaning)
- Mode 8, named "DFM" (case 8, `0x08050eae`-`0x08050ebe`, V3.7.7). The menu's DMR › CH_TYPE picks DMR digital or DFM analog FM (`stock-firmware.md:160`); the channel record's mode byte 8 is DMR (`stock-firmware.md:68`). That mode 8 is the CH_TYPE's analog choice on the DMR module: inference from the name and the menu.
- Set-up (V3.7.7): entering mode 8 runs `0x08073c74`, which calls `0x0806e4e8(0, 0)` and `(4, 1)` and sets F1 (stock-377-6 § 1). `0x0806e4e8(path, on)` (tbb `0x0806e4f2`, table bytes read from the image): path 0 writes exp 1 bit 14, 1 bit 8, 2 bit 10, 3 bit 11, 4 bit 9, 5 bit 15, each to `on` (object `0x24000b24`, exp 1); path 0 with on = 1 also sets exp 3 bits 11 and 12 and clears 13, path 1 with on = 1 clears exp 3 bits 11-13 (object `0x24000b2c`, exp 3). So DFM: exp 1 bit 14 low, exp 1 bit 9 high, exp 3 bit 3 high in receive and TX; leaving it (`0x08046ab8`): exp 1 bit 14 high, exp 3 bits 11, 12 high and 13 low, exp 1 bit 9 low. Not read: path 4's on-branch at `0x0806e5a0`; what exp 1 bits 9 and 14 switch (`hardware-reference.md:468` ties bit 14 to setting `+0x24c`); the module commands DFM sends.
- Ours: no DFM; DMR is closed, the stock's module only, its open path waiting on item 71 (`coverage.md:44`). Adding DFM would take: the module's analog-FM command set (not read), the exp 1 bits 9 and 14 and exp 3 bit 3 (`RFP_F_EXP3_BIT3`) as above, and the speaker amp cut of § 1 in TX.

## 3. Mic/Line Select's codec path (V3.7.7, partial)
- The source switch at `0x0803616c`-`0x080361ae` reads ts+0x131: if `0x08045ad4()` is nonzero, `0x08035f7c(r4)`; else 0 (MIC) → `0x08035ef8(r4)`; 1 (DIGITAL) and 3 (CODEC) → `0x080360d0(ts+0x138 + source)`, the per-source gain; 2 (DIG I/Q) → nothing. So CODEC takes DIGITAL's path with its own gain slot. The register values inside `0x08035ef8`, `0x080360d0`, `0x08035f7c`: not read. Ours: as stock-377-5 § 2; the value map stands.

## 4. The loader's range rule: not read
- Only the start's check: `0x080031a4` (boot) compares the word at `0x38000000` with a literal, clears it on a match, calls `0x08002af4` with a literal and sets a flag (`0x080031be`-`0x080031dc`). 46 code sites load `0x08020000`; none read.

## Checks
No code changed: no build, no host test. Nothing under `vendor/` or `swd/` committed. Listings and image copies in scratch, deleted.

## Left
- § 1: the 8 Dec reading's mode; the 7-state call of `0x08051880`; V3.7.7's copy; ours' change (a code job).
- § 2: path 4's on-branch, exp 1 bits 9 and 14, DFM's module commands. § 3: the three routines' codec writes. § 4: the boot's `0x08020000` users.
- Next: the code job for § 1, then § 4 from `0x08002a00`, `0x08002a80`, `0x08002b3c`.
