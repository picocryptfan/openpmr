# remote-ctl-plan: every Hamlib, CAT and link control, how each is checked

One list of every control the radio takes over USB, for the remote-operation work before the coordinator's own TX tests (21 Dec 2026). Sources: Hamlib `~/Work/hamlib` branch `pmr171-levels` (`rigs/guohetec/pmr171.c`, `guohetec.c`), `firmware/cat/cat_dispatch.c`, `docs/protocol.md` §3, `docs/reports/cat-parity.md`, `docs/reports/hamlib-check.md`, the radio-hamlib-1 review, and the usbctl runner (`tools/usbctl/usbctl.py` on branch `usb-run-2`, pull request #215, not on `master` yet; `docs/reports/usb-run.md` there).

Read-back columns: **CAT** a CAT read (0x0B status, 0x2D meters, 0x2E parameters, an echo); **probe** a symbol read by `tools/swd/run.py symbol` (ts.txrx_mode, dmod_mode, power_level, vfo_mem_mode, pmr171_pwr_range, pmr171_txlast, df.tune_new, swrm.fwd_pwr, pwmt.voltage); **link** STATE or SET_GET; **screen** the owner looks. Runner rows are usbctl's (R receive, L reliability, T keyed, X own TX); "hand" is radio-hamlib-1's one manual run; "gap" is no runner row.

## Receive-only rows

### 1. Hamlib (`rigctl -m 40001`)
| Control | Sent as | Read back | Runner | Pass |
|---|---|---|---|---|
| open | 0xF0 ("OPMR" + layout version) | driver sets tuner_bit | every rig row | open returns 0 |
| F / f | 0x09 A, B | f (0x0B), CAT 0x0B, probe dial | R1 | all three equal the set Hz |
| M / m | 0x0A | m, probe dmod_mode | R2 | the `CAT_READS` map (CW-L reads CW; WFM, PKT, DMR leave the mode) |
| V / v | 0x1B d0 0/1 | v (0x0B), probe vfo_mem_mode | R3 | v is the set VFO; the Hamlib gap R3 logs as known stays logged |
| S / s | 0x1C d0 0/1 | probe vfo_mem_mode (0x80 split) | R3 | probe agrees; `s` reads Hamlib's own cache (`pmr171_get_split_vfo`), so it proves nothing alone |
| L RFPOWER | 0x28 d0 0-100 | l RFPOWER, link STATE step, probe power_level | R10 | `cat_power_step`: 0.05 step 1, 0.5 step 12, 1.0 step 25 |
| l RAWSTR, STRENGTH | 0x2D d0 | CAT 0x2D (range only), screen S-meter (not read) | R10 | in range and steady; hand row 5 saw d0 18 clamped to 15: a finding to settle |
| l RFPOWER_METER, SWR | 0x2D | 0 in receive | R10 | 0 and 0 in receive; keyed values in section 4 |
| t | 0x0B | probe ts.txrx_mode | R1-R9 (every row's TX-off check) | 0 and probe 0 |
| u TUNER, tuner conf token | 0x0B d21 bit 6 (OpenPMR) or the user's conf | CAT 0x0B d21 bit 6 | R11 (needs tuner-bit firmware, #261) | u equals the radio's state; hand row 8 saw the runner's tuner_on read the opposite: open finding |
| G TOGGLE | caps list RIG_OP_TOGGLE, but the driver has no `vfo_op` | none | gap | what rigctl returns is not known: check on the host first |
| \set_powerstat | 0x0C | none | never (runner guard) | not run: the runner never sends 0x0C |

### 2. Stock CAT over USB (`firmware/cat/cat_dispatch.c`)
| Cmd | Control | Read back | Runner | Pass |
|---|---|---|---|---|
| 09 | VFO A and B Hz | 0x0B, link STATE, probe | R1 | equal; ignored in TX |
| 0A | modes | 0x0B, STATE, probe | R2 | `CAT_READS` map |
| 1B | VFO A, B, A=B (d0 2) | 0x0B, probe | R3 | as set; ignored in TX |
| 1C | split | probe | R3 | as set |
| 1D | band | 0x0B, probe | gap | the band's frequency; ignored in TX |
| 0D, 0E, 13-17, 1E-20 | receive levels | 0x2E | R5 | the firmware's clamp (`level_read`), restored |
| 0F, 11, 12 | mic gain, bass, treble | 0x2E bytes 2, 4, 5 (cat_dispatch.h) | R12 | as R5 |
| 10 | compression | 0x2E byte 3 | R12 | maps to CAT_CTL_COMP (cat_dispatch.h); read-back not known |
| 18, 19, 1A | filter, NR, NB | 0x0B d15 (filter path), d12 (NR 1, else NB 2) | R12 (18 only put back on its own path) | CAT_CTL_FILTER, NR, NB take the value (test_cat.c:859-861) |
| 22 | span | screen | gap | magnify as set |
| 23, 24 | reference level, spectrum speed | 0x2E | R6 | as set |
| 26 | CTCSS tx, rx | echo, SET_GET 302, 307 | R6 | logged; restore checked |
| 29, 2A | RIT, XIT | echo, STATE rit_hz, xit_hz | R6 | refused unless both start at 0 |
| 08, 2F-33, 35-37 | CW speed and panel | 0x2E | R6 | as set |
| 28 | power, d0 0-100 by 4 | STATE, probe power_level | R4 | `cat_power_step` |
| 52 | clock | 0x0B d18-20 | R6 | UTC now |
| 0B, 2D, 2E, 54 q, 55-59, 60-64 get | reads | their replies | R8 | frame valid; bad frames counted |
| 41, 44 | channel read, summary | their replies | R8 | channels 0-9 answer |
| 27, 53, 66 | device type, model, tick | reply | R12 (27 replies 00; 53's byte equals 66's first) | reply matches the board |
| 39 | spectrum request | 512 bytes + CRC | gap | one frame a request, CRC good |
| 02-05 | broadcast FM | reply or none, 0x0B d0-d16 | R12 (02 d0 0, 03, 05 d0 1 echo; 02 d0 1-2, 04 none) | 03 echoes, 04-05 no reply |
| unknown, bad frames | echo or drop | state | L6 | state unchanged; the long-LEN deaf parser (usb-run.md) answers again |
| any, back to back | cycles | per path | L1-L3, L7, L8 | in order; under 200 ms median and p99 (L7) |
| 0C, 2C, 34, 40, 67, 54-64 set | power, range, channel write, model, region, calibration | none | never (runner guard) | not run in this plan |

### 3. Link protocol as the app uses it (`docs/protocol.md` §3)
| Message | Control | Read back | Runner | Pass |
|---|---|---|---|---|
| HELLO, BYE, PING | session | HELLO_ACK, PONG | every link row, L3 | answers; reopen works |
| CONTROL, ACCESS | control grant (accepted on the radio, §2) | ACCESS | every link row | ACCESS grants control |
| STATE_SET freq, mode | dial, mode | STATE, CAT 0x0B, probe | R1, R2 | equal |
| STATE_SET step | power step 1-25 | STATE, probe | R4 | equal |
| SET_VALUE TX rows | 169, 490, 426, 673, 878, 437, 313, 567 | SET_GET | R7 | ends and 3 inside take; outside clamped or ERROR 3 (Regional with no region) |
| SET_VALUE receive rows | 488, 375, 376, 76, 161, 304 | SET_GET | R5 | clamped or ERROR 3; restored |
| SUBSCRIBE | state, meters, spectrum | pushes | R9 | never quiet over 2 s for `--secs` |
| KEY_LIST, LOG_GET | reads | replies | R8 | answer |
| SET_STEP, MENU_READ, SET_DESC | menu | SETTING | gap (SET_STEP is never sent) | a step moves one row value |
| TUNER_STATE, TUNER_MEM, TUNER_MEM_CLEAR | tuner memory | replies, screen | gap | stored tune listed; clear empties it |
| HOP_STATE, CRYPT_STATE, TIME_SET | hopping, encryption, clock | replies | gap | as set |
| MEM_*, CHAN_* | channels | MEM, CHAN | gap (writes never sent) | write then read equal |
| scan | none | none | gap | `docs/protocol.md` has no scan message; how the app starts one is not known |
| app/src | the Rust app (`main.rs`, `serial.rs`) | | not traced | which messages it sends was not traced here |

## Keyed rows (after every receive row passes)

Each: FM carrier or CW key-down 3-5 s; 30 s or more between key-ups; ham bands only; the TX timer set 40-60 s as the backstop (T4 exactly 40); the stop conditions of `docs/reports/tx-plan.md`, with the runner's own: SWR over 3, PA 50 C, supply under 11.5 V, a failed probe read or unkey. Before each key-up the runner's guards (usb-run.md) check frequency, mode, step, TX lock and TX off on CAT, link and probe. After it, the probe reads TX off and `pmr171_txlast` shows one more key-up, keyed time within 200 ms of the hold and no trip.

| Control | Path | Read back | Runner | Pass |
|---|---|---|---|---|
| TX lock on: link PTT, CAT 07 d0 0, CAT 00, `T 1`, CAT 21 d0 2 | all | txlast key-ups | T1 | nothing keys |
| PTT key and unkey | one path a call | probe, txlast | T2 | key-ups +1 each, unkey clean |
| link lapse, port closed, rigctl exit | link, CAT, rig | probe | T3 | unkeys on each case |
| TX timer | link PTT held | probe | T4 | unkey at 38-42 s, none in the next 10 s |
| own TX: `F`, `M`, 0x28 step, SET_VALUE 437, `T 1`, `T 0` | Hamlib + CAT + link | probe watch, txlast | X | no stop; SWR from txlast |
| l RFPOWER_METER, SWR keyed | Hamlib | probe swrm.fwd_pwr, txlast SWR | gap | within the meter's scale and txlast |
| U TUNER 1/0, CAT 21 d0 0-1 (short tune) | Hamlib, CAT | 0x0B d21 bit 6, TX off (0x0B d0, probe) | R11, a TX row (--tx; each press through K2's gate) until a K2 run here shows a short press never keys | whether a short tune keys is not known; run it here until known |
| CAT 21 d0 2 (long tune) | CAT | probe, txlast, SWR | gap (T1 checks it refused only) | ends under the SWR trip at minimal power |
| KEY, TEXT_SEND (CW keyer) | link | KEY_DONE, txlast | gap | keyed time as sent |
| steps 26-30 | link, CAT | probe | T5 refused | waits on the measured step watts |

## Gaps and what each runner needs
1. Hamlib levels and tuner (`L`, `l`, `U`, `u`): usbctl's Hamlib allowlist is `F f M m V v S s t T`; done on branch `usbctl-levels` (R10, R11). Row 5: the patched driver takes RAWSTR 1-33. Row 8: the old driver pressed TUNE on every set, not knowing the state; the driver now reads 0x0B d21 bit 6 on OpenPMR firmware (#261) and R11's first step catches a press on a set to the current state.
2. Tuner over every path (CAT 0x21 d0 0-2, TUNER_* messages, Hamlib TUNER): a keyed T row that reads df.tune_new and txlast, three tries at most per band as the owner set.
3. CAT commands no row sends: 0x0F, 0x10, 0x11, 0x12, 0x18-0x1A, 0x1D, 0x22, 0x27, 0x39, 0x53, 0x66, 0x02-0x05: R12 on branch `usbctl-levels` covers 0x0F-0x12, 0x18-0x1A, 0x27, 0x53, 0x66, 0x02-0x05. Left: 0x1D (needs a band-to-frequency table), 0x22 (its wire-to-code order, cat_dispatch.h:164, not traced; 0x0B d16 now carries the span), 0x39 (a 512-byte reply the runner's parser doesn't take).
4. Link: SET_STEP, MENU_READ, TUNER_*, HOP_STATE, CRYPT_STATE, TIME_SET, MEM and CHAN writes: R rows with restore; channel writes need a spare channel kept as test data.
5. Scan has no message in `docs/protocol.md`; the app's messages (`app/src`) were not traced: a lookup job.
6. G TOGGLE: the driver declares it without a handler; a host check in `make -C firmware hamlib` decides whether the driver or the caps change.
7. Keyed meters (`l RFPOWER_METER`, `l SWR`) and CW keying (KEY, TEXT_SEND): T rows on the X pattern.
8. usbctl itself is on pull request #215: rows here count only once it merges.

## Record
Docs only: no build, no radio, no tests run. Runner results quoted from usb-run.md (run `20261221T0703Z-rx`: R1, R3, R4, R8 passed) and the run folder `20261221T210037Z-rx5` summary (R2 27/27, R4 56/56 passed; R6 failed 1 of 234, which value not read here). cat-parity.md is out of date: it calls 0x18-0x1A, 0x21, 0x26, 0x2A "missing", while `cat_ctl_map` now maps them (test_cat.c:859-875).
