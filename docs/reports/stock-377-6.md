# stock-377-6: the frequency set's exp 3 bit 3, exp 0 bit 3, Mic/Line, the loader (10 Dec 2026)

Brief `docs/briefs/stock-377-6.md`. Static only. V3.7.7 is `firmware-V3.7.7/V3.7.7/FW-NEW.bin` (SHA-256 f5886b47fd371b2e...), V3.7.2 the SWD backup's app, both at `0x08020000` through `tools/stock-ana.sh` (own `STOCK_ANA_DIR` each; listings in scratch, deleted). No code changed. The brief's "`rfpath.h:42` says 3 is TX": the line says only "the stock's frequency set called with 3: exp 3 bit 3 high" (`RFP_F_EXP3_BIT3`).

## 1. Exp 3 bit 3: set by the mode, not by the key-up (high, V3.7.7)
- The frequency set `0x08047670(r0, hz, r2)` picks c by byte F1 = `0x2403f5ec`+1, not by TX: F1 nonzero → `0x0806e09c(3, hz)` (`0x0804768c`-`0x08047692`, `0x080476b8`-`0x080476be`, `0x0804772c`-`0x08047736`); F1 zero → the path at `0x0804773c`, which reaches `0x0806e09c(4, hz)` (`0x08047894`-`0x0804789a`, `0x08047994`-`0x0804799e`).
- r2 is the TX flag (inference: F1 zero and r2 nonzero runs `0x080477c4`, which calls row 7's `0x0806de3c(1)`, the keyed state, `0x080477e8`-`0x080477ea`). The c = 3 path makes no `0x0806de3c` call.
- Byte `0x240185c0` is not TX either: cleared when r2 differs from its last value (`0x240003e3`, `0x0804767a`-`0x0804768a`); with r2 unchanged it is 1 only if bytes +8, +0 and +0x14 of `0x2400dd24` are all nonzero, else 0 (`0x080476dc`-`0x080476fa`). When 1, both paths skip the `0x0806e09c` call (exp 3 left as it was). `0x2400dd24` sits 0x20 past the FHSS block `0x2400dd04` (`cat-unknown.md` 0x49): a hop's retune (inference, not read).
- F1's writers: 1 only at `0x08073c96`, in `0x08073c74` (after `0x0806e4e8(0, 0)` and `(4, 1)`); 0 only at `0x08046ab8`, after `0x0806e4e8(0, 1)` and `(4, 0)`. Both in the mode setter `0x0804691c(mode)`: mode 8 sets it (`0x08046948`-`0x0804694a`, `0x08046a52`), any other mode clears it if set (`0x0804694e`-`0x08046954`). F1 sits in .bss (data ends `0x24001e50`, `0x080301d4`-`0x080301de`): 0 at start. Literal at `0x08073c9c` read from the image (the listing missed it).
- Mode 8's name: "DFM" (the name switch `0x08050d70`, 9 cases, case 8 `0x08050eae`-`0x08050ebe`; 5 is the FM/WFM case, 7 the data case named from ts+0x131). What DFM is: not read (the DMR option: inference).
- So exp 3 bit 3 is high in DFM, receive and keyed, and low in every other mode, keyed or not, by mic, CAT or TUNE alike (none of them enters the choice). Sitting 1's 0 on 40 m FM by CAT matches.
- V3.7.2: its match of `0x240185c0` and F1 not read (budget). stock-377-4 found `0x0806cfc4` the same code as `0x0806e09c`; the frequency set was not compared.
- Ours: never sets `RFP_F_EXP3_BIT3` (`rfpath.c:120`-`:121`; callers pass 0, stock-377-4 § 2). That matches the stock in every mode but DFM. Change: none for the modes ours has; whether ours has a DFM or DMR mode: not checked. If one is added, it passes `RFP_F_EXP3_BIT3` in receive and TX.
- Keyed read to confirm (stock): exp 3 bit 3 on 40 m USB by mic and by CAT, keyed: 0; in DFM (receive is enough): 1.

## 2. Exp 0 bit 3: owners of the clearers found, not settled (V3.7.2)
- The eight `movs r0, #2; bl 0x0806d21c` sites and their functions: `0x0802fd6c` in `0x0802fd20`; `0x08051b52` in `0x08051942`; `0x080526bc` and `0x08052716` in `0x0805242c`; `0x08056320` in `0x0805624c`; `0x0806d280` in `0x0806d250`; `0x0806d332` in `0x0806d32c`; `0x0806d3c8` in `0x0806d374` (the ts+0x5d7 loop, `hardware-reference.md:464`). The graph gives `0x0802fd20` and `0x08051942` no callers (not read why).
- Which runs at an FM key-up or unkey, per key source: not read (budget). So the two readings (FM CAT low, mic high) are not reconciled. Ours: unchanged, `Pmr171Expander_SpeakerAmp` sets it once and never clears it except at power-off (`pmr171_expander_glue.c:259`-`:263`, `:287`; called from `ui_driver.c:3384`).

## 3. Mic/Line Select (partial)
- New: V3.7.7 mode 7's name is chosen from ts+0x131, Mic/Line's byte (`0x08050e92`-`0x08050eac`; one value gives "FT8"; the value-to-name map not read). The codec value it writes: none traced (stock-377-5 § 2 stands). Ours: as stock-377-5 § 2.

## 4. The loader's range rule: not read (budget)

## Checks
No code changed: no build, no host test. Nothing under `vendor/` or `swd/` committed.

## Left
- Item 2: read `0x0805242c`, `0x0805624c`, `0x0806d250`, `0x0806d32c` and their callers for a key-up or mode tie; then the 8 Dec mic reading against sitting 1's CAT one.
- V3.7.2's F1 and `0x240185c0` matches; what DFM is and whether ours needs it.
- Item 3's ts+0x131 value-to-name map in mode 7; item 4, the loader (`STOCK_ANA_PART=boot`).
- Next: item 2's four functions in V3.7.2.
