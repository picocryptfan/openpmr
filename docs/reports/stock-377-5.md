# stock-377-5: region byte, Mic/Line Select, CAT 0x25 and 0x45 (10 Dec 2026)
Brief `docs/briefs/stock-377-5.md`. Static only: no device, SWD, serial port or build. V3.7.2 (the SWD backup's app) and V3.7.7 (`FW-NEW.bin`), both at `0x08020000` through `tools/stock-ana.sh` (`listing`, `cases`, `who`); listings in scratch, deleted at the end. V3.7.2 addresses unless marked V3.7.7. ts is `0x2405d3a0` on V3.7.2 (read from the literals at each site), `0x2403e7a0` on V3.7.7. No unit values. Inferences are marked.

## 1. Region byte ts+0x5bd (V3.7.7 ts+0x5b9) (high unless marked)
| Value | Name (table `0x080e619c`, 8-byte rows: band list in RAM, name) | Ours: `pmr171_region` through `Pmr171EepromCal_Plan` (`pmr171_eepromcal_glue.c:229`-`:239`) |
|---|---|---|
| 0 | ALL (list `0x240004c0`) | `TXP_REGION_NONE` and any unknown value → `EEPROMCAL_PLAN_ALL` (0) |
| 1 | ITU_R1 (`0x24000478`) | `TXP_REGION_ITU1` → `EEPROMCAL_PLAN_ITU1` (1) |
| 2 | ITU_R2 (`0x24000430`) | `TXP_REGION_ITU2`, `_CANADA`, `_US` → `EEPROMCAL_PLAN_ITU2` (2) |
| 3 | ITU_R3 (`0x240003e8`); the default | `TXP_REGION_ITU3` → `EEPROMCAL_PLAN_ITU3` (3) |
| 4 | AIR (`0x24000508`) | none: ours has no AIR plan (`eepromcal.h:158`) |
- Writers: the defaults `0x08095580` (3; V3.7.7 `0x08095ffa`); menu item 248 (`cases 0x08040280`: `0x08043abc`; V3.7.7 `cases 0x08040c44`: `0x080441fa`), the editor `0x0803f878` over 0 to count - 1, count 5 at `0x080e6198`, the name drawn from the row (`0x08043ade`-`0x08043af0`); CAT 0x54 (`0x08058948`-`0x0805895c`: with ts+0x51a set, ts+0x51b clamped 0-4 by `0x0804d6d2`; unset, replies with the byte, `0x0805893e`; V3.7.7 `0x08058ce2`); start-up path `0x0804a274`-`0x0804a29a` forces 0 (ALL) when ts+0x5a2 is 3 or 5 (V3.7.7 `0x0804a83a`-`0x0804a858` reads +0x59e, id 63 per stock-377-4; the compare with 5 seen there, with 3 not re-read). Each writer then stores the row's list pointer in `0x240003e4`: the band list the band index walks.
- Readers: 59 sites in V3.7.2 (`grep '#0x5bd]'`); read here only the list picks above, the CAT reply and V3.7.7 `0x08050298` (branch X, vu-exp2). The other sites (`0x08045ae4`-`0x08045cbc`, `0x08046ea4`, `0x080510e4`, `0x080525xx`, `0x080911f4`, ...): not read.
- For the vu-exp2 follow-up: ours' plan numbers equal the stock's region values 0-3, and the band index ours passes already comes from that plan (`Pmr171EepromCal_BandIndex`). So `txsw_exp2_stock`'s region can be `Pmr171EepromCal_Plan()` in place of `TXSW_REGION_NONE` (fork `pmr171_txswitch_glue.c:40`): branch X's index 14-15 then decodes as the stock does (true only for ALL, since ours never has AIR). Inference: ours' NONE → ALL matches the stock only if ours' NONE should behave like ALL; the owner's region rules decide that, not this read.

## 2. Mic/Line Select is item 22, not 58 (high)
- Correction to stock-377-4 § 4: the descriptors are UHSDR's `MenuDescriptor` (menu id and kind, number, id, then the label), so each label follows its number. `0x0811939c`'s 0x3a belongs to "Spectrum Type" (next word); "Mic/Line Select" is number 0x16 (22). V3.7.2's case 58 `0x080418bc` is Spectrum Type (§ 3).
- V3.7.7 case 22 `0x08041756`: byte ts+0x131 (`0x2403e8d1`), editor 0-3; names by value (tbb at `0x08041774`): 0 MIC, 1 DIGITAL, 2 DIG I/Q, 3 CODEC. On a change, unless ts+0xb3 is 2 (CW in UHSDR's numbering: inference), it calls `0x08050caa`, an empty function (`bx lr`). V3.7.2 has no "Mic/Line" string; its case 22 `0x08040de0` edits the same byte over 0-6 with five names (not read).
- Readers (V3.7.7, 58 sites with the ts literal): ts+0x138 + source is a gain per source (`0x0804181c`, `0x08041874` → `0x080360d0`), as UHSDR's `tx_gain[tx_audio_source]` (inference from the layout). The keying code saves the byte to `0x240003e1` and forces 0, or 1 when `0x24018644`+0x2e4 is set, for the key-up (`0x08047c1a`-`0x08047c7c`), restoring it after (`0x08047d2e`-`0x08047d8e`): read in part, its conditions not settled. Value 3 is tested at `0x0806bea2` and `0x0806bf24` (a step skipped) and in display code `0x08050e94`-`0x08050f76`: what CODEC selects is not known. No codec register, GPIO or expander write was traced to the byte.
- Ours: the same choice, UHSDR's `ts.tx_audio_source` 0-4: MIC, LINE-L, LINE-R, DIG, DIG I/Q (`uhsdr_board.h:101`-`:106`), set by the settings row `ST_R_MIC_SRC` (`settings.h:77`; `pmr171_uiapps_glue.c:871`-`:873`) and `UiAction_ChangeAudioSource` (`ui_driver.c:7020`); `MENU_MIC_LINE_MODE` has no case in the fork's `ui_menu.c`. Numbers differ: stock 1 = ours 3, stock 2 = ours 4; stock CODEC has no match; ours' LINE-L/R none in the stock. Change: a value map wherever a stock setting or CAT value is imported (none found; not searched in full), and CODEC once its meaning is read.

## 3. CAT 0x25 sets Spectrum Type (high)
- Menu item 58 `0x080418bc` (V3.7.7 `0x080421ac`, same shape): getter `0x08050b10` (ts+0x1e2 bits 7-8), editor 0-3, names by value: 0 OFF, 1 WFALL, 2 SCOPE, 3 BOTH, setter `0x08050af4`, then `0x0803e2e8`. These are UHSDR's `SpectrumMode_t` values (BLANK, WATERFALL, SCOPE, DUAL; `ui_driver.h:166`-`:169`).
- CAT 0x25 `0x080582ee`-`0x08058316`: the same setter with 3 - d0, so 0 BOTH, 1 SCOPE, 2 WATERFALL, 3 OFF (d0 3 takes a branch that passes 0, the same result). Correction to `cat-unknown.md`: d0 3 is not a no-op. Above 3, 3 - d0 wraps to a byte and the setter ORs it at bit 7 unmasked, setting ts+0x1e2 bits 9-14 as well.
- Ours: echo only (`firmware/cat/cat_dispatch.c:432`). Change: a hook setting ours' spectrum mode to 3 - d0 for d0 0-3 (ignore above 3, not the stock's stray bits), then the echo; a test per value.

## 4. CAT 0x45: R0 bits 14-16 of the receive LO (medium)
- The field obj `0x2405d208`+0x23 is read once, into R0 as `+0x23 << 14` (`0x0806b8cc`-`0x0806b8d4`, with 0x3400 and 0x20000), and written by CAT 0x45 (`0x08058802`) and to 0 at start-up (`spi4-pll.md:14`). No menu writer found (scan: `#0x23]` stores with the object's literal in the 10 lines before; other store forms not scanned).
- What bits 14-16 select: not known while the chip is unknown (`hardware-reference.md:214`). Ours writes them as 0 (`firmware/spipll/spipll.c:129`-`:130`) and echoes 0x45. Change, once known: a 3-bit field in spipll's R0 and a CAT hook that sets it and re-tunes.

## 5. Docs
- `docs/stock-firmware.md`: CAT 0x25 settled and the region row's byte and writers added, one line each. Out of date, not changed here: stock-377-4 § 4 (item 58), `cat-unknown.md` row 0x25 (meaning and d0 3).

## Left
- Item 4, the stock loader's range rule: not read (budget). Region readers other than those named; V3.7.2 item 22's names; what Mic/Line CODEC and the key-up source override do; V3.7.7's CAT 0x25 and 0x45 (V3.7.2 only here).
- Next: the loader (`STOCK_ANA_PART=boot`, its write path's checks), then `0x0806bea2`'s function for CODEC.
