# cat-parity: every stock CAT command against ours (static)

Brief `docs/briefs/cat-parity.md`, 10 Dec 2026 UTC. Main `652a19b5`, fork `71379178` (read only). Stock: the V3.7.2 image (SWD backup from 0x20000), dispatcher `0x08057b28`, jump table at `0x08057b4a` (`tools/stock-ana.sh cases`, 104 entries); `ts` = `0x2405d3a0`, d0 = first data byte (corrected 23 Dec 2026: the backup is V3.7.2). Ours: `cat_dispatch.c` (cd), `pmr171_cat_glue.c` (glue). No device, no build, no code changed. Earlier traces: cat-trace, cat-fix, bw-cat-trace, cw-cat, settings-trace-3, hamlib-check.

## Commands the stock answers
| cmd | stock | ours |
|---|---|---|
| 00, 07 | key / unkey, reply 07 00 / 07 01 | same; keys through `glue_set_ptt` (glue:262) |
| 01, 06, 2B, 38, 3A-3F, 46-48, 4A-4F, 5A-5F, 68, 6A-FF | echo (no handler; table cases 2, 8, 43, 56, 58-63, 70-79, 90-95) | same: echo (cd:209, cd:412) |
| 02-05 | 02 d0 0/1/2 run handlers 3/4/5; 03 (and 07 d0 1 with `ts+0x64` = 1) opens the RADIO app `0x080579ac` (broadcast FM, radio-trace); 04 replies cmd 02 with its frequency | 03 echoes only; 04, 05 no reply (cd:225-227): missing |
| 08, 1C, 1D, 27, 29, 2F-37, 40, 41, 44, 53, 66, 67 | CW speed; split; band; device type; RIT; CW panel; channel write, read, summary; model id; id + tick; model set | same (cd:228, 255-266, 311, 340-405; glue:498, cwpanel); 1C and 1D refused in TX (glue:287, 642); 67 changes the reported byte only; 33 RAM only |
| 09 | VFO A and B, echo | same; in TX the new dial goes through the policy (radio_management.c:1135, 1275) |
| 0A | modes, echo | same; ignored in TX; 5 WFM, 8, 9 dropped (cat-modes) |
| 0B | 24-byte status | same layout; d11 VFO fixed (glue:557); filter, span, volts, UTC, meters sent as 0 (glue:559-560): **different** |
| 0C | calls `0x0806d374(0)` whatever d0, echo; what that routine does is not known (hardware-reference.md:464 calls it a loop on `ts+0x5d7`) | echo; `power_off` NULL on the radio (glue:688): nothing happens |
| 0D, 0E, 0F, 11-17, 1E-20 | one panel value each, echo | same through rxpanel / mic (glue:486-503) |
| 10, 23, 24 | compression; reference level, spectrum speed (0x2E bytes 3, 15, 16) | set nothing (glue:447-450): missing |
| 18, 19, 1A | filter path direct set `0x0805143c` (bw-cat-trace); NR, NB on/off via `0x08054b30`, `0x08050bdc` (medium) | `CAT_FILTER`, `CAT_NR`, `CAT_NB` reach no glue case: missing |
| 1B | VFO select, echo (handler `0x08057ff0` not read) | 0 A, 1 B; d0 2 (A=B in cd:250's comment) selects A: different |
| 21 | tuner: d0 0-1 `0x0805d29c` (short TUNE: stored match or bypass), d0 2+ `0x08057618` (long TUNE, a tune that keys TX; tuner.md) | level(CAT_ATU), no glue case: missing |
| 22 | span: stores 5 - d0 at `+0xbfd`, redraws | magnify d0 (glue:515; cat-spectrum kept the wire code) |
| 25, 42, 43, 45, 49, 50, 51, 65 | 25: tests d0 3, calls `0x08050af4`, `0x0803e2e8`, `0x0803ed44`. 42: when d0 differs from `ts+0x22b`, the AF key's long-press handler `0x08055c68` (hold-trace). 43: `0x08055e70`. 45: d0 clamped 0-7 to a struct +0x23, then the RF path table reader `0x0806b7f8` (spi4-pll). 49: d0 to `0x080560f8`, d1-d2 (u16) clamped 1-1000, d3 a flag. 50, 51: data and length to `0x0804964c` (reply mode by its result), `0x08049404` (echo). 65: `ts+0x5a` = (d0 != 0). What each means: not known | 50 no reply, the rest echo only |
| 26 | three clamped bytes to `ts+0x22c`, `+0x23c`, `+0x230` (0x2E bytes 17-19; CTCSS by cd:306's reading; `+0x230` is L-Voice, the FM tone burst: settings-trace-2) | packed to level(CAT_CTCSS), no glue case: missing |
| 28, 2C | power by range, range step | different scale: onto UHSDR's levels, never past FULL (glue:504-526); range RAM only |
| 2A | XIT `ts+6` | nothing (UHSDR has no XIT, glue:450): missing |
| 2D | meters, 2 bytes | replies from 0x0B d22-23 (cd:320), so 0 but the TX bit; glue:685 still says "no reply" |
| 2E | 30 parameter bytes | same order; CMP and bytes 14-20 sent as 0 (cw-cat) |
| 39 | spectrum, 512 bytes | same, with a CRC (PanCAT wants one) |
| 52 | clock set (reads the RTC, clamps year 0-99, month 1-12, ...; PanCAT's time sync) | echo only: missing |
| 54 | region query / set 0-4 | sets our Region (TX policy), refuses 4, never in TX (glue:664): different |
| 55-59, 60-64 | calibration get / set | same layout; id 1 is UHSDR's power factor, ids 2-10 RAM only, used by nothing (glue:431) |
| 7E | echo (default) | dropped, no reply (cd:201): different, harmless |

## Gaps, by what a user notices first
1. Meters and status: 0x0B d15-23 and 0x2D carry no S-meter, power, SWR, filter, span, voltage or UTC, so PanCAT and logging programs show S0 and a blank clock (glue:559-560). Small for filter, span, UTC and volts; medium for meters (the stock's scale is not traced).
2. PanCAT's controls that do nothing: 0x18 filter, 0x19 NR, 0x1A NB, 0x26 tones, 0x10 compression, 0x23-0x24 spectrum, 0x52 clock (hamlib-check lists PanCAT sending 18, 19, 1A, 21, 52). Small each, through UHSDR's own setters as rxpanel does.
3. 0x21 tuner from a laptop: medium; it keys TX, so through `pmr171_tuner_glue` (minimal power, ends on the SWR trip), never the stock's skipped trip.
4. Hamlib: every row of `make -C firmware hamlib` passes on the host (hamlib-check; the 6 answers it marks as differing from the radio are in its evidence); its split frame (07 1C) is Hamlib's own bug. 0x0C power off does nothing: small once a power-down entry is exported from ui_driver.c.
5. 0x1B d0 2 (A=B): small. 0x2A XIT: medium (keep-audit item 5). 0x02-0x05 broadcast FM: small if our RADIO app exists (not checked).
6. Stock's PC programs: 0x25, 0x42, 0x43, 0x45, 0x49, 0x50, 0x51, 0x65 are not known; a stock-ana trace job of about 30 calls, from the addresses above.

## Ours only
The open protocol (`C3 5A` frames) and KISS share the CAT ports (`docs/protocol.md` §1); ours keeps one parser per link and answers on the frame's own link; frames split across USB packets are kept (cat_proto.h).

## Commands that key the radio or change TX limits
- 00, 07: `RadioManagement_Request_TxOn` and the refusal chain with the policy at key-up (radio_management.c:2057, 1445): every TX rule applies. CAT has no control grant (the open protocol's §2.3 prompt): any link's CAT can key, as the stock.
- 09 in TX: the policy's frequency check and its per-pass re-check (radio_management.c:1135, 1268-1275). 0A, 1B, 1C, 1D, 54: refused in TX.
- 54 changes the Region, so the TX range when it is Regional (glue:664-670): no prompt, outside TX only.
- 28, 2C, 55-56 (id 1): power within UHSDR's levels and the calibration menu's clamp (glue:431-439, 504-526); none keys or skips a protection.
- 21 (stock tune) and 2A (XIT) would; ours does nothing with either today.
