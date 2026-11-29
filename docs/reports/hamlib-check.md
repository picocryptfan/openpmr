# hamlib-check: our CAT against Hamlib's PMR-171 driver and PanCAT, on the host

Branch `hamlib-check`. Brief `docs/briefs/hamlib-check.md`. Hamlib 4.7.2 (driver 20250611.0) installed; master and 4.7.2 driver source and PanCAT 1.15/1.16 read in /tmp, none committed.

## Commits
- a73c673: `tools/catsim/` (harness, stub bound, `hamlib.sh`), `make -C firmware hamlib`, `t_pancat` and `t_hamlib` in `test/test_cat.c`. No change to `firmware/cat`: no mismatch had the stock on Hamlib's side (below). New tests passed at once; nothing failed before a fix.
- Docs commit: this report, the README note.

## rigctl -m 40001 (33 rows, all pass: the harness events show what reached the radio)
| rows | command | frame (cmd data) | result |
|---|---|---|---|
| 8 | F 100000, 1840000, 14074000, 56000000, 98000000, 145000000, 433000000, 470000000; f | 09 A BE, B BE | set; f answers match |
| 8 | M USB LSB CWR CW AM WFM FM PKTUSB 0; m | 0a 00-07 ff | set; m matches |
| 5 | M RTTY PKTLSB FM-D PSK PSKR 0; m | 0a ff ff | no table entry, sent as 0xFF; radio keeps USB; m answers from Hamlib's cache |
| 4 | F 14074000 T 1 / T 0 / F 160000000 T 1 / T 0; t | 07 00, 07 01 | keyed at 14.074 MHz; refused outside the bound (txp_check); t says 1 there (cache) |
| 4 | S 1 VFOB, S 0 VFOA, I 14080000, X LSB 0 | 07 1c; 09 A, B=14080000; 0a ff 01 | split never reaches the radio (below); I and X set VFO B |
| 2 | V VFOB v, V VFOA v | 1b 01; none | B set, v says VFOB (cache); V VFOA is skipped (d11, below) |
| 2 | set_powerstat 1, 0 | 0c 01, 0c 00 | echo; power_off hook |
Evidence per row (rigctl -vvvvv, harness events, `table.tsv`): /tmp/hamlib-check-log/run3-40001 and run3-40002.

## What Hamlib expects that ours (and, as far as traced, the stock) doesn't do: for the owner
1. 0x0B d11: Hamlib (its comment: "according to protocol doc, reply[17] is A/B") and PanCAT read it as VFO A/B. Ours sends on-channel, a guess for the stock's 0x0804ec90. So Hamlib always reads VFO A and skips `V VFOA` after `V VFOB`, leaving the radio on B (row vfo-A-known). Next: trace 0x0804ec90; if it is the A/B select, fill d11 from the VFO. High confidence on the clients, unknown on the stock.
2. Hamlib's set_split_vfo sends 0x07 with data 0x1C (a PTT frame) instead of 0x1C 01. The stock remap gives it no handler: no reply, no key, no split; Hamlib waits out its read and keeps split in its cache. A Hamlib bug (upstream report is the owner's call). `t_pancat` checks it never keys.
3. Mode 0xFF: the driver's table has 8 modes (USB, LSB, CWR, CW, AM, WFM, FM, PKTUSB = DIGI); RTTY, PKTLSB, FM-D, PSK, PSKR go out as 0xFF, and a fresh rigctl sends the other VFO's mode as 0xFF (cache miss). Ours hands 0xFF to `set_mode`; the radio backend must ignore values above 9 (the harness does; the fork's hook not checked here). Stock's handling not traced.
4. Hamlib 4.7.2: get_mode, get_vfo and get_ptt answered from its cache in 7 rows; get_freq waits out a 40-byte read five times (about 1 s) and then decodes our 32 bytes. Issue 2059 (coordinator): no row failed from the length bug alone, as ours sends LEN 0x1B; the 3.7.6 frames there are 34 bytes, ours 32, so the stock 0x0B length on 3.7.6 is worth a device check (guess: a newer firmware's longer status). Master's parser (7b71d0d27) passes our frames: `t_hamlib` follows its decode (LEN >= 15, total 5+LEN, CRC over LEN-1 bytes, d0 PTT, d1-2 modes, d3-10 BE, d11) and its fixed reads (0x09 16 bytes, 0x07 9).

## PanCAT 1.15/1.16 frames (`t_pancat`: every reply passes its framing, none keys TX)
| frame | when | what it reads / ours |
|---|---|---|
| 0b | every 490 ms, on sync | needs 24 data bytes; CRC (LEN 3-255, over LEN..data); d0 TX, d1-2 modes, d3-10 A/B BE, d11 A/B, d16 span, d18-20 UTC, d21 bit 1 GPS / 2 LoRa / 3 compass, d22 S, d23 & 0x3F. Ours passes; d11 as item 1 |
| 39 | at connect, then polled (gap 120 ms, kick 150 ms) | A5x4 + 516: 2 lead, 512 bins, 2 CRC; ours sends nothing yet |
| 09, 0a, 1b, 1c | tuning (gap 120 ms), mode, A/B, split | echo |
| 22 span | control | wire = 5 - UI code (the author: the radio reverses the manual's order). Ours passes the wire code unchanged, as the stock |
| 0d 13 14 15 16 17 18 19 1a 31 | AF (1.16: 0-30, ours clamps 0-30), RF, IF, SQL, AGC, preamp, filter, NR, NB, tone | level hook, echo |
| 2f 30 34 35 | CW key mode, sidetone volume, practice, speed | no handler: echo only (ours; the stock table per cat-trace) |
| 52 yy mo dd hh mm ss | clock sync | echo only, no clock set |
| 21 0/1/2 | tuner off/on/scan: TX side | level(CAT_ATU) only |
| 2c 0/1 | TX power: TX side | level(CAT_HPOWER) only |
| 07 01 x5 | at disconnect (60 ms; 1.16 100 ms) | unkey; PanCAT never sends key-down |
For `docs/briefs/cat-spectrum.md`: send A5 A5 A5 A5, 0x00, 0x39, 512 bins, CRC high, low: CRC-16/CCITT-FALSE over the 514 bytes from the 0x00. PanCAT enforces the CRC once one frame passes and turns it off after 6 failures, so a CRC is safer than random tail bytes; cat-trace's stock frame (0x204 bytes, no CRC) and the author's 3.7.2 note (with CRC) disagree. `cat_proto.h`'s spectrum note (7E sync, 160/80 bytes) is out of date against both. 48 kHz span: 12 kHz offset and DC spike (author). `usb-diagnostic.html` (read only): opens the serial port and the USB audio input (2 channels asked) and tells audio from I/Q.

## Q900 (40002)
The same 33 rows send the same frames as 40001 and pass. The driver sources read differ in names and spacing only. Nothing for the model tables from this run.

## Defaults chosen
Stub bound 1.8-29.7, 50-54, 144-148, 420-450 MHz; harness d11 0 (our encoder); harness ignores modes above 9; logs under a new mktemp folder (`OUT=` overrides).

## Checks (on the final commit)
- `make -C firmware check test`: all suites pass (si5351, flash store skipped: no fork). `make -C firmware hamlib`: 33/33. Q900 run: 33/33.

## A device run would confirm
1. WSJT-X with model 40001 reads and sets the frequency and keys through the TX policy.
2. PanCAT in Chrome draws the spectrum and tunes.
3. What 0x0B d11 holds on VFO B, and the 0x0B length on 3.7.6.

Next: coordinator merges; then trace 0x0804ec90 (item 1).
