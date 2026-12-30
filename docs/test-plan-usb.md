# Test plan: running the radio over USB and Hamlib

Written 21 Dec 2026 (UTC) from the code on `master` at 55747a5f; nothing here has run yet. The goal: the radio can be run from a PC over its USB-C port, with the probe on `P6` watching, first receive only, then TX. A script runs these rows in order, one row a call, each row's evidence in its own file.

The three paths, all on `/dev/ttyACM0`:

- Hamlib: 4.7.2, `rigctl -m 40001` (GUOHETEC PMR-171). Frequency, mode, VFO, PTT, split; no levels (`rigctl -u`: no get or set level).
- Stock CAT: the stock app's frames, `A5 A5 A5 A5 LEN CMD DATA CRC` (`firmware/cat/cat_proto.h`, `cat_dispatch.c`, the glue `pmr171_cat_glue.c`).
- Link: our own protocol (`firmware/oproto/oproto.h`, v1.6), `C3 5A` frames; `tools/rx-trial.py` speaks it (`hello`, `read_menu`, `set_state`, CAT frames with `--cat`).
- Probe: `tools/swd/run.py symbol ELF --sym NAME` reads RAM while the radio runs. The data cache is on, so a probe read can lag: the probe checks, it never controls.

The figures marked "proposed" are this plan's own choice, to be confirmed or changed before the script is written. None is a measurement.

## 1. Inventory

Class: **R** receive-only rows may send it; **O** only with someone at the radio; **N** never sent by a test. A read-back "0x0B dN" is byte N of the 0x0B status reply; "0x2E" is the parameter sync reply.

| Control | Hamlib | Stock CAT | Link | Read back | Class |
|---|---|---|---|---|---|
| Frequency A, B | `F`, `f` | 0x09 (A, B u32 BE), echo | STATE_SET rx_hz, tx_hz | 0x0B d3-10; STATE; probe `df.tune_new` | R |
| Mode | `M`, `m` (8 modes; RTTY, PKTLSB, FM-D, PSK, PSKR go out as 0xFF) | 0x0A (A, B), echo | STATE_SET mode | 0x0B d1-2; STATE; probe `ts.dmod_mode` | R |
| VFO A, B, A=B | `V` (`V VFOA` after `V VFOB` is skipped: d11 issue) | 0x1B 0/1/2, echo | not found in the link's types | 0x0B d11 (not the A/B flag yet) | R |
| Split | `S` sends 0x07 with data 0x1C: nothing happens (Hamlib bug) | 0x1C, echo | STATE_SET tx_hz while split | probe `ts.vfo_mem_mode` bit 0x80 | R |
| Band | none | 0x1D, echo | KEY BAND | 0x0B d3-10 | R |
| Power step | none | 0x28 (0/40/0 gave steps 1/10/1 on 21 Dec, probe confirmed); 0x2C steps the range | STATE_SET power_dw; set mask 0x20 power step 1-25 | STATE power_step; probe `ts.power_level` (step = 25 - level) | R (setting only) |
| AF, HP volume, RF, IF, squelch, AGC, preamp, filter, NR, NB and their thresholds | none | 0x0D, 0x0E, 0x13-0x1A, 0x1E-0x20, echo | SET_VALUE on the matching row | 0x2E; SET_GET | R |
| Mic gain, compression | none | 0x0F (0-100), 0x10 (0-14) | SET_VALUE | 0x2E; SET_GET | R (TX audio, set only) |
| RIT, XIT | none | 0x29, 0x2A (d0 - 60) | STATE rit_hz, xit_hz | STATE | R |
| Spectrum span, reference, rate, type, frame | none | 0x22, 0x23, 0x24, 0x25, 0x39 | SUBSCRIBE spectrum | 0x2E; the frames | R |
| CW panel, keyer speed | none | 0x2F-0x37, 0x08 (5-48) | SET_VALUE | 0x2E; SET_GET | R; 0x34 (practice) not traced: whether it keys, check before sending |
| CTCSS | none | 0x26 (tx, rx, lead) | SET_VALUE | 0x2E | R |
| Status, meter | `f`, `m`, `t` (several from Hamlib's cache) | 0x0B, 0x2D | STATE, METERS, TX_STATE, TUNER_STATE pushes | n/a | R |
| Identity | none | 0x27, 0x53, 0x66; 0x54 d0 0 (region query) | HELLO_ACK | n/a | R |
| Clock | none | 0x52 | TIME_SET | screen; 0x0B d18-20 | R |
| VFO or channel mode, hop on or off | none | 0x42, 0x49 | SET_VALUE (Hop 624) | 0x0B; SET_GET | R, restored after |
| Channels, read | none | 0x41, 0x44 | CHAN_READ, MEM_GET, CHAN_INFO_GET | n/a | R |
| Calibration, read | none | 0x55-0x59, 0x60-0x64 with d0 0 | SET_GET | n/a | R |
| TX settings | none | none | SET_VALUE rows: TX lock 169, TX range 490, Region 433, SWR trip 426 (2-10), Watt protection 673 (1-50 W), PA temp limit 878 (40-70 C), TX timer 437 (40-60 s, 61 off, 62-65 2, 3, 5 and 10 min), Tune power 313, Auto tune at SWR 567 | SET_GET; `pmr171_txlast` flags after a key-up | R in receive (the link refuses them while keyed: ERROR 7) |
| Key TX | `T 1` | 0x07 d0 0; 0x00 (also keys) | PTT on, repeated every 250 ms | `t`; 0x0B d0; PTT_STATE, TX_STATE; probe `ts.txrx_mode`, `pmr171_txlast` | O: a key-up |
| Unkey | `T 0` | 0x07 d0 1 | PTT off; BYE | as above | R: always allowed |
| Tune | none | 0x21 2 runs the TUNE key, which keys TX | KEY (TUNE key) | TUNER_STATE; 0x0B d21 bit 6 (the tuner setting on, ours: the stock leaves it 0) | O: a key-up |
| ATU on, off | none | 0x21 0/1 | SET_VALUE | 0x2E | R |
| VOX | none | none | SET_VALUE 506 on | SET_GET | O: USB audio over its level keys TX |
| Text, FT8, JS8, SSTV, packet send | none | none | TEXT_SEND, FT8_CTL, FT8_SEND (others answer RX_ONLY in this image) | TEXT_STATE, FT8_STATE | O: they key TX |
| Sleep | `set_powerstat 0`, then `1` | 0x0C d0 0, then 1 | none | the screen goes dark and comes back; 0x0B is answered all through | R |
| Region write | none | 0x54 d0 != 0 | SET_VALUE 433 | 0x54 query | O: changes the regional TX range |
| Model write | none | 0x67 (the reported byte only) | SET_VALUE Model check 671 | 0x53 | N: model tables are the radio's identity |
| Calibration write | none | 0x55-0x64 with d0 != 0 (id 1 is the band's TX power table, live) | power table rows, Power meter scale 876 | 0x55-0x64 query | N |
| Channel write | none | 0x40 | CHAN_SET, MEM_SET | read back | O: overwrites a channel |
| Channel or log wipe, import | none | none | SET_STEP on Import channels, Clear channel sets; LOG_ADD | n/a | N |
| Encryption keys | none | none | KEY_SET, KEY_CLEAR (KEY_LIST reads) | KEY_LIST | N |
| Firmware update, flash | none | none | FW_UPDATE, UPDATE_BEGIN/CHUNK/END; the Firmware update row | UPDATE_STATE | N; FLASH_READ (sectors 1-9, read only) is R |

The glue also answers an FT-817 command set (`ft817_service`); this plan does not cover it.

## 2. Receive-only rows

Before each session: the radio in receive, `ts.txrx_mode` 0 by the probe, TX lock on (row 169 = 1, read back by SET_GET), TX timer at 40 s. Every row starts and ends with the state read three ways (Hamlib `f m v`, 0x0B, link STATE) and restores what it changed.

| Row | What | Values | Pass (proposed) |
|---|---|---|---|
| R1 | Frequency by each path, read by the other two and the probe | ham band edges and centres 1.8-450 MHz, 40 points | all three reads and `df.tune_new` equal the set value, 40/40 each path |
| R2 | Mode by each path | Hamlib's 8; CAT 0-9; link 0-7 | read back on the other paths; values above 9 leave the mode as it was |
| R3 | VFO A, B, A=B; split on and off | each, 10 times | 0x0B and the probe agree; Hamlib's `V VFOA` and `S` gaps logged as known, not failures |
| R4 | Power step by 0x28 and the link | steps 1-25 all | `ts.power_level` = 25 - step and STATE power_step agree, 25/25 |
| R5 | Every receive level in the inventory, by CAT and by SET_VALUE | each row's full range when 30 values or fewer, else 20 sampled with both ends | 0x2E and SET_GET give the clamped value, 100 % |
| R6 | RIT, XIT, spectrum, CW panel, CTCSS, clock | full range or 20 sampled | read back where a read exists; echo where none |
| R7 | TX settings by SET_VALUE | each row's ends and 3 inside | SET_GET equals the value; out of range refused (ERROR 3); restored |
| R8 | Reads | 0x0B, 0x2D, 0x41 x 10 channels, 0x44, 0x55-0x64 queries, KEY_LIST, LOG_GET | every reply passes its CRC and length |
| R9 | Link streams | SUBSCRIBE state, meters, spectrum for 10 min | no gap over 2 s; S-meter moves with a known signal |

## 3. Reliability

| Row | What | Pass (proposed) |
|---|---|---|
| L1 | 1000 set-and-read cycles of frequency and mode, each path | 0 missed or wrong replies |
| L2 | Back to back: 100 frames with no wait, mixed sets and 0x0B polls; again with `--count 2000` (about 24 KB, more than the radio's rings hold) | every frame answered in order; the radio's screen and RX audio keep running (probe heartbeat moves) |
| L3 | Close and reopen the port 200 times, a read after each | 200/200 answered; the link needs a new HELLO, then answers |
| L4 | A second program opens the port while the first runs (rigctld and rx-trial) | which one gets the replies is logged; the radio never keys, never hangs; the first recovers when the second closes |
| L5 | The radio restarts (probe reset in receive) while the script polls | the port comes back; the script reconnects within 30 s; state read back as before |
| L6 | Bad frames: bad CRC, LEN out of range, a frame split across writes, a partial frame left idle 600 ms, junk bytes, unknown commands | CAT drops a bad CRC with no reply; the next good frame is answered; the link answers ERROR or drops after 500 ms idle; nothing changes state |
| L7 | Latency: command to reply, and command to the probe seeing it | median and 99th percentile per path logged; proposed pass: 99 % of CAT and link replies under 200 ms. Hamlib's `get_freq` waits out a 40-byte read (about 1 s, hamlib-check item 4), so Hamlib has its own figure |
| L8 | 8 hours of polling at 1 Hz | 0 lost replies, 0 restarts |

## 4. TX rows, in order

Every key-up follows the maintainers' TX rules (`docs/maintainers/`). Ham bands only, a frequency the radio hears clear first, every protection on, lowest step unless a row says otherwise, FM carrier 3-5 s, 30 s or more between key-ups, TX timer 40 s as the backstop. Before each key-up the script reads the frequency, mode, step and `ts.txrx_mode` back and stops on any mismatch.

**Stop the run, unkey on every path and report** on: any trip the row did not ask for; SWR 1.5 or more as the radio shows it at 2 W or more (2 under that; `tools/swr_rule.py`); PA 50 C; supply under 11.5 V (METERS battery_mv); a failed probe read; an unkey not seen within the row's limit; anyone touching the radio; a key-up the row did not send.

| Row | What | Pass (proposed) |
|---|---|---|
| T1 | TX lock on: link PTT on, CAT 0x07 d0 0, CAT 0x00, Hamlib `T 1`, CAT 0x21 2, each 20 times. If the lock failed, these would key, so T1 runs under the key-up rules above | nothing keys: `ts.txrx_mode` stays 0 and `pmr171_txlast` keyups unchanged; the link answers PTT_STATE refused; after CAT's and Hamlib's tries the radio's 0x0B d0 reads 0 (never Hamlib's `t` in the same `rigctl`: it repeats what was set) |
| T2 | TX lock off. Key and unkey at step 1, 10 times per path; the link path is run with `--watch both` (`T2 --paths link --watch both`) | keyed seen on TX_STATE and the probe; unkey under 300 ms from the command by PTT_STATE; the probe reads TX on in no pass 300 ms or more after it, and off by 525 ms (its passes were up to 169 ms apart on the radio, and a USB answer beside one took up to 55 ms, so an unkey just under 300 ms can be read that late); TX still on 1 s after it stops the row; `pmr171_txlast`: keyups + 1, tx_hz the set frequency, keyed_ms within 200 ms of the hold, no trip flags; METERS forward power, SWR and PA temperature arrive while keyed |
| T3 | Link loss while keyed: stop the PTT repeats; close the port; for CAT and Hamlib, close the port | the link unkeys within 1.5 s (its timeout is 1000 ms); for CAT, a USB key-up ends when the USB state reads disconnected (cat-ptt-unplug), and when the port's DTR falls (cat-unkey, #216), which a close does when HUPCL is set (the runner sets it before its close), except in CW, where DTR keys CW. Hamlib programs never drop DTR (Hamlib clears HUPCL on Linux; `docs/reports/cat-unkey-2.md`), so for Hamlib (`--case rig`) closing the port leaves the key-up and only the unplug or the TX timer ends it: T3 checks both cases; there and in CW the TX timer is the backstop |
| T3b | Two programs on one cable (cat-unkey-3; needs a key-up, so the owner's sitting; Linux, where two programs can open the port). Lowest power, a ham band. (1) `rigctl` keys (`T 1`), then the web app connects; (2) `T 0`; (3) with the app connected and keyed, `T 0` from `rigctl`; (4) the same with the stock CAT's PTT, 0x07; (5) `rigctl` keys, then kill it (`kill -9`), connect the web app and press Stop transmitting | (1) the radio stays keyed and the app says "Another program is transmitting over this cable"; (2) unkeyed at once, and the app connects by itself within about 2 s; (3) the app's over ends at once, and it says the operator unkeyed; (4) as (1) to (3); (5) unkeyed at once, and the app connects. Unkey on the radio if any step leaves it keyed |
| T3c | CW text by CAT 0x08 (cat-cwtext; a key-up, so the owner's sitting). Lowest power, a ham band, CW, 20 words a minute, the port held open. (1) `TEST`; (2) a long text, then 0x07 with 1; (3) a long text, then the port closed with DTR falling; (4) a long text, then the PTT; (5) TX lock on, `TEST`; (6) in USB mode, `TEST`; (7) 0x07 with 0 and DTR low, then `kill -9` the program | (1) sent once, whole, then receive by itself; (2) to (4) TX off at once and nothing sent later; (5) and (6) nothing keys, the echo comes; (7) unkeyed about 15 s after DTR fell |
| T4 | Backstops: TX timer 40 s with link PTT held; a probe reset while keyed | the timer unkeys at 38-42 s and no key-up for 10 s (tx-plan row 18); the reset row is written once the runner has a plain reset-and-run step (gap below) |
| T5 | Protection a remote test can cause: watt protection at its lowest, 1 W, keyed at a step above 1 W | waits until the tx-plan rows measure which step gives more than 1 W; then: TX stops, `pmr171_txlast` flags show the watt limit |

The SWR trip and the PA temperature limit need a mismatch or heat, so they stay rows with someone at the radio: tx-plan row 19 for the SWR trip; the TX rows table in `docs/device-runs.md` has no PA limit row yet.

## 5. What needs someone at the radio

- Power on, after any power off or a battery that runs down; unplugging the USB cable (T3's hardware case).
- The front keys and the mic PTT; the external tuner's setting; the antenna.
- A wattmeter reading: the radio's own meter is the only power reading a remote run has, and it is not yet checked against an outside meter.
- The "USB control" setting at "Ask on the radio" needs a key press to allow control; at "Allow" the cable's program gets control at once.
- Anything on the screen: the probe reads RAM, not the panel, and no USB path reads the screen.
- What remote operation can't see: real RF out, the tuner's own state, the antenna, the supply's current, smoke or heat outside the PA sensor, a person near the antenna.

## 6. When remote TX counts as reliable

All of R1-R9 and L1-L8 pass on one image, then T1-T4 pass in three sessions on different days with 0 missed unkeys and 0 key-ups not sent (proposed). Then the first own TX rows, every protection on, ham bands only, lowest step first:

1. tx-plan row 2 (step 1, FM, keyed read at 1000 kHz) and row 3 (step 1, USB, PTT by CAT), keyed over USB.
2. Row 18 (the TX timer) over the link.
3. T5 (watt protection), once the step watts are known.
4. Higher steps only under the maintainers' rules for higher power.

Row X (`tools/usbctl/usbctl.py X --tx --elf ELF`) runs item 1's FM key-ups this way: set-up over USB as an app would (Hamlib frequency and mode, CAT 0x28 step, the link's TX timer, each read back), keyed by Hamlib `T 1` for 3-5 s, 30 s apart, steps 1 to `--max-step`, the probe reading every pass within 250 ms, and the stops of section 4; an SWR trip in a key-up's first second leaves the band as no match. Details: `docs/reports/usb-run.md`, Row X.

Before every key-up, on every watch, the runner reads split, XIT, TX lock, the TX timer and Power in watts over the link, and refuses if one is not as it should be: with Power in watts on, the step doesn't set the drive. A run holds the radio's lock (`tools/radiolock.py`) and opens the port exclusively, so stop a listener that has the port first.

Without the probe: `--watch usb` and `--watch both` (X, T2 with `--paths link`, T3 with `--case repeats`) watch a key-up over the link: the key-up record (DIAG section 1) and STATE asked for up to 50 times a second, TX_STATE and METERS as the radio pushes them. From HELLO to BYE the port is the link's, so these runs key by link PTT in the watch's own session, not by Hamlib. The keep-alive goes out only after a pass that every stop rule passed, so a watch that goes quiet also ends TX by the radio's own 1 s limit. No answer for 500 ms while keyed, TX_STATE quiet for 500 ms, or a record that stands still for 500 ms stops the run: PTT off in that session, then the unkey on every path. Before anything is set the radio hashes the image's flash sectors against the ELF, and sectors 0, 14 and 15 are hashed before and after the run.

- `both` runs the probe and the USB watch on the same key-ups, either one stops the row, and it ends with a table of every field compared. A pass in which both sources compared the SWR and the watts writes a file under `~/.local/state/openpmr`: the ELF, the runner (`usbctl.py` and every file of this repository it loads), the protections' defaults, the radio (its protected sectors' hashes), each band and the highest step compared there, and the time. A key-up with too little forward power for an SWR reading is not compared (the radio sends 1.00 then), so it writes no file and the summary says why. The file of an earlier run is taken away just before the first key-up, so a run that stops, fails or is killed leaves none; a dry run leaves it alone.
- `usb` keys only with `--usb-alone`, and only on that band, up to that step, within 24 hours, with the same ELF, radio, runner and protection defaults. Not covered there: Power in watts is read for the last time one pass before the PTT (about 0.1 s) and not while keyed, so watts turned on after that end the key-up only by forward power over the step's limit.
- `--dry` keys nothing. The row's first dry key-up holds the watch open for 10 s in receive and prints its passes a second, the longest gap, the longest answer, the probe's own rate and, on `both`, how long each field differed. TX lock on is named there; a key-up refuses on it.
- If one source is lost, the run says which, and what the other reads. It says TX ON only when a source reads it on.
- Over USB nothing sees a key, knob or PTT touch by itself, only what it changes (frequency, mode, step, a second key-up, control taken back), and nothing can restart a radio that stays keyed.

No row keys at more power than it asked for. Just before each key-up the step in use (link STATE's `power_step`, which holds the tuner's lowest step where the image has one) must be no higher than the step asked, and the power must not be set in watts. While keyed, forward watts over the step's limit (`tools/swd/steplimit.py`: twice the readings of `docs/reports/power-steps-16dec.md` plus a margin), or a higher step in the key-up's record, end it at once. On an image with the Low power row (store id 996), X, T1-T3, K1-K4, R4 and R10 turn it on first, read it back and put the old value back at the end, never while TX may be on. If the radio is lost before that, the run says so loudly, the next start says it again, and the next of these rows puts it back.

Before anything is set, every keyed row checks that the radio's flash holds the ELF's image (every byte the ELF loads, read by the probe) and that `rigctl` is the patched build, by its path, version and driver date. X and T1-T3 also stop when the firmware's own counts (key-ups, key events, knob detents, knob presses, PTT presses) show the radio was touched between two of their key-ups, while keyed or as TX dropped; a count the ELF lacks is named. A second PTT press while keyed stops X, and T2 and T3 on CAT and Hamlib; on the link it can't be told from the keep-alive's own presses. A key-up whose forward power is too low for an SWR reading is recorded as "SWR not measured", and X then goes no higher on that band unless `--swr-blind-ok BAND` names it. Steps CAT 0x28 can't set are recorded as skipped. `--dry` in place of `--tx` (X, T1-T3) sets the radio up, does every check and prints each key-up it would do, and keys nothing.

Before anything is set, a keyed row also refuses with TX on or the power set in watts. FM on 10 m (28 to 29.7 MHz) is refused on an image whose step doesn't act there: the ELF must hold a direct-FM edge above 10 m (#318). An SWR reading that is no number stops the row; it is never taken as too little power. The first key-up waits 30 s from the row's first look at the radio's counts, since a key-up by hand just before is in no record. Every ending but a kill puts the frequency, mode, step and TX timer back as found and reads them back, never while TX may be on; the TX lock is never written, and a change to it is said. What was found is on the disk until then, and the next keyed row says it. With `--reset`, the reset is also sent when neither read answers, after the unkey on every path, once a run.

## Gaps

- Hamlib: no levels (no power step, no S-meter, no AF); split never reaches the radio (0x07 carrying 0x1C); `V VFOA` skipped after `V VFOB` (0x0B d11); 5 modes go out as 0xFF.
- Stock CAT: no TX timer, SWR trip, watt protection, PA temp limit, TX lock or TX range; region only by 0x54. Those are set only by the link's SET_VALUE (or the front panel).
- CAT key-ups have no keep-alive: a CAT key-up holds until an unkey, the TX timer, the USB link gone, or (#216) the port's DTR falling. In CW, where DTR is the key, DTR must stay low for 15 s with no CAT byte; CW text by CAT 0x08 ends at once (`docs/reports/cat-cwtext.md`). A CAT key-up over USB, the FT-817 command set's or the PMR-171 CAT's, also ends 120 s after the PC's last CAT byte, once a byte has come 10 s or more into it (cat-tx-idle; refusal code 69). It acts only with the TX timer off: with the timer on (40-60 s), the timer ends a CAT key-up first; with it off, a key-up with no byte after its first 10 s holds until an unkey, DTR falling or the link going. Each PTT on starts its own 10 s, and a protection trip drops the CAT PTT flags, so no 69 follows a trip. Hamlib clears HUPCL on Linux, so a Hamlib program's close or crash leaves DTR high and the TX timer stays the backstop; on Windows, what a close sends is not known (`docs/reports/cat-unkey.md`).
- The link: no VFO A/B select found in its message types (not checked further).
- Nothing over USB powers the radio on.
- The probe runner's reset rows (`dtcm-reset`, `iwdg-reset`, `fault-ignore`, `core-state`) are diagnostics; none is a plain reset-and-run backstop yet.
- The FT-817 command set is not in this plan.

## R13-R15: the plan's last CAT gaps and Hamlib's G TOGGLE (receive only, never key)

| Row | Sends | Read back by | Passes when |
|---|---|---|---|
| R13 | CAT 0x1D d0 1-13, then 0, 17, 255 | 0x0B VFO A; the probe's dial with `--elf` | each of 1-13 lands inside its band (160 m to 6 m, 2 m, 70 cm); 0, 17, 255 change nothing (14 to 16 go by the region: 4 m, 2200 m, 630 m); frequency and mode put back |
| R14 | CAT 0x22 d0 0-5, 6, 9 | 0x0B d16 (5 - code); 0x2E byte 14 logged | d16 is 5 - min(d0, 5); the start span put back |
| R15 | `rigctl G TOGGLE` | rigctl's answer; 0x0B d3-d11 | the answer is "Feature not available" and A, B and the VFO are unchanged |

Run: `python3 tools/usbctl/usbctl.py R13 --run RUN/R13 --elf ELF`, then `R14 --run RUN/R14`, `R15 --run RUN/R15` (RUN a new folder; `--elf` the running image's ELF, optional).

## R16-R19: the plan's last receive-only gaps (CAT 0x39, the link's settings, pushes, TIME_SET and channels; never key)

| Row | Sends | Reads back | Pass |
|---|---|---|---|
| R16 | CAT 0x39, 5 times (`--count`) | the 520-byte reply (LEN 0, 512 points, CRC); 0x0B | each answered by one frame, CRC good, no second; TX off, VFO A unchanged |
| R17 | link MENU_READ 0 5, then from its next; SET_DESC on AGC (375) and handset volume (488); SET_STEP +1, -1 on 488 | MENU_ITEM, MENU_END, SET_DESC_R, SETTING, SET_GET | next is first plus the items sent; AGC's choices are max - min + 1, with a first name; the volume's step above 0; each SET_STEP moves one step; the start volume back |
| R18 | HELLO listen-only, then with control; TIME_SET in each (the host's UTC, a PING's round trip) | TUNER_STATE, HOP_STATE, CRYPT_STATE pushes; ERROR; STATE | each push whose bit HELLO_ACK lists comes, its length and fields in range; TIME_SET refused listen-only; in control no ERROR in 1 s and STATE answers. TIME_SET is not undone: the link can't read the radio's time base |
| R19 | CHAN_INFO_GET; CHAN_READ and MEM_GET from the top channel down (16 at most) for a spare empty on both; MEM_SET and CHAN_SET there, each then cleared | MEM, CHAN, CHAN_READ, MEM_GET | write then read equal on both paths; each clear reads empty; the spare cleared after, whatever failed; `link_guard` passes a write to that index only |

Not rows: CAT 0x27, 0x53, 0x66 and broadcast FM 0x02-0x05 (R12 sends them already, so the plan's "gap" there is out of date); TUNER_MEM and TUNER_MEM_CLEAR (no such link message: `firmware/oproto/oproto.h` has TUNER_STATE alone, and the tuner's memory is EEPROM ids 571-618, written by the tuner glue only); scan (no link or CAT message starts one: the radio's channel keys do, `CUI_A_SCAN_MEM` and `CUI_A_SCAN_BAND` in `pmr171_chanui_glue.c`).

Run: `python3 tools/usbctl/usbctl.py R16 --run RUN/R16`, then `R17 --run RUN/R17`, `R18 --run RUN/R18`, `R19 --run RUN/R19` (RUN a new folder; none needs `--elf`).

## K1-K4: keyed meters, the short and long tune, the CW keyer (keyed: the coordinator runs them under the owner's rules)

Every row that keys (X, T2, T3, K1, K2, K4, and R11 with TX lock off) first reads the SWR, on `tools/swr_rule.py`'s numbers:

- `--test-step` (required: one step, or `40m=9,20m=11`) is keyed as an FM carrier, off the air within 3 s. The step has to show 2 W or more: under about 0.7 W the radio works out no SWR and shows 1.00 for any load. One that shows 8 W or more ends the row: a wrong step mustn't send full power into an SWR nobody has read yet.
- The row goes on only when that key-up read under 1.5, on the row's own frequency, at most 120 s before each of its key-ups. Older than that, by the computer's sleep too, it is read again. A row's own key-up at 2 W or more renews it; a tuner press or a trip ends it. The check is in the key-up itself, so no row can go round it.
- No reading, or 1.5 and over: the band is left. Over the limit the test key-up ends at once.
- `--owner-said-tune UTC`, the time the maintainer said so, good for 2 h: a tuning carrier, off the air within 3 s, then the test key-up again, 3 carriers on a band in an hour at most, counted over all scripts in `tune-tries.tsv`. K3 is such a carrier itself and refuses without it.

A script that is killed while it keys, or a computer that falls asleep then, sends no unkey. What the radio does by itself depends on the path:

- The link: TX ends about 1 s after the last PTT message.
- Hamlib on Linux: the port's close leaves DTR high, so only the TX timer ends the key-up, 40 to 60 s after it began. Stock CAT is the same when the computer sleeps, for nothing closes the port.

So the first keyed row after a change to these scripts, the antenna or the image goes by the link (`T2 --paths link`), rows by Hamlib or CAT come after it with `--tot 40`, the shortest TX timer, and every keyed run is started so that the computer can't sleep meanwhile: `systemd-inhibit --what=sleep:idle:handle-lid-switch --mode=block python3 tools/usbctl/usbctl.py ...`. That stops no kill: someone who ends a run by hand uses Ctrl-C, which unkeys, never `kill -9`.

Each K row runs on X's pattern: `--tx` and `--elf`, Hamlib for the set-up, `--secs` 3-5, `--tot` 40-60 (the TX timer, read back), `--gap` 30 or more, TX lock off, the SWR trip on, each band inside the region's table, or the row is refused before anything keys. Before each key-up the probe reads the frequency, mode, step, TX off, PA under 50 C and supply over 11.5 V. While keyed it stops on any trip, SWR at the limit, PA 50 C, supply under 11.5 V, a failed probe read or a front-panel change, and unkeys on every path. An SWR trip in the first second (an outboard tuner matching): the next band; with `--owner-said-tune` the SWR is read again and the key-up tried 3 times at most (`keyed_tries`, shared with X).

| Row | Keys by | Reads | Pass |
|---|---|---|---|
| K1 | Hamlib `T 1`, FM, steps 1 to `--max-step` | `l RFPOWER_METER`, `l SWR` 1.5 s in; the probe's swrm.fwd_pwr and live SWR; txlast's SWR | the meter above 0 and at most 1; SWR from 1 to txlast's highest + 0.1; the meter's watts per unit logged (not known) |
| K2 | Hamlib `U TUNER`, then CAT 0x21 d0 0/1 (short presses), FM, step 1 | the probe's txrx and txlast before and after each press; the dial; 0x0B d21 bit 6 | no press keys (the first that keys is unkeyed and ends K2, a finding); the dial unchanged; the tuner bit follows and ends where it began |
| K3 | CAT 0x21 d0 2 (long tune), FM, step 1, the CAT session held | the probe's watch; txlast | the step the tune keys at (`ts.tune_power_level`, read by the probe while it keys; the glue sets it only at the tune's start) is 1, two passes in a row at another step stop; it ends by itself within the hold (`--secs`, default 5, cut to 3.75 s so TX is off by 5.0 s; past that the row unkeys by 0x07 d0 1 and fails); the last live SWR under 3; the SWR trip setting logged raw |
| K4 | link TEXT_SEND target 1 (send now, clear first) of "TEST ..." chosen so TX on (the text, its last 3-unit letter gap and the break-in delay) is 3.0 s to the hold less 0.1 s at the keyer's WPM (TEXT_STATE), CW, step 1, default 40m=7030000, the link session held with PING | the probe's watch; txlast's keyed ms | the keyer ends it within the hold (`--secs`, default 5, cut to 3.75 s; past that the row clears the queue and fails); keyed ms from the text's time less 200 ms to the cap; the break-in delay logged |

Run: `python3 tools/usbctl/usbctl.py K2 --run RUN/K2 --tx --elf ELF`, then K1, K3 and K4 the same way (`--bands 40m=HZ,20m=HZ` for more bands). The link's KEY has no key that keys CW (front-panel keys only, `OPKEY_*` in `firmware/oproto/oproto.h`), so K4 sends no KEY and reads no KEY_DONE.
