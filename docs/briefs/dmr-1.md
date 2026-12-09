# dmr-1: DMR on OpenPMR, the module and the plan

Agent: pmr171-dev, Opus xhigh (design). Call budget 70, hard: 45 for reading and tracing, 25 for writing, the doc commits and the report. Read only for code: no code changes, no builds, no device, no `openocd`, no USB serial port. Never guess (a hard rule since 8 Dec 2026): what you can't check, say is not known and what would settle it. Written 9 Dec 2026 by the coordinator, after 11:19 UTC.

## Why
The owner, 9 Dec 2026: "Can you have an agent start dmr?" The goal (`CLAUDE.md`): every ham protocol and feature on this radio plus a phone or laptop, fully controlled from either. DMR is roadmap item 71 and app series item 9 (`docs/briefs/app-series.md`: "as the stock, behind the module check").

## Known so far (read these first, by search and ranges)
- `docs/reports/dmr-trace.md` (52 lines, read it whole): the stock's DMR stack is an AT-style command server ("+ZONE", "+CH", "+RXFREQ" ...), replies by polled printf on USART1, a parser over a 256-byte ring nothing seems to fill.
- `docs/hardware-reference.md` "DMR voice" and "DMR module, fitted on this unit": a shielded module with an LQFP-64 "SCT3258TD", a TI "AIC3204" codec, a BK4819, its own oscillators, u.FL "RX" in and a u.FL lead to `P3` "DMR TX". Detected on PI9 at boot.
- `docs/hardware-unknowns.md` rows 10, 16, 28, 38, 41; `docs/coverage.md` DMR row; `docs/roadmap.md` item 71.
- Public, found by the coordinator (third-party documents: download to `$CLAUDE_JOB_DIR/tmp/dmr-docs/`, a folder of their own, read with `pdftotext`, never commit them or quote passages): the SCT3258 datasheet https://cdn.hackaday.io/files/1642237026116832/SCT3258_datasheet_v2_0.pdf and the CT3258 documents from the same Hackaday project (https://hackaday.io/project/164223-retevis-rt40-reverse-engineering: `CT3258_datasheet.pdf`, `CT3258_Packet_Interface.pdf`, `CT3258_Analog_Setup.pdf` if they're listed there). From the search summary: a DMR Tier 1/2 and dPMR baseband (ETSI TS 102 361) with a built-in AMBE+2 vocoder, an 8-bit host port (HPI), two serial ports for a codec and a vocoder, layers 1-3 on chip. Check each of these against the documents.

## What to find (stock by `tools/stock-ana.sh` with `STOCK_ANA_DIR=$CLAUDE_JOB_DIR/tmp/dmr-ana`)
1. How the main MCU and the module talk: which port or bus (USART1 as dmr-trace says, another UART, or the SCT3258's HPI on GPIOs), pins, baud, framing, who starts each exchange, and the full command and reply set the stock uses, in a table: name, direction, fields, what it sets (frequency, colour code, time slot, talk group, contact, call type, power, PTT, encryption, RX status, SMS). Mark each high, medium or low.
2. The module's audio and RF: where its audio meets the main board (PB9/PB12, the speaker, the mic), how its "DMR TX" output reaches the filters and PA (`P3`, expander bits, the TX range, the watt limit), and what the main board switches at a DMR key-up.
3. The stock's DMR settings and stores: channel fields, contacts, zones, talk groups, where they live (sector 14), and the stock's DMR screens.
4. What our firmware would have to do, against what the module does on its own.

## Write
- `docs/dmr-design.md` (new, at most 120 lines): what DMR on OpenPMR does at first (from the stock, plus control from the phone or laptop over the link protocol), the parts (a `firmware/dmr/` protocol module with host tests, the glue to the port, the DMR tile in the app series, channel and contact records, the link protocol messages), how TX holds every protection and the TX range, then a job list in order with sizes and which jobs need the owner at the radio (a stock sitting with the module on: the port traffic, PI9, the audio pins). dPMR and the other digital voice modes in item 71: a line each on what the module offers.
- `docs/hardware-unknowns.md`: each DMR row updated with what you found and how the rest gets found; new rows for new unknowns.
- `docs/coverage.md` DMR row and `docs/roadmap.md` item 71: one line each pointing to the design.
Own words only: no copied stock code or third-party text. No legal commentary. Canadian spelling.

## Leave alone
Code, `STATUS.md`, `README.md`, `CHANGELOG.md`, `docs/public/`, `uhsdr/`, `vendor/`, `swd/`. Scratch under `$CLAUDE_JOB_DIR/tmp/dmr-*`.

## Report
Worktree `/home/user/Work/pmr171-wt/dmr`, branch `dmr` (main only). Commit each doc and push the branch. `docs/reports/dmr-1.md`, at most 30 lines: what was found with confidence, the design's job list, what needs the owner, what is not known. Hand back at most 4 lines.
