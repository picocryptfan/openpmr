# Stock CAT bench: results (15 Dec 2026)

Results of `docs/briefs/test-plan-2026-12-15-stock-cat.md`, run on 15 Dec 2026 from about 19:00 to 20:23 America/Los_Angeles, with Aram at the radio. A1, A5, A2, B, A3 and A4 are done; the R and C tests have not run. Raw logs stay local; they hold the serial number and channel 0's content.

## Setup

- Radio: Aram's PMR-171, board "PMR-171 V4.2 GUOHE", stock V3.7.2 with a boot-logo patch (five code bytes and the boot image changed; otherwise the stock image). Not a second, unpatched unit, as the plan assumed.
- Supply: bench supply at 12.0 V, 3 A limit, constant-current regulation. Idle current 0.38-0.39 A.
- Load: dummy load on the V/UHF jack for the whole session. Session frequency 146.550 MHz NFM, lowest power step (the screen shows 2W).
- Settings set by hand before A1: TX-EN off, TOT-TIMER 40, VOX_EN off, GPS_TRANS off. This unit's SET menu has no HAM_AERA row.
- Host: Windows 11 with WSL2 Ubuntu (kernel 6.6.87.2), the radio's USB passed to WSL with usbipd-win 5.3.0. pyusb 1.2.1, pyserial 3.5, Python 3.14. ModemManager and brltty inactive.
- Deviation, line-state record: WSL's kernel has no usbmon module, so the plan's usbmon record was replaced by reading the radio itself over SWD (a J-Link EDU Mini on P6, openocd 0.12.0, read only): the stock's copy of the last SET_CONTROL_LINE_STATE value, the PTT-via-RTS setting (409, `ts+0x297`), the TX-active flag (`ts+0xAF`) and the CAT PTT latch, at V3.7.2 addresses from Aram's notes. A poller read them 45-94 times a second during each test. This records what the radio received, not what the host sent; a line change shorter than one poll (about 11-22 ms) could be missed.
- Setting 409 read 01 (on) by SWD before the first test and in every snapshot after. The plan logs it as unknown without a probe.

## Results

### A1, replies with both lines low

Run after a power-cycle. Valid. TX-EN off.

| Step | Sent | Expected, OpenPMR | Expected, PMR_171 | Observed | TX indication, click | Line state (SWD) | Verdict |
|---|---|---|---|---|---|---|---|
| A1a.1 open, no line request | | | | | none | 0 | |
| A1a.2 0x27 | `A5 A5 A5 A5 03 27 1C D9` | `A5 A5 A5 A5 04 27 00 8F 2D` (S) | a longer "Model/FW Data" reply (template) | `A5 A5 A5 A5 04 27 00 8F 2D` | none | 0 | OpenPMR right |
| A1a.2 0x0B | `A5 A5 A5 A5 03 0B F9 37` | 24 data bytes, LEN 0x1B (S) | reply only with both lines high | 32 bytes, LEN 0x1B, 24 data bytes, d0 = 00 | none | 0 | OpenPMR right |
| A1a.3 lines 0x0000, then 0x27 and 0x0B | as above | as above | as above | the same replies | none | 0 | OpenPMR right |
| A1b open of `/dev/ttyACM0` with pyserial's preset (dtr, rts False), 0x27 | `A5 A5 A5 A5 03 27 1C D9` | open pulse 0003 then 0000 (I, section 2.2) | | reply `A5 A5 A5 A5 04 27 00 8F 2D` | none, no TX DISABLE | stayed 0 through open, query and close (755 reads, 94 a second) | inconclusive on the pulse: none reached the radio for longer than about 11 ms |

Q1 answered: the stock replies to CAT on USB with DTR and RTS low, both when no line request was ever sent and after an explicit 0x0000.

The 0x0B reply carried 146.550 MHz (`08 BC 2C F0`) and 440.200 MHz (`1A 3C EB 40`) as its two frequencies; one byte changed between reads, a live value, not decoded.

A first A1b attempt never opened the port: the helper's `close()` re-attaches `cdc_acm` to interface 0 while interface 1 is still claimed, the probe fails with error -16 and `/dev/ttyACM0` doesn't appear. The driver was re-bound by hand through sysfs (no line request) and A1b was run again. Fix for the helper: release both interfaces, then re-attach.

### A5, the four line states

TX-EN off. Each pair: a power-cycle (skipped for two pairs, see Deviations), the pair as the only line request, 0x41 read of channel 0 (`A5 A5 A5 A5 05 41 00 00 12 18`) 600 ms later.

| Pair (DTR, RTS) | Observed | TX indication, click | Line state (SWD) | Verdict |
|---|---|---|---|---|
| (1, 0), first run | no reply | | 1 | void: started before the radio had finished booting (rule 5 wait not met) |
| (1, 0), re-run | 34-byte 0x41 reply | none | 1 within about 9 ms of the request, 0 after | OpenPMR right for this pair (PMR_171's table expects no reply) |
| (0, 0) | 34-byte 0x41 reply | none | 0 throughout (456 reads) | OpenPMR right (PMR_171 expects no reply) |
| (1, 1) | 34-byte 0x41 reply | TX DISABLE at the RTS rise; no click; no current rise | 0 after the lines dropped (no SWD during the run) | OpenPMR right; RTS reached the PTT path |
| (0, 1) | 34-byte 0x41 reply | TX DISABLE at the RTS rise; no click; no current rise | 0 after the lines dropped (no SWD during the run) | OpenPMR right; RTS keys without DTR |

The 0x41 reply was the same 34 bytes in all four pairs. So the stock answered CAT on USB (the 0x41 read; 0x27 and 0x0B were sent only with some line states) in every line state, and the matrix in PMR_171's `Dtr_Rts_Fix.md:49-57` (a reply only with both lines high) doesn't hold for this unit: one of the artifacts the plan lists (the open-time rise, the 0x43 write, the power-cycles or stale input) must explain it. With setting 409 on, an RTS rise tries to key whatever DTR is, and TX-EN off refuses it. Unlike the mic press (below), the refused RTS key left no current rise, so on V3.7.2 the RTS path doesn't raise PA9 before the refusal.

Deviations: the (1, 1) and (0, 1) pairs ran without SWD until the lines were low again, after the brown-outs below, and on Aram's call without a power-cycle before them (no STALE startup frame in either confirms it). The (0, 0) pair ran with the SWD poller, after a power-cycle.

### A2, RTS keying with setting 409 as found [KEYS TX]

TX-EN on by hand for the key-up; one yes for each key-up, to the plan's question.

| Step | Sent or action | Expected, OpenPMR | Observed | TX indication, click, supply | 0x0B d0 | Verdict |
|---|---|---|---|---|---|---|
| first attempt | | | browned out at once at the RTS rise; the radio had cold-booted and was not at the session frequency; no measurement | | 00 before T0 | void |
| retry 1 | 0x0B | d0 = 00 | displayed frequency field 146,550,000 Hz (checked by the script before keying) | | 00 | |
| retry 2 | lines (1, 0), 0x0B | DTR alone doesn't key | no key | none | 00 | OpenPMR right |
| retry 3, T0 | lines (1, 1) | TX at T0 | keyed | TX about 1 s; a click; supply to 3 A (its limit, so current-limiting) with a small voltage dip | | |
| T0 + 0.5 s | 0x0B | d0 = 01 | | | 01 | OpenPMR right |
| T0 + 1.5 s | lines (1, 0) | unkey at the fall | unkeyed | | | |
| T0 + 1.8 s | 0x0B | d0 = 00 | | | 00 | OpenPMR right |

With setting 409 on, an RTS rise keys the stock, it stays keyed while RTS is high, and the fall unkeys it: the hazard OpenPMR describes, measured on a second unit. One more 0x0B byte read 84 while keyed and 01 otherwise (not decoded).

The supply's 3 A limit was reached at the lowest power step, so the brown-outs tonight are most likely the radio wanting more than 3 A at PA turn-on, with the supply pulling the voltage down. A supply that can give well over 3 A is needed for the rest of the keying tests.

This radio comes up on a fixed default frequency after a cold boot (a brown-out is one), not the session frequency, and TX-EN was found back on after the brown-outs. The script now refuses to key unless the displayed frequency is the session frequency.

### B, 0x07 polarity [KEYS TX]

TX-EN on; no line request at all (pyusb), so RTS couldn't key. The displayed frequency was checked by the script before each key-up.

| Step | Sent | Expected, OpenPMR | Expected, PMR_171 | Observed | 0x0B d0 | Verdict |
|---|---|---|---|---|---|---|
| B.2 | `A5 A5 A5 A5 04 07 01 99 EA` (0x07 01) | no TX; reply `A5 A5 A5 A5 04 07 01 99 EA` | keys ("0=Release, 1=Press", manual) | reply `A5 A5 A5 A5 04 07 01 99 EA`; no TX | 00 at T0 + 0.5 s and 5 s later | OpenPMR right |
| B.3 | `A5 A5 A5 A5 04 07 00 89 CB` (0x07 00), then 0x07 01 at T0 + 1.5 s | TX, d0 = 01; reply `A5 A5 A5 A5 04 07 00 89 CB` | no TX | reply `A5 A5 A5 A5 04 07 00 89 CB`; a brief transmit; 0x07 01 echoed and unkeyed | 01 at T0 + 0.5 s; 00 before T0 + 2.0 s and 5 s later | OpenPMR right |

0x07 00 keys and 0x07 01 unkeys on V3.7.2, as OpenPMR's static reading of V3.7.6 says; the manual's polarity is wrong for this version. The B.3 status read at T0 + 1.8 s answered about 0.2 s late, so the script ran the plan's abort although the radio had already unkeyed (the late reply showed d0 = 00); harmless. The first two B.3 attempts stopped at the frequency check: after a keypad entry the screen showed the session frequency while the radio still reported its cold-boot frequency to CAT, until the entry was applied. Even a normal power-off brings this radio back on its cold-boot frequency.

### A3, edge or level [KEYS TX]

After B (UNKEY = 0x07 01). DTR high throughout; frames sent on the clock, replies logged as they arrived.

| Time | Sent or action | Expected | 0x0B d0 |
|---|---|---|---|
| T0 | lines (1, 1), RTS rise | keys | |
| T0 + 0.3 s | 0x0B | d0 = 01 | 01 (T0 + 0.31 s) |
| T0 + 0.5 s | 0x07 01, RTS held high | edge: TX off and stays off; level: back on while RTS is high | echo |
| T0 + 0.8 s, 1.2 s | 0x0B | | 00 (T0 + 0.99 s), 00 (T0 + 1.22 s) |
| T0 + 1.5 s | lines (1, 0) | | |
| T0 + 1.6 s | 0x0B | d0 = 00 | 00 (T0 + 1.62 s) |

Verdict: the edge reading holds on a second unit, by the radio's own status: the CAT unkey dropped TX and RTS held high didn't key it again (`docs/stock-firmware.md:98` confirmed). Aram reported a normal transmit; he didn't separately report TX staying off after the unkey.

Timing note: the plan's helper logs a reply after its whole read window, so the earlier steps' reply times are late by up to that window. Logged on arrival, replies came in about 15-20 ms, and about 0.2-0.4 s right after a CAT unkey or an RTS fall.

### A4, DTR as a CW key [KEYS TX]

CWR on screen; the pre-check read the displayed VFO's mode byte as 02 and the session frequency.

| Time | Lines | 0x0B d0 |
|---|---|---|
| T0 | (0, 1), RTS only | |
| T0 + 0.3 s | | 01 (T0 + 0.32 s) |
| T0 + 0.5 to 1.0 s | (1, 1), DTR high | 01 (T0 + 0.77 s) |
| T0 + 1.5 s | (0, 0) | |
| T0 + 2.0 s | | 00 (T0 + 1.98 s) |

Verdict: RTS keys CAT PTT in CW without DTR (so the plan's "no TX at T0 with DTR low" outcome doesn't apply), and the fall unkeys. Whether DTR keyed a CW carrier is inconclusive: d0 can't show it while RTS holds PTT, and no power-meter reading for the DTR window was taken. Aram reported the transmit as normal.

### Every power-on: bytes waiting on the USB port

After every power-on, 8 bytes were already waiting on the CDC data endpoint before the first command: `84 A9 61 00 02 20 17 01`. `84 A9 61` is the sync header of the stock's internal module protocol, the one it uses toward the tuner (Aram's notes). The plan's helper logs them as STALE and they don't affect the replies.

## Outside the plan: a mic PTT press with TX-EN off

Found between A5 runs, then measured with the SWD poller. Not one of the plan's tests.

- With TX-EN off, a hand-mic PTT press shows TX DISABLE (this unit's text for the plan's NO TX), and the speaker clicks once. Once, with no debug session open, the supply current then rose from 0.38-0.39 A to 1.90 A and stayed there, with only TX DISABLE on the screen and receive still running, until the radio was rebooted. That is about 18.2 W more ((1.90 - 0.385) A x 12.0 V), nothing visibly transmitting.
- With the SWD poller running, two presses gave this order (times from the poller):

| Time after PG10 low (PTT) | Change |
|---|---|
| +15 ms | PA9 high (GPIOA ODR `8100` to `8300`), the V/UHF PA enable; I/O expander 6's low nibble from 4 to 7 (the V/UHF tuner source code) and expander 5 bit 14 cleared, the start of the stock's key-up |
| +49 ms (first press only) | PB12 high (GPIOB ODR `2400` to `3400`); PB1 stayed low; both DAC1 outputs stayed 0 |
| within about 20 ms more | brown-out: garbage, then reset values, then a normal boot |

  The second press browned out within one poll (under 20 ms) of PA9 going high.

- Reading, with what was and wasn't seen: over SWD, PA9 went high about 15 ms after PG10 went low, but both polled presses then browned out (the first about 70 ms after PG10), so a refusal with PA9 still high was never observed. The 1.90 A latch was seen only on a press with no debugger, when PA9 wasn't read. The likeliest account (inference) is that the mic-PTT handler raises PA9 before the TX request checks TX-EN and a refused request doesn't lower it, leaving the V/UHF PA enabled until a reboot. That fits what `docs/reports/stock-377.md` found by reading V3.7.2 (PA9 set at the press, `0x0809529c`) and V3.7.7 (removed). The PA9 write at the press is measured; the latch mechanism is not.
- Both presses with an openocd session open browned out; with no debug session, the same PTT keyed normally at the 2, 1 and 0 W steps and the current fell back to 0.36-0.38 A at release. Later (A2) a key-up with no debug session browned out too, at the cold-boot frequency, and a clean key-up at 146.550 MHz drew the supply's full 3 A at the lowest step. So the likeliest cause is the radio wanting more than the supply's 3 A at PA turn-on, not the debug session; not proven.
- TX-EN came back ON with no one setting it, at some point around the two brown-outs. It had been set OFF at about 19:10 and survived several normal power-cycles before. So the no-debugger key-ups above were real transmissions into the load. It was set OFF again.

What this changes for the plan:

- Rule 10 holds only partly on V3.7.2: TX-EN off refuses the transmission, but not the mic press's PA9 write. An RTS key attempt doesn't make that write (A5, (1, 1) and (0, 1): TX DISABLE, no current rise); a CAT 0x07 key attempt is untested.
- After any unplanned reset, check TX-EN before going on.
- No key-up, and no PTT press, while openocd is connected.

## Steps not run, and why

- R0-R8: not part of this session's scope (DTR and RTS first, on Aram's call). A1 repeats R0 and R1.
- C1-C6: not started.
- End of the session: done. TX-EN off and NFM restored by hand; the last 0x0B matched the session's first except d17-d20 (supply voltage and time, which the plan expects to move); then a normal power-off.
