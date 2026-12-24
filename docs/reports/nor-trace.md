# nor-trace: why the SPI NOR read got only zeros

Brief `~/.local/state/openpmr/briefs/nor-trace.md` (21 Dec 2026). No radio; from the record `swd/runs/20261221T170730Z-nor-read.txt` (local), the image `sitting-cw` (5c2ec4a2, its NOR glue identical to `sitting-22dec` 0913646b and to master 68c7a0ff) and run.py on master 68c7a0ff. Branch `nor-read-fix`, report only: run.py is not wrong, so no code change.

## Cause

Measured: every read command returned 00, at two speeds, with no failed transfer (8 Dec 05:47 UTC and 21 Dec; `docs/hardware-unknowns.md` row 58). The image's transfers ran and completed full duplex, with clock, pins and select as the stock sets them. Nothing drives the data-in line PI2 while PG3 is low, so its pull-down reads 00.

Inferred, not measured: no NOR chip is fitted on the test radio. The footprint U23 (8 pads, centre pad, WSON-style) is empty in the 28 Nov photos, which the owner confirmed on 21 Dec are of the test radio, and it is empty in both Feb 2026 photo sets (other units).

Not known: the cause of the zeros. No photo shows U23's traces to PG3 or PI2, so that U23 is the NOR's footprint is not known, and a fitted chip with no power, or a held-low line, is not ruled out. A continuity check from U23's pins to PG3 and PI2, or a stock sitting that reads a NOR ID, would settle it.

## What the read needs, item by item

Who reads: the image, not run.py. `Pmr171Nor_Poll` runs in the main loop (`uhsdr/mchf-eclipse/drivers/pmr171/pmr171_cat_glue.c:1056`); run.py only reads `pmr171_nor` in RAM and, once a size is known, writes its two request words (`tools/swd/run.py:599`, checked by `check_nor_ops` at 559). With size 0 it wrote nothing (record: "no size known: nothing dumped").

| Need | Where | Record (21 Dec) | Known? |
|---|---|---|---|
| SPI2 clock | `basesw/ovi40-h7/Src/spi.c:174` `__HAL_RCC_SPI2_CLK_ENABLE`; kernel clock PLL3 `Src/main.c:345` | the panel draws on SPI2; CFG1/CFG2 read non-zero | yes, on |
| Pins | `spi.c:179-183`: PI1/PI2/PI3 AF5, pull-down (as the stock, board-io) | PI1, PI2, PI3 alternate AF5 pull-down | yes |
| Select | PG3 output; low only in `Pmr171Nor_Xfer` (`pmr171_nor_glue.c:109`, high at 114); PB13 and PD6 raised first | PG3 output, level 1 at rest; PB13, PD6 high | yes |
| Other selects | PD7 (panel) checked high by `Pmr171Nor_BusCheck` (glue 46), else rc -23 | rc 0, so PD7 was high during the frames | yes |
| Duplex | the panel DMA sets CFG2 COMM to transmit-only for a run (`ui_lcd_hy28.c:1041`) and restores it in `Pmr171Dma_Finish` (1057), reached through `UiLcdHy28_Pmr171_SpiIdle` before each frame | CFG2 0xc4420000 (COMM 01, a run in flight) before the frames; rc 0 after | yes: HAL V1.2.0's TransmitReceive loops until every byte is received or 10 ms pass; with the receiver off it would return -25, so all bytes came in |
| Rate | /4 (stock) and /256, per frame (glue 136-137, 163) | 00 at both | yes |
| Deep power-down | AB, then 1 ms, then 90, 05, 03 (glue 159-170) | 00 after AB too | ruled out for a chip that sees the select |
| Chip power, reset, HOLD, WP | no pin in the stock's driver (`nor-flash.md` Part 3); board traces not known | - | not known |
| Halt state | run.py never halts: its sessions are `init`, `mdw`, `shutdown` (record) | the probe ran on its own, 1 try, rc -4 (`NORFLASH_E_NOCHIP`, all 00) | yes, not a factor |

Mode: the HAL init says mode 3 (`spi.c` hspi2 Init), but the CFG2 read shows CPOL 0, CPHA 0, mode 0, as the stock; a 25-series chip answers in mode 0 or 3.

## Side finding, image only (not fixed: the brief covers run.py)

`Pmr171Nor_Snapshot` saves CFG1 at its start (glue 150) and writes it back at its end (glue 181). On 21 Dec that saved value was 0x00008007, taken while a pixel run was in flight, so TXDMAEN (bit 15) is put back on after `Pmr171Dma_Finish` cleared it. DMA1 stream 4 is off then, so it may be harmless; what it does on the radio is not known. Fix: restore only the MBR field. Next review's call.

## Next radio step (only for a unit with a body fitted at U23)

NOR work on the test radio stops here. Reasoning: the zeros plus the empty U23 point to no chip, which is inferred (see Cause). For a unit that has the chip: an image change (fork) adds a third snapshot pass with PI2 set to pull-up (GPIOI PUPDR, put back after), then `nor-read` again. Passing: a JEDEC ID other than 00 00 00 and FF FF FF, size above 0, rc 0, and a dump with its SHA-256. FF at pull-up would mean the line is undriven (select or chip power); 00 would mean something holds it low.

## Checks

None run: no code changed (report only). Commit: this file's commit on `nor-read-fix`.
