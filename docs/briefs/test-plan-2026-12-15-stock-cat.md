# Test plan, 15 Dec 2026: the stock CAT protocol on a stock PMR-171

A bench plan for an agent and Aram to settle where OpenPMR's notes on the stock CAT protocol and Aram's PMR_171 notes disagree. The radio is Aram's second PMR-171, still on the stock firmware (OpenPMR never installed on it). Nothing here has been run.

Sources, read as data: OpenPMR at `origin/master` dcc9fd1b; Aram's PMR_171 repository (`aramder/PMR_171`) at 5558a9f, its `docs/` and two files in `tests/`. Every file:line below is at those commits. PMR_171 paths are relative to that repository's `docs/` unless they start with `tests/`.

Evidence labels: S, static reading of a stock image; M, measured on a radio; C, a capture of the maker's software; Man, the maker's manual; Src, reading of source code (UHSDR, OpenPMR); I, inference, not verified. Every expected value below carries one.

Every frame below was built with the helper's `frame()` in 2.5 and is given in hex, so the bench sends it as written. The CRC routine was checked against the standard check value ("123456789" gives 0x29B1) and against a reply the radio sent: the 0x44 frame in PMR_171's `tests/test_read_sequence.py:55` ends `C7 02`, and the routine gives 0xC702 (M, PMR_171's capture; check run 15 Dec 2026).

## 0. Safety rules (every step)

1. Dummy load first. The dummy load is on the antenna jack before the radio is powered on, and it stays on while the radio is on. Nobody removes or moves it with the radio on, not even between tests. Before each power-on the human says "load on" and the agent logs it.
2. One jack, one band. The session frequency is in the band of the jack with the load: the V/UHF jack (74-520 MHz, `docs/stock-firmware.md:7`) at 146.550 MHz NFM, or the HF jack (100 kHz-74 MHz) at 7.165 MHz NFM, the frequency of OpenPMR's stock key-ups (`docs/reports/tx-selftest-9dec.md:21`). Both are inside the ham bands (CONTRIBUTING.md § Checks). Before each key-up the human reads the frequency and mode on the screen and confirms them. If a second load is free, put it on the other jack too.
3. Lowest power. Set by hand before the session: the low power range and its lowest step. Record what the screen shows. This plan never sends 0x28 or 0x2C.
4. Every key-up under 3 s, bounded by the script's clock. T0 is the frame or line change that can key. The script lowers RTS or sends the unkey frame by T0 + 1.5 s, reads 0x0B d0 at T0 + 1.8 s, and runs the abort at T0 + 2.0 s unless d0 is 00 and the human reports no TX. The abort, in this order:
   1. Drop DTR and RTS (line state 0x0000).
   2. Send the unkey frame: `A5 A5 A5 A5 04 07 01 99 EA` (0x07 01) until test B settles the polarity; after B, the value B showed to unkey.
   3. If the TX indication is still on 1 s later, the human holds Power for 3 s. If the radio doesn't answer the key, switch the supply off, and take out the battery if one is fitted.

   The human can say "abort" at any time; the agent then runs 1 and 2 at once.
5. Power-cycle where a test says so, and between test groups: hold Power 3 s, wait until the screen is dark, wait 5 s, power on, wait 10 s after the main screen shows. A normal power-off saves the settings, CAT changes included (`docs/stock-firmware.md:208`), so restore any setting a test changed before the power-off.
6. No fuzzing. Send only the frames written here, each as one write. Never send 0x0C (powers off, `firmware/cat/cat_dispatch.c:247-250`), 0x50 or 0x51 (a swept range that keys TX), 0x55-0x64 (calibration, saved at the next power-off), 0x65 (factory flag) or 0x67 (model id) (`docs/stock-firmware.md:207-208,213`). Also never send 0x00 (keys TX, `docs/reports/cat-trace.md:22`), 0x40 or 0x43 (channel writes, `docs/stock-firmware.md:202,207`), 0x08, 0x21, 0x45 or 0x49. No step needs any of them. 0x07 goes out only in the steps marked [KEYS TX] and in the abort.
7. Settings recorded before the session and restored after (2.3). The session's first and last 0x2E and 0x0B replies are compared byte for byte.
8. The human watches the TX indication in every step, keying or not, and reports any click. With the TX audio source at USB I/Q (0x2E byte 29 = 1, so `ts+0x131` = 2, `docs/reports/bw-cat-trace.md:32`), a CAT key-up can show 0 W (`docs/reports/fw-re-intake.md:29`, M on Aram's first unit). Trust the TX indication and 0x0B d0, not the power meter.
9. A human at the bench, hand near the Power key, for every [KEYS TX] step. Before each one the agent asks, in these words: "Key-up <test>.<step>: <what keys>, at most <time>. Load on, <frequency>, lowest power. OK?" It waits for a yes for that key-up (CONTRIBUTING.md § Checks; `docs/maintainers/aramder.md`). One yes covers one key-up. No yes, no key-up.
10. TX-EN off outside the keying steps (added by this plan). SET › TX-EN off refuses keying and CAT TX and shows NO TX (`docs/stock-firmware.md:108`, S). Run every step not marked [KEYS TX] with TX-EN off; turn it on by hand just before a keying test and off after it. The cost: a key attempt then shows as NO TX, not as RF (I). That is still a sign that something tried to key. TX-EN's first enable after a reset stamps the RTC date (same line); that has no effect on these tests.
11. Other links quiet. No Bluetooth app or Bluetooth mic connected: the mic's frames press and release PTT (`docs/reports/uart-trace.md:30`). Network cable out. RS-232 cable out except in R8. SET › GPS_TRANS off. Replies go to whichever link sent CAT bytes last (`docs/stock-firmware.md:224`).
12. Host quiet. On Linux, stop ModemManager before the radio is powered on: it opens new ttyACM ports and writes AT strings, and each open raises DTR and RTS (I, ModemManager's usual behavior). Set the radio's USB sound card to profile off, so nothing streams to it; SET › VOX_EN keys TX on USB audio (`docs/stock-firmware.md:121`) and is off for the session anyway. No terminal program opens `/dev/ttyACM0` while the radio is on (2.2).
13. Stop rule. Anything unexpected (a key-up nobody asked for, a reply that doesn't parse, a crash, heat, a smell, a click with no cause) ends the session: abort, power off, log it, and talk before going on.

## 1. Purpose and the questions it answers

| Q | Question | Conflict | Tests | OpenPMR file:line it would correct or confirm | PMR_171 file:line it would correct or confirm |
|---|---|---|---|---|---|
| 1 | Does the stock answer CAT on USB with DTR and RTS low? | conflict 2 | R0-R2, A1, A5 | `docs/reports/test-record.md:69` (C11 assumes it, "not yet"); `docs/reports/usb-trace.md:13`; `docs/protocol.md:165` | `Dtr_Rts_Fix.md:5,49-57,114`; `UART_Reverse_Engineering_Report.md:161-163,309-311,1025-1035`; `README.md:84-85` (repository root) |
| 2 | Does an RTS rise key the stock, does it stay keyed while RTS is high, does the fall unkey, and is it the edge or the level? | conflict 2 | A1 (A1b), A2, A3 | `docs/stock-firmware.md:98`; `docs/reports/fw-re-intake.md:30`; `docs/reports/tx-selftest-9dec.md:21`; `STATUS.md:55`; `pmr171/pmr171/transport.py:5-8,48`; `web/link.js:264-272`; `web/README.md:90`; `app/src/serial.rs:1-2,118-124` | `Dtr_Rts_Fix.md:43,57` (clicks read as an interlock); `UART_Reverse_Engineering_Report.md:365-368` |
| 3 | Does DTR key a CW carrier while RTS holds CAT PTT? | new question | A4 | `docs/reports/oproto-usb.md:19` (UHSDR, Src); nothing for the stock in `docs/stock-firmware.md:201` | none (not covered) |
| 4 | Which 0x07 value keys? | conflict 1 | B | `docs/reports/cat-trace.md:29`; `docs/stock-firmware.md:211`; `firmware/cat/cat_proto.h:48`; `firmware/cat/cat_dispatch.c:188,217-224`; `pmr171/pmr171/protocol.py:61,275-277` | `Pmr171_Protocol.md:98` |
| 5 | Does polling 0x2E or 0x2D crash a cleanly opened stock, and if so, what triggers it? | conflict 3 | C1-C6 | nothing recorded yet: a new line in `docs/stock-firmware.md` §4 (by :200), and the stock-facing jobs at `STATUS.md:105,107`; `pmr171/pmr171/protocol.py:280-285` | `CRITICAL_Command_Crash_Analysis.md:19-31,39-71,186-199,246-263,277`; `Command_0x2E_Test_Results.md:110-125` |
| 6 | What is the 0x2E byte layout? | conflict 4 | R6 (test E) | `docs/reports/bw-cat-trace.md:32,41`; `firmware/cat/cat_status.c:92-124` and `cat_status.h:63-72`, which use the manual's order at bytes 10, 11, 13, 17-21 and so disagree with bw-cat-trace.md:32 (a conflict inside OpenPMR) | `Command_0x2E_Test_Results.md:58,69,76`; `Command_Cross_Reference_Analysis.md:76-107` |
| 7 | Smaller: 0x0B length (D1), 0x0A arity (D2), 0x39 on USB (D3), 0x27 (D4), 0x33 (D5), bad CRC, echo length | §2 | R1-R7 | `firmware/cat/cat_status.h:19` (says 27 data bytes with LEN 0x1B; `cat_status.c:57` and `cat-trace.md:32` say 24); `firmware/cat/cat_dispatch.c:7-10,239-242`; `firmware/cat/cat_proto.h:28-31` (says the USB 0x39 frame ends in a CRC; `docs/stock-firmware.md:204` and `docs/reports/spectrum-trace.md:21` say 2 unset bytes); `docs/reports/bw-cat-trace.md:27`; `docs/reports/cat-trace.md:13,17` | `Command_Cross_Reference_Analysis.md:194,234,335`; `Pmr171_Protocol.md:81-87,103-106`; `UART_Reverse_Engineering_Report.md:313-317,1048-1052`; `Command_0x2E_Test_Results.md:76` |
| 8 | Is UART7 the RS232 jack at 9600 (optional)? | §2, RS-232 row | R8 | `docs/stock-firmware.md:220`; `docs/hardware-reference.md:622`; `pmr171/pmr171/transport.py:8` (says the CAT UART auto-bauds) | none (not covered) |

## 2. Equipment and setup

### 2.1 Equipment

- Radio: the second PMR-171, stock firmware, on its own bench supply (record the voltage and current limit; `docs/maintainers/aramder.md` asks for 2 A or more). Record whether a battery is fitted.
- Dummy load rated well above the radio's power: record its make, model and rating. It's the only RF gear on the bench: no signal generator, spectrum analyzer or wattmeter. Power readings come only from the radio's own meter, and rule 8 applies to them.
- Host: a Linux PC. A data-capable USB-C cable straight to a host port, no hub. Record the cable (make, length).
- For R8 only: a USB to RS-232 adapter and the cable to the radio's RS232 jack (`docs/stock-firmware.md:37`). Record the adapter chip, the cable and its pinout.
- No SWD probe. Steps that need one are marked "SWD" and are skipped.
- Software: python3 with pyusb and libusb-1.0; pyserial (for A1b and the Windows notes); the usbmon kernel module, read as text or with Wireshark.

### 2.2 How a host sets DTR and RTS

The radio sees the two lines only as USB SET_CONTROL_LINE_STATE requests to interface 0: bmRequestType 0x21, bRequest 0x22, wValue bit 0 DTR and bit 1 RTS (`docs/reports/usb-trace.md:13,31`, S; UHSDR keeps each request's two bits, `uhsdr/mchf-eclipse/drivers/usb/app/usbd_cdc_if.c:276-281`, Src). usbmon (Linux) or USBPcap (Windows) logs each request with its time: that capture is the measured record of the line state for every test.

- Linux, the tty (`/dev/ttyACM0`): the kernel raises DTR and RTS when the port opens with a non-zero baud, before the program can act, and drops both at the last close (HUPCL, on by default) (I, from how the Linux tty and cdc-acm drivers behave; A1b measures it). So pyserial's preset (below) still gives a short high pulse at every open: a 0x0003 request, then 0x0000. The stock keys on an RTS rise (`docs/reports/fw-re-intake.md:30`, M), so on Linux a tty open is never a "lines low" open.
- Linux, pyusb (the method this plan uses): detach `cdc_acm` and use the bulk endpoints directly. No line request goes out unless the script sends one, so the radio keeps the line state it has had since power-on (I: assumed both low). Each line change is one explicit request, logged by the helper and by usbmon.
- Windows, pyserial: construct `Serial` with no port, set the lines, then assign the port and open. pyserial passes the preset states in the DCB when it opens the port, so the lines should never go high (I: not verified with usbser.sys; capture with USBPcap to confirm):

  ```
  s = serial.Serial()
  s.dtr = False
  s.rts = False
  s.port = "COM3"
  s.baudrate = 115200
  s.timeout = 0
  s.open()
  ```

- Plain `serial.Serial(port, baud)` opens with both lines high (pyserial's default) and changes them only after the open. PMR_171's scripts did that (`tests/test_dtr_rts.py:56-69`, `tests/test_quick.py:36-38`; `UART_Reverse_Engineering_Report.md:1028-1034`), and so does OpenPMR's `pmr171/pmr171/transport.py:48`.
- Web Serial and serialport-rs (OpenPMR's web app and native app): the OS raises both lines at open, then the program lowers RTS (`web/link.js:271-272`; `app/src/serial.rs:118-124`). On a stock radio with RTS PTT on, that's an RTS rise at every open (I).

### 2.3 Record before the session, restore after

| Item | Where | Before | After |
|---|---|---|---|
| Firmware version | SET › FW-VERSION (`docs/stock-firmware.md:128`); ABOUT › HW, SW (:130). Write it beside every result: OpenPMR's static reading is of V3.7.6 and Aram's first unit ran V3.7.2 (`docs/reports/fw-re-intake.md:3`) | | |
| Serial number | ABOUT › SN. Local log only, never in this repository (CONTRIBUTING.md § Reporting a bug) | | |
| TX-EN | SET › TX-EN (:108); off except in keying tests (rule 10) | | |
| TOT-TIMER | SET › TOT-TIMER (:117); set to 40 s, its shortest | | |
| VOX_EN | SET › VOX_EN (:121); set off | | |
| GPS_TRANS | SET › GPS_TRANS (:125); set off | | |
| HAM_AERA | SET › HAM_AERA (:127); record only; TX is refused outside its bands | | |
| USB / SDR | RF long press (:141) | | |
| Power | power range and step: lowest, set by hand | | |
| Mode and frequency | the session frequency (rule 2) | | |
| CW settings | BAND long press (`docs/stock-firmware.md:12,147-150`): KEY MODE, TX-RX, STF, STG, speed, decode, threshold, training | | |
| AF and DSP | volume, NR on or off, NB on or off, NR threshold, IF gain, as the panels show them | | |
| PTT via virtual RTS (OpenPMR's setting 409, the stock's `ts+0x297`) | no row in the stock's menu (`docs/stock-firmware.md` §3 has none); readable only by SWD (`docs/reports/tx-selftest-9dec.md:21`). Without a probe, log "unknown"; A2 shows whether RTS keys. This plan never changes it | unknown | unchanged |
| Other links | Bluetooth, network, RS-232: disconnected (rule 11) | | |
| Host | OS and kernel (`uname -r`), python, pyusb, libusb and pyserial versions; ModemManager stopped; sound card profile off | | |
| Machine record | the first 0x0B reply (R2) and the first 0x2E reply (R6 step 1); read again at the end (section 4, End) | | |

### 2.4 Host setup (Linux)

1. Before the radio is powered on: `sudo systemctl stop ModemManager` (or a udev rule setting `ENV{ID_MM_DEVICE_IGNORE}="1"` for 5680:5740). Check that brltty isn't running.
2. `sudo modprobe usbmon`.
3. Load on, then power on the radio. `lsusb -d 5680:5740` gives the bus and device numbers (ids from `docs/reports/usb-trace.md:23`). Record the product string; the stock's is "USB  PMR-171" with two spaces (`usb-trace.md:26`).
4. In a second terminal, start the capture for the test: `sudo cat /sys/kernel/debug/usb/usbmon/<bus>u > usbmon-<test>.txt` (or Wireshark on `usbmon<bus>`). A line request shows as `s 21 22 000N 0000 0000 0`, where N = 2 x RTS + DTR.
5. `pactl list cards short`, then `pactl set-card-profile <the radio's card> off`.
6. Run the helper (2.5) as root, or with a udev rule that gives the user the device. Don't open `/dev/ttyACM0` with anything (screen, minicom, cat, stty) while the radio is on: each open raises both lines (2.2).
7. Keep `bench.log` and the usbmon file of each test.

### 2.5 Bench helper (Linux, pyusb)

Written for this plan; not part of OpenPMR. Save it on the bench machine as `pmrbench.py`, outside any repository. It sends no line request unless `lines()` is called. Before each send it reads and logs any bytes already waiting (PMR_171 found stale bytes spoiled reads unless the input was cleared first, `Dtr_Rts_Fix.md:158-175`, M).

```
"""Bench helper for docs/briefs/test-plan-2026-12-15-stock-cat.md (Linux, pyusb). Not part of OpenPMR."""
import time
import usb.core
import usb.util

VID, PID = 0x5680, 0x5740          # stock USB ids (docs/reports/usb-trace.md:23)
EP_OUT, EP_IN = 0x01, 0x81         # CDC data interface 1, bulk 64 B (usb-trace.md:31)
LOG = "bench.log"


def crc16(b):                      # CRC-16/CCITT-FALSE (hardware-reference.md:608)
    c = 0xFFFF
    for x in b:
        c ^= x << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def frame(cmd, data=b""):          # A5 A5 A5 A5, LEN = len(data) + 3, CMD, DATA, CRC high, low
    body = bytes([len(data) + 3, cmd]) + bytes(data)
    c = crc16(body)
    return b"\xA5" * 4 + body + bytes([c >> 8, c & 0xFF])


assert crc16(b"123456789") == 0x29B1
assert frame(0x27).hex() == "a5a5a5a503271cd9"
assert crc16(bytes.fromhex("1d440000010101010000000100000001010000000000500000000001")) == 0xC702


def log(tag, text):
    t = time.time()
    line = time.strftime("%H:%M:%S", time.localtime(t)) + ".%03d %s %s" % (int(t * 1000) % 1000, tag, text)
    print(line)
    with open(LOG, "a") as f:
        f.write(line + "\n")


class Radio:
    """Talks to the CDC data endpoints directly. It sends no line-state request unless lines() is called."""

    def __init__(self):
        self.d = usb.core.find(idVendor=VID, idProduct=PID)
        if self.d is None:
            raise SystemExit("radio not found: check lsusb for 5680:5740")
        for i in (0, 1):
            if self.d.is_kernel_driver_active(i):
                self.d.detach_kernel_driver(i)
            usb.util.claim_interface(self.d, i)
        log("OPEN", "pyusb, cdc_acm detached, no line-state request sent")

    def lines(self, dtr, rts):     # SET_CONTROL_LINE_STATE (class request 0x22) to interface 0
        self.d.ctrl_transfer(0x21, 0x22, (int(rts) << 1) | int(dtr), 0, None)
        log("LINES", "dtr=%d rts=%d" % (dtr, rts))

    def read(self, seconds):
        out = b""
        end = time.time() + seconds
        while time.time() < end:
            try:
                out += bytes(self.d.read(EP_IN, 64, timeout=50))
            except usb.core.USBTimeoutError:
                pass
        return out

    def send(self, hexstr, wait=1.0):
        stale = self.read(0.05)
        if stale:
            log("STALE", stale.hex(" ").upper())
        b = bytes.fromhex(hexstr)
        self.d.write(EP_OUT, b)
        log("TX", b.hex(" ").upper())
        rx = self.read(wait)
        log("RX", ("%d B: " % len(rx) + rx.hex(" ").upper()) if rx else "(none)")
        return rx

    def close(self):
        for i in (0, 1):
            usb.util.release_interface(self.d, i)
            try:
                self.d.attach_kernel_driver(i)
            except usb.core.USBError:
                pass
        log("CLOSE", "interfaces released, no line-state request sent")


UNKEY = "A5 A5 A5 A5 04 07 01 99 EA"   # 0x07 01, unkey by OpenPMR's reading; set from test B's result after B


def abort(r):                      # safety rule 4: lines low, the unkey frame, then the human powers off if TX still shows
    r.lines(0, 0)
    r.send(UNKEY, wait=0.3)
    log("ABORT", "lines low, unkey sent: power off now if TX still shows")
```

For a keying step the agent writes a short script on top of this with the timings of that step, so the clock, not a person, ends the key-up (rule 4). Frames that depend on a value read during the session (the restores in R6 and R7) are built with `frame()` and logged before they are sent.

## 3. Results template

### 3.1 Log format

One log per test. The first line gives the date, the time zone, the firmware version, the test and who is at the radio. Then one entry per line: HH:MM, with seconds and milliseconds for byte lines, then a tag, then the content. Times are local, America/Los_Angeles (`docs/maintainers/aramder.md`).

```
2026-12-16, America/Los_Angeles (UTC-8), stock V3.7.x, test A2, Aram at the radio
14:05      OBS   load on; 146.550 MHz NFM; lowest step, screen shows "..."; TX-EN on
14:05:12.410 OPEN  pyusb, cdc_acm detached, no line-state request sent
14:05:13.002 LINES dtr=1 rts=0
14:05:14.010 TX    A5 A5 A5 A5 03 0B F9 37
14:05:14.026 RX    32 B: A5 A5 A5 A5 1B 0B 00 ...
14:05      OBS   TX indication off, no click
14:06      ASK   "Key-up A2.3: RTS rise with DTR high, at most 2.0 s. Load on, 146.550 MHz, lowest power. OK?" Aram: yes
14:06:02.500 LINES dtr=1 rts=1   (T0)
14:06      OBS   TX on at T0, relay click
```

Tags: OPEN, CLOSE, LINES, TX (bytes sent), RX (bytes received, with the count), STALE (bytes waiting before a send), OBS (what the human sees or hears), ASK (the keying question and the answer), ABORT, PWR (power off or on), NOTE. Keep the usbmon file beside the log; its line requests should match the LINES entries one for one.

### 3.2 Per-test table

Copy one per test, with a header line: test, date, firmware version, TX-EN state, setting 409 (if known), operator.

| Step | Sent (hex) or action | Expected, OpenPMR (label, source) | Expected, PMR_171 (label, source) | Observed bytes | TX indication, click, screen | 0x0B d0 | Verdict |
|---|---|---|---|---|---|---|---|
| | | | | | | | |

Verdict is one of: OpenPMR right, PMR_171 right, both wrong, inconclusive (say why), skipped (say why).

## 4. The tests, in run order

| Order | Test | Can key | Power-cycle first | TX-EN |
|---|---|---|---|---|
| 1 | R0 open with no line request | no | yes | off |
| 2 | R1 0x27 (D4) | no | no | off |
| 3 | R2 0x0B (D1) | no | no | off |
| 4 | R3 bad CRC | no | no | off |
| 5 | R4 0x0A arity (D2) | no | no | off |
| 6 | R5 0x39 on USB (D3) | no | no | off |
| 7 | R6 0x2E layout (test E) and echo length | no | no | off |
| 8 | R7 0x33 (D5) | no | no | off |
| 9 | R8 RS-232 at 9600 (optional) | no | no | off |
| 10 | A1 replies with both lines low | no | yes | off |
| 11 | A5 the four line states | no | yes, before each | off |
| 12 | A2 RTS keying | [KEYS TX] | yes | on |
| 13 | B 0x07 polarity | [KEYS TX] | yes | on |
| 14 | A3 edge or level (after B) | [KEYS TX] | yes | on |
| 15 | A4 DTR in CW (only if A2 keyed) | [KEYS TX] | yes | on |
| 16 | C1-C4 polling, lines low | no | yes, before each | off |
| 17 | C5 polling with lines high, then dropped | no | yes | off |
| 18 | C6 polling while keyed by RTS (only if A2 keyed and C2-C5 passed) | [KEYS TX] | yes | on |
| 19 | End: restore and final reads | no | no | as found |

Two ordering choices, both for safety. A3 runs after B, because it needs a known unkey frame. C's keyed case is split into C5 (lines high, TX-EN off) and C6 (keyed), so the line drop and the keying are tested apart.

Rate rule until C passes: at least 1 s between any two frames, and at least 5 s between any two 0x2E or 0x2D requests (PMR_171's rule, `CRITICAL_Command_Crash_Analysis.md:186-187`).

Expected replies used below (S, from the static layout; CRC computed):

- 0x27: `A5 A5 A5 A5 04 27 00 8F 2D` (9 bytes).
- 0x0B: 32 bytes, `A5 A5 A5 A5 1B 0B`, 24 data bytes, 2 CRC bytes. d0 TX flag, d1 d2 the modes, d3-d6 VFO A frequency big-endian (146,550,000 Hz is `08 BC 2C F0`; 7,165,000 Hz is `00 6D 54 48`), d17 the supply in 100 mV steps, truncated (`firmware/cat/cat_status.c:34-57`; `cat_status.h:20-36`).
- 0x2E: 38 bytes, `A5 A5 A5 A5 21 2E`, 30 data bytes, CRC (`cat_status.h:63`; 30 data bytes measured, `Command_0x2E_Test_Results.md:31`, M).
- 0x2D: 10 bytes, `A5 A5 A5 A5 05 2D`, 2 data bytes, CRC (`docs/reports/cat-trace.md:38`).
- 0x41 channel 0: 34 bytes, `A5 A5 A5 A5 1D 41 00 00`, 24 more data bytes, CRC (`cat-trace.md:42`; `Pmr171_Protocol.md:214-225`, M per `UART_Reverse_Engineering_Report.md:16-27`).
- 0x07: `A5 A5 A5 A5 04 07 00 89 CB` after a key, `A5 A5 A5 A5 04 07 01 99 EA` after an unkey (`cat-trace.md:29`); an echo instead when the stock's session word is 1 (same line), whose length can be stale (`cat-trace.md:17`).

### R0. Open with no line request

Preconditions: safety setup done (2.3, 2.4); load on; TX-EN off; session frequency; lowest power. Power-cycle, with usbmon running from before power-on.

1. In python: `from pmrbench import *; r = Radio()`.
2. Check usbmon: no `s 21 22` line since the radio enumerated. The human checks the TX indication: off.

Meaning: this is the "lines never raised" state that R1-R7 run in. A line request in usbmon means something else opened the port (ModemManager, a terminal): stop and fix the host (rule 12).

### R1. 0x27, device type (D4)

1. Send `A5 A5 A5 A5 03 27 1C D9`.

| Outcome | Means |
|---|---|
| `A5 A5 A5 A5 04 27 00 8F 2D` | OpenPMR right (`docs/stock-firmware.md:202`, `cat-trace.md:36`, S). PMR_171's "Model/FW Data" reply (`UART_Reverse_Engineering_Report.md:313-317`) is a template, not a capture, and is wrong |
| a longer reply | PMR_171's template supported; log every byte |
| no reply | the stock may gate replies on the lines: go to A1 at once, then A5 |

Any reply here also answers Q1 for "lines never raised"; A1 repeats it after a fresh power-cycle.

### R2. 0x0B, status length (D1)

1. Wait 1 s. Send `A5 A5 A5 A5 03 0B F9 37`.
2. Check the CRC. Decode d0-d23 and compare with the screen: mode, frequency, supply voltage.

| Outcome | Means |
|---|---|
| 32 bytes, LEN 0x1B, 24 data bytes, d0 = 00 | OpenPMR's code right (`cat_status.c:57`, `cat-trace.md:32`, S). The comment at `cat_status.h:19` ("27 data bytes, LEN 0x1B") is wrong: LEN 0x1B is 24 data bytes |
| about 80 data bytes | the manual's reading (`Command_Cross_Reference_Analysis.md:194,335`, Man) supported; OpenPMR's layout needs a new trace |
| d0 = 01 | the radio thinks it is transmitting: abort, stop (rule 13) |

### R3. Bad CRC

1. Wait 1 s. Send `A5 A5 A5 A5 03 27 1C D8` (0x27 with the last CRC byte off by one).
2. Wait 1 s. Send `A5 A5 A5 A5 03 27 1C D9` (good), to show the link still works.

| Outcome | Means |
|---|---|
| no reply to 1, `27 00` reply to 2 | OpenPMR right: a bad CRC is dropped with no reply (`cat-trace.md:13`, `docs/stock-firmware.md:200`, S); now M |
| a reply to 1 | the stock doesn't check the CRC on 0x27: note it; every malformed frame may then act |

### R4. 0x0A, mode with one byte or two (D2)

Preconditions: R2 done.

1. By hand, set the mode to USB. Wait 1 s, send 0x0B: d1 = 00.
2. Send `A5 A5 A5 A5 04 0A 01 EF B6` (one data byte, 1 = LSB). Log the echo. The human reads the mode on the screen. Wait 1 s, send 0x0B: d1, d2.
3. Only if step 2 changed nothing: send `A5 A5 A5 A5 05 0A 01 01 DC 54` (A LSB, B LSB). The human reads the mode. Wait 1 s, send 0x0B: d1, d2.
4. Restore NFM: by hand, or with `A5 A5 A5 A5 05 0A 06 06 35 24` if step 3 worked. Wait 1 s, send 0x0B: d1 = 06.

| Outcome | Means |
|---|---|
| step 2 changes the mode to LSB | the manual right (`Pmr171_Protocol.md:103-106`, Man); `firmware/cat/cat_dispatch.c:239-242` (needs 2 bytes; Src, "said to follow the stock") changes |
| step 2 nothing, step 3 LSB | `cat_dispatch.c:239-242` right; `Pmr171_Protocol.md:103-106` changes to two bytes, VFO A then B |
| both nothing | inconclusive: check the echo; the stock echoes 0x0A (`cat-trace.md:31`, S) |

### R5. 0x39, spectrum on USB (D3)

1. Wait 1 s. Send `A5 A5 A5 A5 03 39 EF 26`. Read for 1.5 s.
2. Count the bytes and log the first 6 and the last 2. Compute `crc16()` over bytes 4 to 517 (the 514 bytes from the 00) and compare with bytes 518-519.

| Outcome | Means |
|---|---|
| 520 bytes, `A5 A5 A5 A5 00 39`, last 2 bytes not the CRC | `docs/stock-firmware.md:204` and `docs/reports/spectrum-trace.md:21` right (S); `firmware/cat/cat_proto.h:28-31` ("CRC-16/CCITT-FALSE high, low over the 514 bytes") changes |
| 520 bytes, last 2 bytes are the CRC | `cat_proto.h:28-31` right; `stock-firmware.md:204` and `spectrum-trace.md:21` change |
| `7E 7E 7E 7E` and 80 or 256 bytes | the manual's form (`Pmr171_Protocol.md:81-87`, Man) on USB too; all three OpenPMR lines change |

### R6. 0x2E layout (test E) and echo length

Each 0x2E request is `A5 A5 A5 A5 03 2E 8D F0`, at least 5 s after the last 0x2E or 0x2D. Each reply should be 38 bytes. Record every one in full.

1. Baseline. Send 0x2E. Record bytes 0, 7, 11, 21 and 29. Byte 29 is the TX audio source minus 1 by OpenPMR's reading (`docs/reports/bw-cat-trace.md:32`, S); it matters for A2-A4 (rule 8).
2. Echo length. Build the 0x0D frame with the baseline volume (byte 0) with `frame(0x0D, [byte0])`, so nothing changes, and send it 1 s after step 1's 0x2E reply, with no other frame between them. Log the byte count. Wait 1 s, send 0x0B, then the same 0x0D frame again; log the count.
   - OpenPMR (S, medium, `docs/reports/cat-trace.md:17`; `firmware/cat/cat_dispatch.c:7-10`): an echo is sent with the previous reply's LEN + 5 bytes, so 38 bytes after a 0x2E and 32 after a 0x0B, not 9 (I: the bytes past the 9th are stale).
   - PMR_171 (M): "read responses contained echoed command bytes" (`UART_Reverse_Engineering_Report.md:1048-1052`); stale bytes spoiled reads (`Dtr_Rts_Fix.md:158-175`). 38 and 32 would explain both.
3. Key mode, 0x2F (byte 21). For each value, send it, wait 5 s, send 0x2E, read byte 21:
   - `A5 A5 A5 A5 04 2F 00 06 84` (AUTO-L)
   - `A5 A5 A5 A5 04 2F 01 16 A5` (AUTO-R)
   - `A5 A5 A5 A5 04 2F 02 26 C6` (KEY)
   - OpenPMR (S, `bw-cat-trace.md:25,32,41`): byte 21 reads 1, 2, 0. The manual's order and OpenPMR's own encoder (`firmware/cat/cat_status.c:115`, raw) predict 0, 1, 2.
   - Restore: the KEY MODE recorded in 2.3, with the 0x2F frame above that matches it (AUTO-L 00, AUTO-R 01, KEY 02). Check the CW panel by hand.
4. NR threshold, 0x1E, and the NR switch, 0x19 (byte 11). Each followed by 5 s and a 0x2E; after each 0x19 also a 0x0B, whose d12 shows NR or NB on (`cat_status.h:26`):
   - `A5 A5 A5 A5 04 1E 64 1C 02` (threshold 100)
   - `A5 A5 A5 A5 04 1E A0 85 CA` (threshold 160)
   - `A5 A5 A5 A5 04 19 01 B9 96` (NR on)
   - `A5 A5 A5 A5 04 19 00 A9 B7` (NR off)
   - OpenPMR (S, `bw-cat-trace.md:32`, "NR strength"; `docs/stock-firmware.md:203`, 0x2E reads back 0x0D-0x17 and 0x1E-0x20): byte 11 follows 0x1E (100, then 160) and doesn't move with 0x19. PMR_171 (Man, `Command_0x2E_Test_Results.md:58`): byte 11 is NR on or off, so it reads 1 then 0 with 0x19 and doesn't move with 0x1E. PMR_171's 160 (0xA0, `Command_0x2E_Test_Results.md:31`) is inside 0x1E's 1-200 range (`Command_Cross_Reference_Analysis.md:213`).
   - Restore: 0x1E with the baseline byte 11 (if step 4 showed byte 11 follows 0x1E), and 0x19 with the NR state recorded in 2.3. Build both with `frame()`.
5. Speaker volume, 0x0D (byte 0), the control: both orders put volume at byte 0.
   - `A5 A5 A5 A5 04 0D 05 36 A5` (5), 5 s, 0x2E: byte 0 = 5.
   - `A5 A5 A5 A5 04 0D 0F 97 EF` (15), 5 s, 0x2E: byte 0 = 15.
   - Restore: `frame(0x0D, [baseline byte 0])`.
6. IF gain, 0x14 (byte 7):
   - `A5 A5 A5 A5 04 14 14 8D 5E` (20), 5 s, 0x2E.
   - `A5 A5 A5 A5 04 14 3C 28 34` (60), 5 s, 0x2E.
   - OpenPMR (S, `bw-cat-trace.md:32`, "AGC threshold+20"; `cat_status.c:101`, if_gain + 0x14): byte 7 = 40, then 80. The manual (`Command_0x2E_Test_Results.md:54`, Man): 20, then 60.
   - Restore: `frame(0x14, [baseline byte 7 - 20])` if byte 7 read d0 + 20, else `frame(0x14, [baseline byte 7])`.
7. Final 0x2E: equal to the baseline, byte for byte.

| Outcome | Means |
|---|---|
| byte 21 = 1, 2, 0; byte 11 follows 0x1E; byte 7 = d0 + 20 | `bw-cat-trace.md:32` right; `firmware/cat/cat_status.c:92-124` and `cat_status.h:63-72` change at bytes 11, 13, 17-21 (and 10 if A/B); PMR_171's "invalid" bytes (`Command_0x2E_Test_Results.md:58,69`) are an NR strength and a stale key-mode byte |
| byte 21 = 0, 1, 2; byte 11 follows 0x19 | the manual's order right; `bw-cat-trace.md:32` changes; `cat_status.c` stays |
| mixed | per byte, as observed |

### R7. 0x33 (D5)

Preconditions: R6 baseline byte 29 is 00 or 01. If it's anything else, skip R7: 0x33 can set only 1 or 2 into `ts+0x131` (`bw-cat-trace.md:27`, S), so it couldn't put the value back.

1. Record RF long › USB/SDR from the screen (look only).
2. Send the other value. Baseline byte 29 = 01: send `A5 A5 A5 A5 04 33 00 40 9A`. Baseline 00: send `A5 A5 A5 A5 04 33 01 50 BB`. (Sending 1 to a unit that already holds 1, as PMR_171's did, `Command_0x2E_Test_Results.md:76`, would change nothing.)
3. Wait 5 s, send 0x2E: byte 29. Read RF long › USB/SDR again (look only).
4. Restore: send the 0x33 frame for the baseline value (00: `A5 A5 A5 A5 04 33 00 40 9A`; 01: `A5 A5 A5 A5 04 33 01 50 BB`). Wait 5 s, send 0x2E: byte 29 back to baseline; USB/SDR as in step 1.

| Outcome | Means |
|---|---|
| byte 29 follows, USB/SDR doesn't change | OpenPMR right: 0x33 sets the TX audio source `ts+0x131` (`bw-cat-trace.md:27,32`; `docs/stock-firmware.md:97`), not the USB format; `Command_Cross_Reference_Analysis.md:234` and `Command_0x2E_Test_Results.md:76` change |
| byte 29 follows and USB/SDR changes | the manual's name (`Command_Cross_Reference_Analysis.md:234`) right; `bw-cat-trace.md:27` and `docs/stock-firmware.md:203` ("an unknown 1-5 item") change |
| byte 29 doesn't follow | inconclusive; restore by hand from step 1 |

The TX audio source decides what a CAT key-up sends (`docs/reports/fw-re-intake.md:29`): confirm it is back at baseline before A2.

### R8. RS-232 at 9600 (optional)

Preconditions: R1-R7 done. Close the USB helper (`r.close()`; no line request goes out).

1. Connect the RS-232 cable. Open the adapter (`/dev/ttyUSB0`) at 9600 8N1. The adapter's own DTR and RTS don't reach the radio's processor: UART7 is set up on PF6/PF7 only (`docs/stock-firmware.md:220`, S; I that the jack carries no other line to it).
2. Send `A5 A5 A5 A5 03 27 1C D9` as one write. 8 bytes is neither 1 nor a multiple of 5, so the stock takes it as an A5 frame (`docs/reports/uart-trace.md:26`, S). Expect `A5 A5 A5 A5 04 27 00 8F 2D`.
3. Wait 1 s. Send `A5 A5 A5 A5 03 0B F9 37` (8 bytes). Expect 32 bytes.
4. Close the adapter and unplug the cable. Reopen the USB helper and send one 0x27 on USB, so replies come back to USB (`docs/stock-firmware.md:224`).

Never send a 5-, 10- or 15-byte frame on RS-232 (the 0x41 read is 10 bytes): a burst of that length goes to the FT-817 parser (`uart-trace.md:26`), where 0x08 keys TX (`uart-trace.md:25`). Don't try other bauds either: a wrong-baud burst can arrive as 1 byte, which also goes to the FT-817 parser (I).

| Outcome | Means |
|---|---|
| replies at 9600 | UART7 is the RS232 jack, now M (`docs/stock-firmware.md:220`, `docs/hardware-reference.md:622`, "most likely", "connector medium") |
| no reply | the jack is another port, or it needs a setting (both serial CAT links run only while `S`+0x454 is non-zero, `uart-trace.md:29`); log it, don't probe further |

With R8's reply at 9600, `pmr171/pmr171/transport.py:8` ("The CAT UART auto-bauds") is wrong for RS-232 (fixed bauds, `uart-trace.md:19`, S), and on USB the baud is ignored (`usb-trace.md:13`, S).

### A1. Replies with both lines low

Preconditions: power-cycle, usbmon running from before power-on, TX-EN off.

A1a, Linux, pyusb:
1. `r = Radio()`. No line request.
2. Send `A5 A5 A5 A5 03 27 1C D9`. Wait 1 s. Send `A5 A5 A5 A5 03 0B F9 37`. The human watches the TX indication and listens for a click.
3. `r.lines(0, 0)` (an explicit 0x0000 request). Wait 1 s. Send 0x27 and 0x0B again.
4. `r.close()`.

A1b, Linux, the tty with pyserial's preset (measures the open pulse):
1. With usbmon running: `s = serial.Serial(); s.dtr = False; s.rts = False; s.port = "/dev/ttyACM0"; s.baudrate = 115200; s.timeout = 0; s.open()`.
2. The human watches for NO TX or a click at the open. Send 0x27 (`s.write(bytes.fromhex("A5A5A5A503271CD9"))`) and read for 1 s.
3. `s.close()`. Note the usbmon requests at open and close, with their times.

A1c, Windows (only if a Windows host is used): A1b's steps with the preset code from 2.2 and USBPcap.

| Outcome | Means |
|---|---|
| A1a replies, no click | PMR_171's "both must be high" (`Dtr_Rts_Fix.md:49-57`) is wrong for USB CDC; OpenPMR's plan to open the stock with both low (`docs/reports/test-record.md:69`) works, as UHSDR's code suggests (`usbd_cdc_if.c:276-285,357`: no line gate on transmit, Src) |
| A1a no reply after two power-cycles | the stock gates replies on the lines, against UHSDR's code: run A5 to find the line, and stop before A2 |
| A1b usbmon shows 0003 then 0000 | the Linux open pulse is real (2.2); log its length in ms |
| A1b NO TX or a click at the open | the open pulse reached the PTT path, so RTS PTT (409) is on on this unit (I: TX-EN off shows NO TX on a refused key, `docs/stock-firmware.md:108`) |

### A5. The four line states, done cleanly

Preconditions: A1 done. TX-EN off (rule 10): with RTS PTT unknown, a raised RTS can't make RF. Order for this session, fixed before the start: (1, 0), (0, 0), (1, 1), (0, 1) as (DTR, RTS). Power-cycle before each.

For each pair:
1. `r = Radio()`. `r.lines(dtr, rts)` as the first and only line request.
2. Wait 600 ms. Send `A5 A5 A5 A5 05 41 00 00 12 18` (0x41, read channel 0). Read 1 s. The human watches for NO TX and a click.
3. `r.lines(0, 0)`, `r.close()`, power-cycle.

Expected: OpenPMR (S, `docs/stock-firmware.md:202`; `cat-trace.md:42`): a 34-byte 0x41 reply in all four. PMR_171 (M, `Dtr_Rts_Fix.md:49-57`): a reply only with (1, 1).

Why this differs from PMR_171's run: PMR_171's matrix scripts sent 0x43 with 24 zero bytes, not the 0x41 read (`tests/test_quick.py:25-30`; `tests/test_dtr_rts.py:23,40-47`); by OpenPMR's static reading 0x43 writes channel 0's DMR fields (`docs/stock-firmware.md:207`). They opened with both lines high and changed them after (`tests/test_dtr_rts.py:56-69`), so each "low" case began with a rise. `tests/test_quick.py` stops at the first success and tries both-high first (:59-69), so the four-line table in `Dtr_Rts_Fix.md:49-57` can't come from one run of it as written; `tests/test_dtr_rts.py` tries both-low first (:246-256). Which run made the table isn't recorded (I).

Channel 0's content goes in the local log only; redact its name in anything posted.

| Outcome | Means |
|---|---|
| a reply in all four | the matrix in `Dtr_Rts_Fix.md:49-57` was an artifact (the open-time rise, the 0x43 write, the power-cycles, or the stale-input fix, `Dtr_Rts_Fix.md:156-175`; I which one) |
| a reply only with (1, 1) | a real gate; A1a should have failed too: recheck A1 |
| a reply only when DTR is 1 | a DTR gate; OpenPMR's tools must open with DTR high and RTS low (as `web/link.js:272` and `app/src/serial.rs:123-124` already do) |
| NO TX or a click in the RTS = 1 cases | RTS PTT is on on this unit (I); A2 will key |

### A2. RTS keying with setting 409 as found [KEYS TX]

Preconditions: A1a got replies. R7 restored (TX audio source at baseline). Power-cycle. TX-EN on (by hand). TOT 40 s, VOX off, lowest power, load on, session frequency (rules 1-3). Aram at the radio.

1. `r = Radio()`. Send 0x0B `A5 A5 A5 A5 03 0B F9 37`: d0 = 00.
2. `r.lines(1, 0)` (DTR up). Wait 1 s. Send 0x0B: d0 = 00. The human watches: DTR alone shouldn't key (UHSDR keys on RTS only, `uhsdr/mchf-eclipse/drivers/cat/cat_driver.c:78-85`, Src).
3. Ask: "Key-up A2.3: RTS rise with DTR high; RTS falls at 1.5 s; abort at 2.0 s. Load on, <frequency>, lowest power. OK?" On a yes, [KEYS TX]:
   - T0: `r.lines(1, 1)`. The human watches the TX indication from T0 and listens for a click.
   - T0 + 0.5 s: send 0x0B, read d0.
   - T0 + 1.5 s: `r.lines(1, 0)` (RTS falls).
   - T0 + 1.8 s: send 0x0B, read d0.
   - T0 + 2.0 s: abort (rule 4) unless d0 = 00 and the human reports no TX.
4. `r.lines(0, 0)`, `r.close()`.

Expected: OpenPMR (M on the owner's unit with 409 = 1, `docs/reports/tx-selftest-9dec.md:21`; M on Aram's first unit, `fw-re-intake.md:30`; Src, `cat_driver.c:87-96,1366-1385`): with 409 on, TX at T0, d0 = 01 at T0 + 0.5 s, unkey at the fall, d0 = 00 at T0 + 1.8 s. With 409 off: nothing. PMR_171 makes no TX claim; it heard relay clicks when the lines toggled (`Dtr_Rts_Fix.md:43`, M).

| Outcome | Means |
|---|---|
| keys on the rise, holds, unkeys on the fall | 409 on; OpenPMR's hazard confirmed on a second unit. PMR_171's connect procedure (both lines high for the whole session, `UART_Reverse_Engineering_Report.md:309-311`) keeps this radio keyed while connected. A click at T0 is the RX/TX relay (`fw-re-intake.md:16`, M) |
| nothing keys, d0 stays 00 | RTS PTT is off on this unit. Without SWD it can't be turned on, so A3, A4 and C6 are skipped. The hazard stands for units with it on (`tx-selftest-9dec.md:21`) |
| keys, and doesn't unkey at the fall | abort; stop (rule 13) |
| keys in step 2, on DTR alone | abort; stop (rule 13) |

### B. 0x07 polarity [KEYS TX]

Preconditions: A1a got replies. Power-cycle. TX-EN on. No line request at all (pyusb), so RTS can't key whatever 409 is. Aram at the radio.

1. `r = Radio()`. Send 0x0B: d0 = 00.
2. Ask: "Key-up B.2: 0x07 01. OpenPMR says it unkeys, so nothing happens; the manual says it keys. If it keys, 0x07 00 goes out at once; abort at 2.0 s. Load on, <frequency>, lowest power. OK?" On a yes, [KEYS TX]:
   - T0: send `A5 A5 A5 A5 04 07 01 99 EA`. Log the reply.
   - T0 + 0.5 s: send 0x0B, read d0. The human reports the TX indication.
   - If TX shows or d0 = 01: send `A5 A5 A5 A5 04 07 00 89 CB` at once and read d0. If TX still shows at T0 + 2.0 s, the human powers off. Result: 0x07 01 keys. Set `UNKEY` to the 0x07 00 frame and skip step 3.
3. Only if step 2 didn't key. Ask: "Key-up B.3: 0x07 00. OpenPMR says it keys; 0x07 01 at 1.5 s; abort at 2.0 s. Load on, <frequency>, lowest power. OK?" On a yes, [KEYS TX]:
   - T0: send `A5 A5 A5 A5 04 07 00 89 CB`. Log the reply.
   - T0 + 0.5 s: send 0x0B, read d0.
   - T0 + 1.5 s: send `A5 A5 A5 A5 04 07 01 99 EA`.
   - T0 + 1.8 s: send 0x0B: d0 = 00.
   - T0 + 2.0 s: abort unless d0 = 00 and no TX.
4. Wait 5 s. Send 0x0B: d0 = 00 and no TX (the key latches until released, `fw-re-intake.md:30`, M, so after the release it should stay off).
5. `r.close()`.

Expected: OpenPMR (S, `cat-trace.md:29`, V3.7.6): step 2 no TX, reply `A5 A5 A5 A5 04 07 01 99 EA`; step 3 TX, d0 = 01, reply `A5 A5 A5 A5 04 07 00 89 CB`. PMR_171 (Man, `Pmr171_Protocol.md:98`, "0=Release, 1=Press"): step 2 keys. PMR_171's fuzz sent 0x07 00 then 0x07 01 and saw both echoed, with no TX record (`tests/fuzz_results/fuzz_results_20260121_235310.md:26-50`).

| Outcome | Means |
|---|---|
| 0x07 00 keys, 0x07 01 unkeys | OpenPMR right; now M with this firmware version. `Pmr171_Protocol.md:98` changes, with the version beside it |
| 0x07 01 keys | the manual right for this version: `cat-trace.md:29`, `docs/stock-firmware.md:211`, `cat_proto.h:48`, `cat_dispatch.c:188,217-224` and `protocol.py:61,277` change, and every OpenPMR tool that sends `ptt(False)` to such a stock radio keys it |
| neither keys | check TX-EN on and the frequency inside HAM_AERA's bands (`docs/stock-firmware.md:127`); try once more after a power-cycle, then stop |

0x00 is never sent: it keys like 0x07 00 by OpenPMR's reading (`cat-trace.md:22`, S), whatever B shows.

### A3. Edge or level, after B [KEYS TX]

Preconditions: A2 keyed on the rise. B done; `UNKEY` is the frame B showed to unkey. Power-cycle. TX-EN on. Aram at the radio.

1. `r = Radio()`. `r.lines(1, 0)`. Wait 1 s. Send 0x0B: d0 = 00.
2. Ask: "Key-up A3.2: RTS rise keys; CAT unkey at 0.5 s with RTS held high; RTS falls at 1.5 s; abort at 2.0 s. Load on, <frequency>, lowest power. OK?" On a yes, [KEYS TX]:
   - T0: `r.lines(1, 1)`.
   - T0 + 0.3 s: send 0x0B: d0 = 01.
   - T0 + 0.5 s: send the `UNKEY` frame. RTS stays high.
   - T0 + 0.8 s and T0 + 1.2 s: send 0x0B, read d0. The human reports whether TX went off and stayed off.
   - T0 + 1.5 s: `r.lines(1, 0)`.
   - T0 + 1.8 s: send 0x0B: d0 = 00.
   - T0 + 2.0 s: abort unless d0 = 00 and no TX.
3. `r.lines(0, 0)`, `r.close()`.

Expected: Aram's measurement (M, `fw-re-intake.md:30`; `docs/stock-firmware.md:98`, "an RTS left high means the next open doesn't key") and UHSDR's change test (Src, `cat_driver.c:87-96,1366-1385`): the edge reading gives TX off after the CAT unkey, staying off while RTS is high. The level reading gives TX back on (or never off) while RTS is high, and off at the fall.

An SWD variant of A3 (turn 409 on by SWD with RTS held high) needs a probe. Also, under UHSDR's code the change test watches "409 on and RTS high" as one value (`cat_driver.c:78-96`), so turning 409 on with RTS high keys at once in both readings; it can't tell the edge from the level. Run it only with a probe, and read a key-up there as "the stock watches 409 and RTS together" (I).

| Outcome | Means |
|---|---|
| off after the CAT unkey, stays off | the edge reading holds on a second unit: `docs/stock-firmware.md:98` confirmed. The open-time rise is the hazard; a held RTS doesn't re-key |
| back on while RTS is high | the level reading: `docs/stock-firmware.md:98` and `fw-re-intake.md:30` change; any host holding RTS high keys the stock until it lowers RTS |

### A4. DTR as a CW key [KEYS TX]

Preconditions: A2 keyed. Power-cycle. TX-EN on. By hand: CW mode at the session frequency. Nobody touches the `.` key: its long press sends a 5 W CW carrier (`docs/stock-firmware.md:29`). Aram at the radio.

1. `r = Radio()`. `r.lines(0, 0)`. Send 0x0B: d0 = 00, d1 = 02 or 03 (CWR or CWL, `cat_proto.h:86-87`).
2. Ask: "Key-up A4.2: RTS rise keys CAT PTT in CW; DTR high from 0.5 s to 1.0 s may key a carrier; RTS falls at 1.5 s; abort at 2.0 s. Load on, <frequency>, lowest power. OK?" On a yes, [KEYS TX]:
   - T0: `r.lines(0, 1)` (RTS only).
   - T0 + 0.3 s: send 0x0B, read d0.
   - T0 + 0.5 s: `r.lines(1, 1)` (DTR up). The human watches the power meter and the TX indication.
   - T0 + 1.0 s: `r.lines(0, 1)` (DTR down).
   - T0 + 1.5 s: `r.lines(0, 0)`.
   - T0 + 1.8 s: send 0x0B: d0 = 00.
   - T0 + 2.0 s: abort unless d0 = 00 and no TX.
3. `r.close()`. Mode back to NFM by hand.

Expected: UHSDR keys CW on DTR while CAT PTT is active (Src, `uhsdr/mchf-eclipse/drivers/audio/cw/cw_gen.c:699`; `docs/reports/oproto-usb.md:19`). Not known for the stock.

| Outcome | Means |
|---|---|
| output only while DTR is high | the stock kept UHSDR's DTR CW key: a host holding DTR high in CW while RTS keys sends a carrier (PMR_171's both-high procedure in CW with 409 on). Add it to `docs/stock-firmware.md:201` |
| no output, TX indication on from T0 | no DTR key, or no CW output with this TX audio source (rule 8; I); log the power meter and byte 29 |
| no TX at T0 with DTR low | RTS keys only with DTR high on this unit: note it beside A2 |

### C. The 0x2D/0x2E polling crash

What counts as a crash: log each sign apart, since PMR_171 recorded only "requires power cycle to recover" (`CRITICAL_Command_Crash_Analysis.md:263`): the screen frozen (clock and S-meter stop), keys or dial dead, no reply to 0x0B, the USB device gone from `lsusb -d 5680:5740`, or a reboot (the boot screen shows).

The watch, after each burst: 60 s with the port open (the human watches the screen, presses AF short once, turns the dial one step and back; never PTT, `.` or TUNE); then `r.close()` and 60 s more; then `r = Radio()`, one 0x0B, and `lsusb -d 5680:5740`.

PMR_171's run sent each command five times with the payloads of its `investigate` command: none, 00, 00 00, 01 00, 00 01 (`Command_0x2E_Test_Results.md:17-21`, M for 0x2E; `Command_Investigation_Guide.md:30-35`; I that 0x2D got the same five), waiting 200 ms between requests (`CRITICAL_Command_Crash_Analysis.md:246-248`). C uses that pattern: each request goes 200 ms after the last reply. C breaks the rate rule on purpose, which is why it runs last.

C1. Power-cycle. TX-EN off. `r = Radio()` (no line request). Send 0x0B: d0 = 00.

C2. 0x2E, five times, then the watch:
- `A5 A5 A5 A5 03 2E 8D F0`
- `A5 A5 A5 A5 04 2E 00 35 B5`
- `A5 A5 A5 A5 05 2E 00 00 A5 42`
- `A5 A5 A5 A5 05 2E 01 00 96 73`
- `A5 A5 A5 A5 05 2E 00 01 B5 63`

Each reply should be the same 38 bytes (payload ignored, `Command_0x2E_Test_Results.md:23`, M).

C3. Power-cycle, C1, then 0x2D five times, then the watch. After the five, one 0x0B: compare d0 with bit 7 of each 0x2D byte 1.
- `A5 A5 A5 A5 03 2D BD 93`
- `A5 A5 A5 A5 04 2D 00 60 E6`
- `A5 A5 A5 A5 05 2D 00 00 FC 12`
- `A5 A5 A5 A5 05 2D 01 00 CF 23`
- `A5 A5 A5 A5 05 2D 00 01 EC 33`

C4. Power-cycle, C1, then `A5 A5 A5 A5 03 0B F9 37` five times, then the watch (PMR_171 flagged 0x0B as untested, `CRITICAL_Command_Crash_Analysis.md:198`).

C5. Only if C2-C4 showed no crash. Power-cycle. TX-EN off. `r = Radio()`; `r.lines(1, 1)` (PMR_171's open state, `Dtr_Rts_Fix.md:86-88`); wait 500 ms (`Dtr_Rts_Fix.md:93`); C2's five frames; then `r.lines(0, 0)` (PMR_171's disconnect, `UART_Reverse_Engineering_Report.md:365-367`); then the watch. With 409 on, the RTS rise tries to key and TX-EN refuses it (NO TX may show, I). Receive only.

C6 [KEYS TX]. Only if A2 keyed and C2-C5 showed no crash. Power-cycle. TX-EN on. Aram at the radio. `r = Radio()`; `r.lines(1, 0)`; wait 1 s. Ask: "Key-up C6: RTS rise keys; five 0x2E at 200 ms; RTS falls by 1.8 s; abort at 2.0 s. Load on, <frequency>, lowest power. OK?" On a yes:
- T0: `r.lines(1, 1)`.
- Then C2's five frames, each 200 ms after the last reply. The script sends no 0x2E after T0 + 1.6 s, even if fewer than five went out; log how many did.
- By T0 + 1.8 s: `r.lines(0, 0)`. Send 0x0B: d0 = 00.
- T0 + 2.0 s: abort unless d0 = 00 and no TX.
- Then the watch.

| Outcome | Means |
|---|---|
| a crash in C2 or C3 after a clean boot with the lines low | a real polling bug: every stock-facing OpenPMR tool needs a rate limit (start at PMR_171's 5 s, `CRITICAL_Command_Crash_Analysis.md:186`) |
| a crash only in C4 | 0x0B polling is the hazard; same rate limit for 0x0B |
| no crash in C2-C4, a crash in C5 | tied to the lines (the rise at open or the drop at disconnect), not the polling |
| a crash only in C6 | tied to keyed operation |
| no crash anywhere | points at something else in PMR_171's session, such as the fuzzing of 0x45, 0x49, 0x50, 0x51 and 0x55-0x58 at 00:13 that night (`tests/fuzz_results/fuzz_results_20260122_001320.md:13-37`) (I) |
| C3: bit 7 = 0 with d0 = 0 | bit 7 tracks TX, so PMR_171's `81 40` (`CRITICAL_Command_Crash_Analysis.md:39`) means that radio was keyed, most likely by RTS (I) |
| C3: bit 7 = 1 with d0 = 0 | bit 7 isn't a TX flag on this firmware; `cat-trace.md:38` and `Command_Cross_Reference_Analysis.md:35-37` change |

### End of the session

1. TX-EN back as found. Every 2.3 setting back as found, checked on the screen.
2. Send 0x0B, wait 5 s, send 0x2E. Compare with the baselines from R2 and R6 step 1. Bytes that move on their own (0x0B d17-d20 voltage and time, d22-d23 the meters) may differ; any other difference is restored now, by CAT or by hand.
3. `r.close()`. Start ModemManager again and set the sound card profile back.
4. Power off by hand (it saves the settings). The load comes off only after the radio is off.

## 5. Interpretation: what each result changes

### Conflict 2, the lines (A1, A5, A2, A3, A4, R8)

- A1a and A5 reply with the lines low: PMR_171's `Dtr_Rts_Fix.md:5,57,114`, `UART_Reverse_Engineering_Report.md:161-163,309-311,374,1025-1035` and `README.md:84-85` change to "the lines don't gate replies on USB; open with both low". OpenPMR's assumption at `docs/reports/test-record.md:69` (C11) holds for the stock.
- A2 keys on the RTS rise: OpenPMR's hazard holds on a second unit. Changes:
  - `pmr171/pmr171/transport.py:5-8` says the transport "never touches DTR/RTS", but `transport.py:48` opens with `serial.Serial(port, baud, ...)`, which raises both (pyserial's default), and changes them only on opt-in (:49-53). Fix: construct unopened, preset both low, then open (clean on Windows, I; on Linux the open pulse A1b measured remains, so say so). Add a stock-radio warning. Reword :8's auto-baud line: the USB baud is ignored (`usb-trace.md:13`) and UART7 is fixed at 9600 (`uart-trace.md:19`; R8).
  - `web/link.js:264-272` and `app/src/serial.rs:1-2,118-124` open first (the OS raises both), then lower RTS. If A1b showed NO TX or a click at the open, that rise acts on a stock radio with 409 on, and `web/README.md:90` ("opening the port can't key the radio") holds for OpenPMR firmware only (`firmware/rtsrule/rtsrule.h:2-9`): scope it and warn for stock radios. This matters for the stock backup job (`STATUS.md:107`). If A1b showed nothing, the short pulse is likely missed by the stock's polled line test (I): note the measured pulse length beside it.
  - `docs/stock-firmware.md:98` gets "measured on a second unit" and the version; `STATUS.md:55`'s no-key check gets its answer for this unit (the owner updates `STATUS.md`; section 6).
- A2 doesn't key: record "RTS PTT off on this unit, as found". No change to the warnings: `tx-selftest-9dec.md:21` stands for units with it on.
- A3 edge: `docs/stock-firmware.md:98` confirmed. A3 level: `docs/stock-firmware.md:98` and `docs/reports/fw-re-intake.md:30` change.
- A4 carrier on DTR: a new line in `docs/stock-firmware.md:201` (the USB-C device): "DTR keys CW while CAT PTT is active, as UHSDR"; PMR_171 gets a warning beside its connect procedure.
- R8 reply at 9600: `docs/stock-firmware.md:220` and `docs/hardware-reference.md:622` lose "most likely" and "connector medium".

### Conflict 1, 0x07 (B)

- 0x07 00 keys: OpenPMR's `cat-trace.md:29` becomes M for this version; `cat_proto.h:48`, `cat_dispatch.c:188,217-224` and `protocol.py:61,275-277` stay. PMR_171's `Pmr171_Protocol.md:98` changes to "0 = key (press), 1 = unkey (release); measured <date>, <version>"; `Command_Cross_Reference_Analysis.md:157-165` and `Command_Investigation_Quick_Reference.md:33` get "0x00 keys TX (S, not tested)".
- 0x07 01 keys: the OpenPMR lines above change, and so does the client codec `protocol.py:275-277` (whose comment cites Hamlib's `pmr171_set_ptt`); check which stock versions do which before changing OpenPMR's own firmware, which copies the stock for Hamlib.

### Conflict 3, the crash (C)

- Any crash: a new line in `docs/stock-firmware.md` §4 (by :200) with the trigger, the firmware version and the rate that is safe; a rate note on `pmr171/pmr171/protocol.py:280-285` (`status_poll`, `param_poll`); the rule carried into the stock-facing jobs (`STATUS.md:105` Hamlib, `STATUS.md:107` the backup job). PMR_171's `CRITICAL_Command_Crash_Analysis.md:186-199` and :277 ("consistent and reproducible") get the cause found.
- No crash anywhere: OpenPMR records "0x2D, 0x2E and 0x0B at 5 requests in about 1-2 s did not crash a clean stock (version)"; PMR_171's crash doc is marked confounded.

### Conflict 4, the 0x2E layout (R6)

- bw-cat-trace's order: `firmware/cat/cat_status.c:92-124` and `cat_status.h:63-72` change at bytes 11 (NR strength), 13 (peak/50, not x10), 17-20 (untraced, not CTCSS and lead-in) and 21 (key mode coded 1, 2, 0), and 10 if A/B shows; that encoder is what OpenPMR's firmware sends to stock-compatible clients. PMR_171's `Command_0x2E_Test_Results.md:58,69,76` and `Command_Cross_Reference_Analysis.md:76-107` change.
- The manual's order: `docs/reports/bw-cat-trace.md:32,41` and `docs/stock-firmware.md:203` change; `cat_status.c` stays.

### The smaller ones

- R2 (D1): 24 data bytes: fix the comment at `firmware/cat/cat_status.h:19`. About 80: a new trace of 0x0B.
- R3: no reply to a bad CRC: `cat-trace.md:13` becomes M.
- R4 (D2): see its table; `cat_dispatch.c:239-242` or `Pmr171_Protocol.md:103-106`.
- R5 (D3): see its table; `cat_proto.h:28-31` or `docs/stock-firmware.md:204` with `spectrum-trace.md:21`. PMR_171's `Pmr171_Protocol.md:81-87` gets the USB form beside the Bluetooth one.
- R6 echo: 38 and 32 bytes: `cat-trace.md:17` becomes M, and PMR_171's `UART_Reverse_Engineering_Report.md:1048-1052` and `Dtr_Rts_Fix.md:158-175` get the cause. Either way, a stock-facing client parses by sync and CRC, never by fixed offsets.
- R1 (D4): `27 00`: PMR_171's `UART_Reverse_Engineering_Report.md:313-317` changes.
- R7 (D5): see its table.

## 6. What to report back, and where

Following CONTRIBUTING.md and `docs/maintainers/aramder.md`:

1. Results: a report, `docs/reports/stock-protocol-bench.md`, on its own branch cut from current `origin/master` (for example `docs-stock-protocol-bench-results`; hyphens, never `/`). It holds section 3's tables filled in, the firmware version, the date, and every step run or skipped with the reason. Raw logs and usbmon files stay local: they hold the serial number and channel 0's content. The report quotes only the bytes it needs. No unit calibration, ids or serial numbers (CONTRIBUTING.md § Ground rules; `docs/reports/test-record.md:11`).
2. Corrections from section 5: docs in commits of their own, code in others (CONTRIBUTING.md § Commits). At dcc9fd1b none of the files named in section 5 is on a CODEOWNERS path, but the 0x07 and line changes touch PTT: ask @picocryptfan to review them before merging.
3. The pull request body says what was tried on a radio, in CONTRIBUTING.md's form: receive only for R, A1, A5 and C1-C5; for the [KEYS TX] steps, "TX: Aram's second PMR-171 (stock <version>), <band>, NFM (CW for A4), lowest power step, into a dummy load; the radio's own TX indication and power meter (no outside wattmeter)", and the key-ups' count and length.
4. Hand-off notes go in the pull request and its issue (`docs/maintainers/aramder.md` § How I work). `STATUS.md` is the owner's file (`CLAUDE.md`, "Status file"); Aram's agents don't edit it, and the owner folds the result in.
5. PMR_171's corrections go in Aram's PMR_171 repository, not here.
