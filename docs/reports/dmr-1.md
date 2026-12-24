# dmr-1: DMR on OpenPMR, the module and the plan

Brief `docs/briefs/dmr-1.md`. Static reading of the stock V3.7.2 app (SWD backup, `tools/stock-ana.sh` and small capstone scripts outside the repository) and the chip maker's public SCT3258 and CT3258 documents (read, not copied or committed) (corrected 23 Dec 2026: the backup is V3.7.2). No code, no build, no device. Design: `docs/dmr-design.md`.

## Found
- High: the module's chip is Wuxi Sicomm's SCT3258, a DMR and dPMR baseband with layers 1-3 and an AMBE+2 vocoder on chip; its host needs an 8-bit host port and must send 2048 bytes of boot code after every reset.
- High: the stock drives that port by bit-banging GPIOs, data PH12-PH9 (bits 7-4) and PC12-PC9 (bits 3-0), select PH15; it sends packets that start `84 A9 61` (the vendor's framing) through it. This corrects dmr-trace and apps-trace ("no bus") and row 29 (hw-static-2 missed the GPIOH-to-GPIOC step in the byte write and read).
- Medium-high: Motorola style, PI0 read/write, PG11 strobe. Medium: PH14 the chip's output status (polled, no interrupt found), PI10 its reset.
- High: the 2048-byte boot block at `0x080EBB98` is the same in every vendor update file on hand (PMR-171, Q900, TBR-119, stick original), so a host tool can find it in your own file by hash; the stock sends it in four forms (2-3 bytes changed), meaning not known.
- Medium: field ids from the CT3258 document fit the stock's packets (DMR call option 0x79, length 6).

## Design job list (`docs/dmr-design.md`)
1 `dmr-proto`, 2 `dmr-static-2`, 3 `dmr-bootblock` (no device); 4 `dmr-sitting` (the owner: stock with the module on, receive only); 5 `dmr-hpi`; 6 `dmr-rx` (the owner, a DMR signal); 7 `dmr-app`; 8 `dmr-tx-sitting` and 9 `dmr-tx` (the owner, each key-up); 10 `dmr-sms`.

## Needs the owner
- Job 4: the flash OK and a tested restore for a stock sitting with the module on; a DMR signal nearby if there is one. Jobs 8-9: there for each key-up.

## Not known
- What PF10, PC7, PG6 and PG7 do at module start-up; the HPI poll rate; the four boot forms (row 56).
- Who sets the module's frequency and TX power: the SCT3258 or the main MCU (row 57); how `P3` reaches the filters and PA and what the stock switches at a DMR key-up (row 10); the audio path and PB9/PB12 (row 38).
- Which fields the stock sends and in what order: its field wrappers weren't decoded (job 2).

## Commits and checks
- `74efd48d` brief, `docs/dmr-design.md`, this report; `27e0f7c5` unknowns rows 10, 16, 28, 29, 38, 41, new 55-57, the coverage DMR row, roadmap item 71. Docs only on branch `dmr`; no code changed, so no tests run.
- Scratch kept for job 2: `$CLAUDE_JOB_DIR/tmp/dmr-ana` (stock image copy and cache), `dmr-docs` (the maker's PDFs), `dmr-scripts` (a call-site scanner); none in any repository.

## Docs now out of date (not edited: outside the brief's list)
- `docs/hardware-reference.md` DMR voice lines and the PC9-PC12/PH9-PH12 bus line; `docs/pin-map.md` rows PC9-PC12, PH9-PH12, PH14, PH15, PI0, PI10, PF10, PG11; `docs/reports/dmr-trace.md` and `apps-trace.md` "bus: none"; `docs/hardware-unknowns.md` has two rows numbered 46.

Next: job 1 `dmr-proto` and job 2 `dmr-static-2` can start now, in parallel.
