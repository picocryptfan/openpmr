"""run.py screen: read the ST7789V panel back over SWD (docs/reports/screen-read.md).

The core is halted and SPI2's registers are left as they are: SCK (PI1), MOSI (PI3) and
data/command (PI8) become GPIO outputs clocked by register writes, the panel select (PD7) goes
through its BSRR, and the reply is sampled from GPIOI's IDR. One read gives both candidate data
lines: PI2 (SPI2's MISO, the panel's SDO if it is wired) and PI3 (the panel's SDA, made an input
for the reply, in case the panel's serial interface returns data on SDA). Every saved register
goes back, is read back and compared, and the core resumes, whatever happened in between.

Guards: no transfer in flight, keyed on what marks one (the fork's Pmr171Dma_Busy and
UiLcdHy28_SpiFinishTransfer): the panel DMA stream (DMA1 stream 4) not enabled, and SPI2 either
off (CR1 SPE clear) or idle (CSTART clear, SR TXC set); the other SPI2 devices deselected; PD7
and PI8 GPIO outputs and PI1, PI3 in their alternate mode, as the firmware sets them. PD7 is not
a guard: the fork takes it low for a whole draw and lets it go only at the draw's end
(UiLcdHy28_LcdSpiFinishTransfer), DMA runs and waits between, so a halt mostly finds it low
(radio-check-16). Found low, it is held low as the firmware left it and never written: the
ST7789V takes a new command (D/C low) with its select held low. Found high, each frame takes it
low and lets it go. A
failed guard resumes the core, waits and halts again, GUARD_TRIES times, then refuses with
nothing written. Every write goes through check_ops: GPIOI BSRR for PI1, PI3, PI8, GPIOD BSRR
for PD7, GPIOI MODER for those three pins only; nothing else is ever written.

TX: a halted radio can't unkey, and its watchdog and protections stand still, so TX is read
before the read starts, before each band and first in each halt (TxCheck): the TX key lines from
their port registers, which no cache holds, then the last key-up's record. Any sign of a key-up
refuses, and a halt resumes at once. Every way out of a halt resumes the core (resume_core).
Not covered: a PTT press held during a halt keys the radio when the halt ends, up to 4 s late
(the longest halt measured was 3.97 s).

Bit-banged over SWD, so slow: RDDID is about 130 register accesses, a pixel about 75. The pixel
read is for small regions (MAX_PIXELS); a whole frame needs another path (the report's Next).
"""

import os
import random
import shlex
import socket
import struct
import subprocess
import sys
import time
import zlib

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import testguard  # noqa: E402
PASS_FDS = ()      # run.py sets the radio lock's descriptor here, so openocd holds it too

M32 = 0xFFFFFFFF
DHCSR, S_HALT = 0xE000EDF0, 1 << 17
GPIOA, GPIOB, GPIOD, GPIOG, GPIOI = 0x58020000, 0x58020400, 0x58020C00, 0x58021800, 0x58022000
MODER, IDR, ODR, BSRR = 0x00, 0x10, 0x14, 0x18
SPI2, SPI_CR1, SPI_SR, CSTART = 0x40003800, 0x00, 0x14, 1 << 9
SPE, TXC = 1 << 0, 1 << 12                      # CR1 SPE; SR TXC (RM0433 SPI registers)
DMA1, S4CR, S4NDTR, DMA_EN = 0x40020000, 0x70, 0x74, 1   # the panel stream 4 (Pmr171Dma_Init)
SCK, MISO, MOSI, DC, CS = 1, 2, 3, 8, 7          # PI1, PI2, PI3, PI8; PD7
OUR_PINS = (SCK, MOSI, DC)                        # the GPIOI pins this row drives
OTHER_SELECTS = ((GPIOB, 13, "PB13 (BK4819)"), (GPIOG, 3, "PG3 (flash)"),
                 (GPIOD, 6, "PD6"), (GPIOG, 7, "PG7 (touch)"))
SPI_CR2, SPI_CFG1, SPI_CFG2, SPI_IER, SPI_IFCR, SPI_RXDR = 0x04, 0x08, 0x0C, 0x10, 0x18, 0x30
SPI_TXDR = 0x20
DUMMY_DEFAULT = 8                                 # clocks before RAMRD's pixels (report, part 3)
BAND_ROWS = 8                                     # rows a halt for a frame read
RXP, EOT, OVR, SUSP = 1 << 0, 1 << 3, 1 << 6, 1 << 11   # SR (RM0433 SPI registers); IFCR SUSPC
SPI_CHUNK = 2048                                  # frames a Tcl loop
MASRX, SSI = 1 << 8, 1 << 12                      # CR1: suspend on a full receive FIFO; SSI
SR_FLAGS = 0xFF8                                  # EOT to SUSP: the IFCR-clearable flags
CFG2_COMM_HALF, CFG2_MASTER = 3 << 17, 1 << 22
CFG2_KEEP = 1 << 31 | 1 << 26                     # AFCNTR, SSM: kept as the firmware set them
FRAME_CFG1 = 31 | 7 << 28                         # 32-bit frames, one a packet, clock /256, no DMA, no CRC
SPI_WRITES = (SPI_CR1, SPI_CR2, SPI_CFG1, SPI_CFG2, SPI_IER, SPI_IFCR)
STATE_READS = ((GPIOI, MODER), (GPIOI, ODR), (GPIOD, MODER), (GPIOD, ODR), (GPIOB, ODR),
               (GPIOG, ODR), (SPI2, SPI_CR1), (SPI2, SPI_SR), (DMA1, S4CR),
               (DMA1, S4NDTR), (SPI2, SPI_CR2), (SPI2, SPI_CFG1), (SPI2, SPI_CFG2), (SPI2, SPI_IER))
READ_OK = set(b + o for b, o in STATE_READS) | {GPIOI + IDR, DHCSR, SPI2 + SPI_RXDR}
GUARD_TRIES, GUARD_WAIT_S = 5, 0.05
IDLE_TRIES, IDLE_WAIT_S = 400, 0.05              # a band: halts until the bus is idle, a random wait up to this
HOLD_SYM = "pmr171_scrhold"                      # firmware/scrhold: word 0 the request, word 1 the idle echo
HOLD_POLLS, HOLD_POLL_S = 50, 0.01                # the idle echo: read up to 50 times, 10 ms apart
HOLD_TOTAL_S = 90.0   # one read's hold at most: a band refreshes the firmware's 2 s, so the screen stays frozen
                      # for the whole read (30 bands of 8 rows took 30 halts of 2.3-2.5 s in screen-read.md);
                      # later bands are read with the halts alone, the hold ended
TX_SYM = "pmr171_txlast"   # the last key-up's record (firmware/meters, run.py's last key-up rows): word 11 bit 0 keyed now
TX_MAGICS = (0x54584C34, 0x54584C33, 0x54584C32, 0x54584C31)   # TXL4 (meters.h's), and older images' TXL3 to TXL1
TX_FLAGS_OFF, TX_KEYED = 44, 1
MODEL_SYM = "pmr171_rfpath_model"   # the model id the firmware picks its TX switch row by (one byte)
# The TX key lines by model id, any variant: firmware/txswitch/txswitch.c's rows[].key (test_screen.py compares
# them). Each goes high before the key-up's drive and low after the unkey's. A model with no row is refused.
TX_PINS = {6: ((GPIOB, 1, "PB1", "HF"), (GPIOA, 9, "PA9", "VHF/UHF"))}
RESUME_TRIES, RESUME_WAIT_S, RESUME_LINK_S = 5, 0.1, 5
TXTF, RXPLVL, RXWNE = 1 << 4, 3 << 13, 1 << 15   # SR (RM0433 SPI registers)
DXP, RXFIFO = 1 << 2, RXP | RXPLVL | RXWNE       # SR: TXP and RXP both; the receive FIFO not empty
DRAIN_CAP = 16   # RXDR reads that empty a stale receive FIFO; SR read after, so a FIFO still not empty refuses
RDDID, CASET, RASET, RAMRD = 0x04, 0x2A, 0x2B, 0x2E
ST7789V_ID = (0x85, 0x85, 0x52)                   # the fork's decoder (run.py lcdlog_lines)
ID_BITS = 32                                      # a dummy clock, 24 bits, 7 spare
PIXEL_BITS, DUMMY_MAX = 24, 8                     # the 18-bit read format: 3 bytes a pixel
MAX_PIXELS = 1024                                 # bit-banged; larger reads go through SPI2
WORDS_MAX = 0xFFFF                                # SPI2 CR2 TSIZE
WIDTH, HEIGHT = 320, 240
CHUNK = 1024                                      # register accesses per Tcl script


class Refused(Exception):
    pass


class RunError(Exception):
    pass


class ResumeFailed(RunError):
    """The core may still be halted: the message says so and how to resume it."""


def W(a, v):
    return ("w", a, v & M32)


def R(a):
    return ("r", a)


def set_(p):
    return 1 << p


def rst(p):
    return 1 << (p + 16)


def field(moder, pin, mode):
    return moder & ~(3 << 2 * pin) | mode << 2 * pin


def mode_of(moder, pin):
    return moder >> 2 * pin & 3


def read_state(bus):
    v = bus.exec([R(b + o) for b, o in STATE_READS])
    return dict(((b, o), x) for (b, o), x in zip(STATE_READS, v))


def guard(st):
    """None when the bus is free and the pins are the firmware's; else the reason."""
    if st[(DMA1, S4CR)] & DMA_EN:
        return "the panel DMA has a run in flight (DMA1 stream 4 enabled, NDTR %d)" % (
            st[(DMA1, S4NDTR)] & 0xFFFF)
    for port, pin, name in OTHER_SELECTS:
        if not st[(port, ODR)] >> pin & 1:
            return "another SPI2 device is selected (%s low)" % name
    if st[(SPI2, SPI_CR1)] & SPE and st[(SPI2, SPI_CR1)] & CSTART:
        return "SPI2 has a transfer in flight (CR1 CSTART set)"
    if st[(SPI2, SPI_CR1)] & SPE and not st[(SPI2, SPI_SR)] & TXC:
        return "SPI2 is still sending (SR TXC clear)"
    if st[(SPI2, SPI_CR1)] & SPE and not st[(SPI2, SPI_SR)] & EOT:
        return "SPI2 is on with EOT clear: a transfer starting or not ended"
    if mode_of(st[(GPIOD, MODER)], CS) != 1 or mode_of(st[(GPIOI, MODER)], DC) != 1:
        return "PD7 or PI8 is not a GPIO output: not the firmware's set-up"
    if mode_of(st[(GPIOI, MODER)], SCK) != 2 or mode_of(st[(GPIOI, MODER)], MOSI) != 2:
        return "PI1 or PI3 is not in its alternate mode: not the firmware's set-up"
    return None


def idle_guard(st):
    """None when SPI2's bus is idle for a frame band, else the reason: the panel DMA stream off,
    SPI2 off (SPE 0: Pmr171Dma_Finish or the HAL's close has run, so nothing waits on EOT; the
    fork's Pmr171Dma_Busy is asked only while a run is in flight), no flag set but EOT and TXTF
    (which the read sets again), the panel deselected (PD7 high: no command or pixel run of the
    firmware's half-way), then guard's checks. The receive FIFO's status bits (RXP, RXPLVL,
    RXWNE) are no refusal: with SPE 0 they aren't data (RM0433 50.11.6 and 50.4.10, as for the
    restore's SR check in differences), and our own reads leave them set (radio-342 runs 4 and
    5: SR 00018007 after every band); spi_read_ops drains them first (#342, fix-342-6). SPE 1
    stays one: CFG1 and CFG2 can only be written with SPE off, so the read and its restore need
    SPI2 off."""
    cr1, sr = st[(SPI2, SPI_CR1)], st[(SPI2, SPI_SR)]
    if st[(DMA1, S4CR)] & DMA_EN:
        return "the panel DMA stream is on"
    if cr1 & SPE:
        return "SPI2 is on (SPE 1)"
    if sr & SR_FLAGS & ~(EOT | TXTF):
        return "SPI2 has a flag set the read can't put back (SR %08x)" % sr
    if held(st):
        return "the panel is selected (PD7 low)"
    return guard(st)


def check_ops(st, ops, spi=False):
    """Refuse any write but our pins' BSRR bits and MODER fields (and with spi, SPI2's set-up
    registers, for a frame read), any read outside READ_OK."""
    moder = st[(GPIOI, MODER)]
    keep = M32
    for p in OUR_PINS:
        keep &= ~(3 << 2 * p)
    ours = 0
    for p in OUR_PINS:
        ours |= set_(p) | rst(p)
    cur = moder
    for op in ops:
        if op[0] == "r" and op[1] in READ_OK:
            continue
        if op[0] == "x" and spi and not op[2] & ~(MASRX | SPE | SSI | CSTART):
            continue
        if op[0] == "d" and spi and op[1] <= DRAIN_CAP and op[2] in (8, 16, 32):
            continue
        if op[0] == "w":
            a, v = op[1], op[2]
            if a == GPIOI + MODER and v & keep == moder & keep:
                cur = v
                continue
            if (spi and a == SPI2 + SPI_TXDR and mode_of(cur, SCK) == 1
                    and mode_of(cur, MOSI) == 1):
                continue                                  # SPI2 off its pins: nothing reaches the panel
            if a == GPIOI + BSRR and not v & ~ours:
                continue
            if a == GPIOD + BSRR and not v & ~(set_(CS) | rst(CS)):
                continue
            if a == GPIOI + MODER and v & keep == moder & keep:
                continue
            if spi and a - SPI2 in SPI_WRITES:
                continue
        raise Refused("internal: %r: screen writes only PI1, PI3, PI8, PD7 and SPI2's set-up" % (op,))


def byte_ops(b):
    ops = []
    for i in range(7, -1, -1):
        ops += [W(GPIOI + BSRR, (set_(MOSI) if b >> i & 1 else rst(MOSI)) | rst(SCK)),
                W(GPIOI + BSRR, set_(SCK))]
    return ops + [W(GPIOI + BSRR, rst(SCK))]


def held(st):
    """True when the firmware left the panel selected (PD7 low): the frames then never write PD7."""
    return not st[(GPIOD, ODR)] >> CS & 1


def frame_ops(moder, cmd, params=(), nread=0, hold=False):
    """One select-low frame: the command with D/C low, parameters and reply clocks with it high.
    hold: PD7 is already low and stays as the firmware left it, not written."""
    out = moder
    for p in OUR_PINS:
        out = field(out, p, 1)
    ops = [W(GPIOI + BSRR, rst(SCK) | rst(MOSI) | rst(DC)), W(GPIOI + MODER, out)]
    if not hold:
        ops.append(W(GPIOD + BSRR, rst(CS)))
    ops += byte_ops(cmd)
    if params or nread:
        ops.append(W(GPIOI + BSRR, set_(DC)))
    for b in params:
        ops += byte_ops(b)
    if nread:
        ops.append(W(GPIOI + MODER, field(out, MOSI, 0)))     # PI3 an input for the reply
        for _ in range(nread):
            ops += [W(GPIOI + BSRR, set_(SCK)), R(GPIOI + IDR), W(GPIOI + BSRR, rst(SCK))]
    return ops if hold else ops + [W(GPIOD + BSRR, set_(CS))]


def restore_ops(st):
    """The saved levels of PI1, PI3, PI8 and PD7, then GPIOI MODER, then the read-back."""
    odr, bs = st[(GPIOI, ODR)], 0
    for p in OUR_PINS:
        bs |= set_(p) if odr >> p & 1 else rst(p)
    cs = set_(CS) if st[(GPIOD, ODR)] >> CS & 1 else rst(CS)
    return [W(GPIOI + BSRR, bs), W(GPIOD + BSRR, cs), W(GPIOI + MODER, st[(GPIOI, MODER)]),
            R(GPIOI + MODER), R(GPIOI + ODR), R(GPIOD + ODR), R(GPIOD + MODER)]


def restored(st, back):
    mask = 0
    for p in OUR_PINS:
        mask |= 1 << p
    return (back[0] == st[(GPIOI, MODER)] and back[1] & mask == st[(GPIOI, ODR)] & mask
            and back[2] >> CS & 1 == st[(GPIOD, ODR)] >> CS & 1 and back[3] == st[(GPIOD, MODER)])


def rx_width(cfg1):
    """The RXDR access for CFG1's frame size (DSIZE + 1 bits): 8, 16 or 32."""
    n = (cfg1 & 31) + 1
    return 8 if n <= 8 else 16 if n <= 16 else 32


def drain_mask(width):
    """SR's receive-FIFO bits for a frame size: RXPLVL counts frames of 16 bits or less only."""
    return RXP | RXWNE | (RXPLVL if width < 32 else 0)


def spi_read_ops(st, cmd, nwords, hold=False):
    """The command bit-banged, then SPI2 a half-duplex receiver on PI3 (its own line) for nwords
    32-bit frames: MASRX stops the clock while the receive FIFO is full, so the SWD reads set the
    pace. Then SR, to show every frame was read once; then SPE off and our pins GPIO again."""
    out = st[(GPIOI, MODER)]
    for p in OUR_PINS:
        out = field(out, p, 1)
    ops = [W(GPIOI + BSRR, rst(SCK) | rst(MOSI) | rst(DC)), W(GPIOI + MODER, out)]
    if st[(SPI2, SPI_SR)] & RXFIFO:
        # a held band (idle_guard): the stale words out first, in the saved frame size, SPI2 on
        # with no CSTART (no clock) and off its pins, so none is read as a frame
        ops += [W(SPI2 + SPI_CR1, st[(SPI2, SPI_CR1)] & SSI | SPE),
                ("d", DRAIN_CAP, rx_width(st[(SPI2, SPI_CFG1)])), W(SPI2 + SPI_CR1, st[(SPI2, SPI_CR1)] & SSI)]
    if not hold:
        ops.append(W(GPIOD + BSRR, rst(CS)))
    ops += byte_ops(cmd) + [W(GPIOI + BSRR, set_(DC))]
    cr1 = st[(SPI2, SPI_CR1)] & SSI | MASRX | SPE          # HDDIR 0: receive
    cfg2 = st[(SPI2, SPI_CFG2)] & CFG2_KEEP | CFG2_COMM_HALF | CFG2_MASTER   # mode 0, MSB first
    ops += [W(SPI2 + SPI_CR1, st[(SPI2, SPI_CR1)] & SSI), W(SPI2 + SPI_IER, 0),
            W(SPI2 + SPI_CFG1, FRAME_CFG1), W(SPI2 + SPI_CFG2, cfg2), W(SPI2 + SPI_CR2, nwords),
            W(SPI2 + SPI_IFCR, SR_FLAGS), W(SPI2 + SPI_CR1, cr1),
            W(GPIOI + MODER, field(field(out, SCK, 2), MOSI, 2)), W(SPI2 + SPI_CR1, cr1 | CSTART)]
    # MASRX suspends the transfer on a full FIFO and it stays suspended (radio, 15 Dec 2026, 01:57
    # UTC: SR SUSP with 5 frames done): ("x", n, CR1) is a loop that reads SR, takes a frame on RXP,
    # and on SUSP clears it and sets CSTART again (OcdTcl: in Tcl inside openocd)
    ops += [("x", nwords, cr1 | CSTART), R(SPI2 + SPI_SR)]
    ops.append(("d", DRAIN_CAP, 32))   # after SR (whole or not): a word left over isn't left in the FIFO (radio-342-2)
    ops += [W(SPI2 + SPI_CR1, st[(SPI2, SPI_CR1)] & SSI), W(GPIOI + MODER, out)]
    return ops if hold else ops + [W(GPIOD + BSRR, set_(CS))]


def spi_restore_ops(st):
    """SPI2 as saved, writing back only what the read changed. The guard took SPI2 off (SPE 0), so
    there is no run to put back: our pins GPIO first (SPI2 off the wires), CR1 as saved (SPE 0),
    the set-up registers the read wrote, then IFCR clears the flags the read set that were clear
    when saved. Then the read-back: CR1, CR2, CFG1, CFG2, IER, SR."""
    g = lambda o: st[(SPI2, o)]
    out = st[(GPIOI, MODER)]
    for p in OUR_PINS:
        out = field(out, p, 1)
    ops = [W(GPIOI + MODER, out), W(SPI2 + SPI_CR1, g(SPI_CR1) & ~CSTART),
           W(SPI2 + SPI_CFG1, g(SPI_CFG1)), W(SPI2 + SPI_CFG2, g(SPI_CFG2)),
           W(SPI2 + SPI_CR2, g(SPI_CR2)), W(SPI2 + SPI_IER, g(SPI_IER)),
           W(SPI2 + SPI_IFCR, ~g(SPI_SR) & SR_FLAGS)]
    return ops + [R(SPI2 + o) for o in SPI_BACK]


SPI_BACK = (SPI_CR1, SPI_CR2, SPI_CFG1, SPI_CFG2, SPI_IER, SPI_SR)
SPI_NAMES = {SPI_CR1: "CR1", SPI_CR2: "CR2", SPI_CFG1: "CFG1", SPI_CFG2: "CFG2", SPI_IER: "IER",
             SPI_SR: "SR"}


def differences(st, back_spi, back_pins):
    """Every register read back other than as saved: 'name saved X written Y read back Z'.
    CSTART reads 0 once a run ends, so CR1 is written and expected without it."""
    d = []
    for o, v in zip(SPI_BACK, back_spi):
        want = st[(SPI2, o)] & ~CSTART if o == SPI_CR1 else st[(SPI2, o)]
        # SR: only the flags IFCR clears (EOT to SUSP) are the restore's to put back. RXP, TXP, DXP,
        # TXC, RXPLVL, RXWNE and CTSIZE are read-only and set by hardware; RM0433 (50.11.6, RXP and
        # TXP) has them track the FIFOs "if SPI is enabled", and SPE 0 keeps both FIFOs flushed
        # (50.4.10, CR1 SPE). Saved and read back with SPE 0, they aren't FIFO data, and no write
        # sets them (radio-342-4: saved 00010002 or 00018007, read back 00018007, every band).
        m = SR_FLAGS if o == SPI_SR else M32
        if v & m != want & m:
            d.append("SPI2 %s saved %08x written %s read back %08x" % (
                SPI_NAMES[o], st[(SPI2, o)], "%08x" % want if o != SPI_SR else "(IFCR)", v))
    mask = 0
    for p in OUR_PINS:
        mask |= 1 << p
    for name, saved, got, m in (("GPIOI MODER", st[(GPIOI, MODER)], back_pins[0], M32),
                                ("GPIOI ODR (PI1, PI3, PI8)", st[(GPIOI, ODR)], back_pins[1], mask),
                                ("GPIOD ODR (PD7)", st[(GPIOD, ODR)], back_pins[2], 1 << CS),
                                ("GPIOD MODER", st[(GPIOD, MODER)], back_pins[3], M32)):
        if saved & m != got & m:
            d.append("%s saved %08x written %08x read back %08x" % (name, saved & m, saved & m, got & m))
    return d


def spi_restored(st, back):
    """SPI2 read back as saved, SR too: Pmr171Dma_Busy (ui_lcd_hy28.c) reads EOT clear as a run
    in flight."""
    return not differences(st, back, [st[(GPIOI, MODER)], st[(GPIOI, ODR)], st[(GPIOD, ODR)],
                                      st[(GPIOD, MODER)]])


def nwords(w, h):
    return (DUMMY_MAX + PIXEL_BITS * w * h + 31) // 32


def kind_of(region):
    return "pixels" if region[2] * region[3] <= MAX_PIXELS else "frame"


def frame_ops_for(st, kind, cmd, params, nread):
    if kind == "frame" and cmd == RAMRD:
        return spi_read_ops(st, cmd, nread, held(st))
    return frame_ops(st[(GPIOI, MODER)], cmd, params, nread, held(st))


def op_count(kind, region=None):
    st0 = dict((k, 0) for k in STATE_READS)
    return sum(2 * o[1] if o[0] == "x" else 1 for c, p, k in plan(kind, region)
               for o in frame_ops_for(st0, kind, c, p, k))


def window(x0, x1, y0, y1):
    return [(CASET, (x0 >> 8, x0 & 0xFF, x1 >> 8, x1 & 0xFF)),
            (RASET, (y0 >> 8, y0 & 0xFF, y1 >> 8, y1 & 0xFF))]


def plan(kind, region=None):
    """The frames: (command, parameters, reply clocks)."""
    if kind == "probe":
        return [(RDDID, (), ID_BITS)]
    x, y, w, h = region
    fr = [(c, p, 0) for c, p in window(x, x + w - 1, y, y + h - 1)]
    fr.append((RAMRD, (), nwords(w, h) if kind == "frame" else DUMMY_MAX + PIXEL_BITS * w * h))
    # the whole screen back: the fork sets its window before every draw (ui_lcd_hy28.c,
    # UiLcdHy28_SetActiveWindow then SetCursorA), so this is a tidy end, not a dependency
    return fr + [(c, p, 0) for c, p in window(0, WIDTH - 1, 0, HEIGHT - 1)]


def parse_region(s):
    try:
        x, y, w, h = (int(v, 0) for v in s.split(","))
    except ValueError:
        raise Refused("--region wants x,y,w,h")
    if w < 1 or h < 1 or x < 0 or y < 0 or x + w > WIDTH or y + h > HEIGHT:
        raise Refused("--region %s is not inside the %dx%d screen" % (s, WIDTH, HEIGHT))
    return x, y, w, h


def band_regions(region, rows=BAND_ROWS):
    x, y, w, h = region
    return [(x, y + k, w, min(rows, h - k)) for k in range(0, h, rows)]


def hold_on(bus, addr, seq, wait=time.sleep, polls=HOLD_POLLS):
    """The firmware's screen hold (firmware/scrhold), with the core running: write request seq
    (nonzero, a new one each band: a refresh restarts the firmware's 2 s), then read the idle
    word until it echoes seq, at most polls reads HOLD_POLL_S apart. True once held."""
    bus.exec([W(addr, seq)])
    for n in range(polls):
        if bus.exec([R(addr + 4)])[0] == seq & M32:
            return True
        if n + 1 < polls:
            wait(HOLD_POLL_S)
    return False


def model_pins(bus, addr):
    """The TX key lines (TX_PINS) of the radio's model id, read from addr (MODEL_SYM's address)
    with the core running. A model with no row is refused: a key-up couldn't be seen."""
    model = bus.exec([R(addr & ~3)])[0] >> 8 * (addr & 3) & 0xFF
    if model not in TX_PINS:
        raise Refused("model id %d (%s) has no TX key lines in screen.py's TX_PINS: a key-up couldn't be seen, "
                      "nothing halted or written" % (model, MODEL_SYM))
    return TX_PINS[model]


class TxCheck:
    """Whether the radio is keyed, read halted or not: the TX key lines' output bits (pins, a row of
    TX_PINS), then the last key-up's record at addr (TX_SYM). The record alone can lag: the main
    loop sets it after the drive is on, in cached RAM (review-342-3)."""

    def __init__(self, addr, pins):
        self.addr, self.pins = addr, pins
        self.off = {"start": 0, "bands": 0, "halts": 0}        # the reads that found TX off, by place
        self.reads = 0

    def why(self, bus, place, when):
        """None with TX off (counted under place), else the refusal's reason, found when."""
        self.reads += 1
        v = bus.exec([R(port + ODR) for port, _, _, _ in self.pins] + [R(self.addr), R(self.addr + TX_FLAGS_OFF)])
        high = ["%s high, %s" % (name, band) for (_, pin, name, band), x in zip(self.pins, v) if x >> pin & 1]
        magic, flags = v[-2:]
        if high:
            return "keyed %s (%s)" % (when, "; ".join(high))
        if magic not in TX_MAGICS:
            return "the TX state can't be read %s (%s's magic isn't the record's)" % (when, TX_SYM)
        if flags & TX_KEYED:
            return "keyed %s (%s)" % (when, TX_SYM)
        self.off[place] += 1
        return None

    def line(self):
        return "TX read %d times, off %d times (%d at the start, %d between bands, %d in halts): %s low, %s not keyed" % (
            self.reads, sum(self.off.values()), self.off["start"], self.off["bands"], self.off["halts"],
            " and ".join(p[2] for p in self.pins), TX_SYM)

    def field(self):
        return "tx_reads=%d tx_off=%d start=%d bands=%d halts=%d" % (
            self.reads, sum(self.off.values()), self.off["start"], self.off["bands"], self.off["halts"])


def resume_core(bus, wait=time.sleep):
    """The core resumed, whatever ended the halt: up to RESUME_TRIES tries. A stop signal in one is
    kept until the core runs. ResumeFailed when every try fails, with the command that resumes it."""
    err = stop = None
    for n in range(RESUME_TRIES):
        try:
            if n:
                wait(RESUME_WAIT_S)
            bus.resume()
            break
        except Exception as e:
            err = e
        except BaseException as e:
            err = stop = e
    else:
        raise ResumeFailed("THE RADIO'S CORE MAY STILL BE HALTED: %d resumes failed (%s). Halted, its watchdog is "
                           "frozen and a keyed PA stays keyed. Resume it now with: %s ; if that fails, run it "
                           "again, else remove the battery" % (RESUME_TRIES, str(err) or type(err).__name__, bus.resume_cmd))
    if stop is not None:
        raise stop


def hold_off(bus, addr):
    """The hold ended: request 0 (the firmware ends it by itself 2 s after the last request)."""
    bus.exec([W(addr, 0)])


def read_bands(bus, kind, regions, hold=None, seq=1, clock=time.monotonic, total=HOLD_TOTAL_S, sess=None, tx=None):
    """Each band's session, in order: [(region, state, words, restore ok, info)]. With hold, each
    band asks the firmware's hold with a new request (seq + i) while the read is under total
    seconds old; the first band past it ends the hold, so the screen draws again, and it and
    the rest are read with the halts alone (info's capped). The hold ends after the last band
    or on an error; a failed hold_off then doesn't hide the error before it. With tx (a
    TxCheck), TX is read with the core running before the read starts and before every band,
    held or not, and each band's session reads it first at every halt (#342): keyed or
    unreadable at the start, the read is refused with nothing halted or written; later, the read
    stops (Refused) and the hold ends, so the key-up's TX mark, refusal or TX-protect line shows
    at once."""
    sess = sess or session
    if tx is not None:
        why = tx.why(bus, "start", "at the start")
        if why:
            raise Refused("%s: the read did not start, nothing halted or written" % why)
    bands, err, t0, on = [], None, clock(), hold is not None
    try:
        for i, r in enumerate(regions):
            info = {}
            if on and clock() - t0 >= total:
                on = False
                hold_off(bus, hold)
            if i and tx is not None:
                why = tx.why(bus, "bands", "mid-read")
                if why:
                    raise Refused("%s: the read stopped after %d of %d bands%s" % (
                        why, i, len(regions), ", the hold ended" if hold is not None else ""))
            if hold is not None and not on:
                info["capped"] = True
            st, out, ok = sess(bus, kind, r, info=info, hold=hold if on else None, seq=seq + i, tx=tx)
            bands.append((r, st, out, ok, info))
    except BaseException as e:
        err = e
        raise
    finally:
        if hold is not None:
            try:
                hold_off(bus, hold)
            except Exception:
                if err is None:
                    raise
    return bands


def session(bus, kind, region=None, tries=None, wait=time.sleep, info=None, clock=time.monotonic,
            rnd=random.random, hold=None, seq=1, tx=None):
    """Halt, guard, frames, restore, resume. Returns (state, [IDR words per frame], restore ok);
    info, when given, gets the halt's length (halt_s), the halts it took (tries) and every
    register read back otherwise than saved (diffs). A frame band waits for an idle bus
    (idle_guard), resuming between halts for a random time up to IDLE_WAIT_S. With hold (the
    address of HOLD_SYM), a frame band first asks the firmware's screen hold for request seq
    (info's held: whether its idle word echoed it); the halts and guards are as without. With tx
    (a TxCheck), each halt reads TX before anything else, and keyed or unreadable resumes the core
    at once and refuses (#342): a keyed radio is halted for that one read only. Every way out of a
    halt, a probe error or a stop signal from the halt command on included, goes through
    resume_core."""
    frame = kind == "frame"
    tries = tries or (IDLE_TRIES if frame else GUARD_TRIES)
    if frame and hold is not None:
        held = hold_on(bus, hold, seq, wait)
        if info is not None:
            info["held"] = held
    why, seen, t0 = None, {}, clock()
    for n in range(1, tries + 1):
        t_halt = clock()
        try:
            bus.halt()
            keyed = tx.why(bus, "halts", "at halt %d" % n) if tx is not None else None
            if keyed:
                raise Refused("%s: resumed at once, nothing written" % keyed)
            st = read_state(bus)
            why = idle_guard(st) if frame else guard(st)
            if why is None:
                if info is not None:
                    info["tries"] = n
                out, ok = read_halted(bus, kind, region, st, info)
        finally:
            resume_core(bus, wait)
        if why is None:
            if info is not None:
                info["halt_s"] = clock() - t_halt
            return st, out, ok
        seen[why] = seen.get(why, 0) + 1
        wait(IDLE_WAIT_S * rnd() if frame else GUARD_WAIT_S)
    raise Refused("no idle bus in %d halts over %.1f s, gave up at the cap: %s" % (
        tries, clock() - t0, "; ".join("%s %d" % kv for kv in sorted(seen.items(), key=lambda kv: -kv[1])))
        if frame else "%s (%d tries)" % (why, tries))


def read_halted(bus, kind, region, st, info):
    """The frames with the core halted, the guards passed on state st, and the restore, which runs
    whatever happens in them: ([words per frame], restore ok). The caller resumes."""
    out, ok = [], False
    try:
        for cmd, params, nread in plan(kind, region):
            ops = frame_ops_for(st, kind, cmd, params, nread)
            check_ops(st, ops, kind == "frame")
            out.append(bus.exec(ops))
    finally:
        spi = spi_restore_ops(st) if kind == "frame" else []
        rops = spi + restore_ops(st)
        check_ops(st, rops, kind == "frame")
        back = bus.exec(rops)
        diffs = differences(st, back[:6], back[-4:]) if spi else []
        ok = restored(st, back[-4:]) and not diffs
        if info is not None:
            info["diffs"] = diffs if spi else ([] if ok else ["pins: " + " ".join(
                "%08x" % v for v in back[-4:])])
    return out, ok


def bits(words, pin):
    return [w >> pin & 1 for w in words]


def pack(bs, off, n):
    out = []
    for i in range(n):
        v = 0
        for b in bs[off + 8 * i:off + 8 * i + 8]:
            v = v << 1 | b
        out.append(v)
    return out


def id_line(name, bs):
    raw = "".join(str(b) for b in bs)
    if len(set(bs)) == 1:
        return "RDDID on %s: %s, all %d: the line's idle level, the panel does not drive it" % (
            name, raw, bs[0])
    for off in range(3):
        if tuple(pack(bs, off, 3)) == ST7789V_ID:
            return "RDDID on %s: 85 85 52 after %d dummy clock(s): ST7789V, this line reads" % (name, off)
    return "RDDID on %s: %s, no 85 85 52 at offsets 0-2 (%s at 1)" % (
        name, raw, " ".join("%02x" % v for v in pack(bs, 1, 3)))


def low2_score(bs, off, n):
    vals = pack(bs, off, n)
    return sum(1 for v in vals if not v & 3) / float(n) if n else 0.0


def word_bits(words):
    return [w >> (31 - i) & 1 for w in words for i in range(32)]


def raw_bytes(words):
    return b"".join(struct.pack(">I", w & M32) for w in words)


def raw_words(data):
    return list(struct.unpack(">%dI" % (len(data) // 4), data[:len(data) // 4 * 4]))


def pixels(bs, off, w, h):
    """The 18-bit read format: R, G, B a byte each, six bits at the top; to 8-bit RGB rows."""
    vals, rows = pack(bs, off, 3 * w * h), []
    for r in range(h):
        row = []
        for c in range(w):
            px = vals[3 * (r * w + c):3 * (r * w + c) + 3]
            row.append(tuple(v & 0xFC | v >> 6 for v in px))
        rows.append(row)
    return rows


def png_bytes(w, h, rows):
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in rows)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & M32)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def tcl_script(ops):
    parts = ["set _r {}"]
    for op in ops:
        if op[0] == "w":
            parts.append("write_memory 0x%08x %d {0x%08x}" % (op[1], op[3] if len(op) > 3 else 32, op[2]))
        else:
            parts.append("lappend _r [lindex [read_memory 0x%08x 32 1] 0]" % op[1])
    return "; ".join(parts + ["set _r"])


def spi_loop_script(n, cr1):
    """n frames from SPI2: SR read; RXP, take RXDR; SUSP, SUSPC then CR1 (CSTART set) again.
    Capped at 4n + 64 passes; the caller refuses a short list."""
    return ("set _r {}; set _n %d; set _i 0; while {$_n > 0 && $_i < %d} { incr _i; "
            "set _s [lindex [read_memory 0x%08x 32 1] 0]; "
            "if {$_s & 1} { lappend _r [lindex [read_memory 0x%08x 32 1] 0]; incr _n -1 } "
            "elseif {$_s & 0x%x} { write_memory 0x%08x 32 {0x%08x}; write_memory 0x%08x 32 {0x%08x} } }; "
            "set _r" % (n, 4 * n + 64, SPI2 + SPI_SR, SPI2 + SPI_RXDR, SUSP, SPI2 + SPI_IFCR, SUSP,
                        SPI2 + SPI_CR1, cr1))


def drain_script(cap, width):
    """SPI2's receive FIFO emptied: RXDR read (width bits) while SR shows a frame, at most cap
    reads; then SR, which OcdTcl.exec checks."""
    return ("set _i 0; while {$_i < %d && ([lindex [read_memory 0x%08x 32 1] 0] & 0x%x)} "
            "{ read_memory 0x%08x %d 1; incr _i }; lindex [read_memory 0x%08x 32 1] 0"
            % (cap, SPI2 + SPI_SR, drain_mask(width), SPI2 + SPI_RXDR, width, SPI2 + SPI_SR))


def parse_tcl(out, want):
    try:
        vals = [int(t, 0) for t in out.split()]
    except ValueError:
        vals = None
    if vals is None or (want is not None and len(vals) != want):
        raise RunError("openocd: %s" % (out.strip()[:120] or "no reply"))
    return vals


def parent_watch(pid):
    """Tcl run before openocd's init and after it: twice a second openocd looks whether the run that
    started it (pid) is still its parent. Once it isn't (a SIGKILL, which no cleanup outlives),
    openocd resumes a halted core and ends, so it never keeps the probe. With run_touched set (OcdTcl.exec: a
    write in this halt, so SPI2 or the panel's pins may not be as the firmware left them) it restarts the
    radio instead, and resumes only if that leaves the core halted."""
    return ("proc run_ppid {} { set f [open /proc/self/stat]; set s [read $f]; close $f; lindex $s 3 }; "
            "set run_pp [run_ppid]; set run_touched 0; "
            "proc run_halted {} { expr {([lindex [read_memory 0x%08x 32 1] 0] & 0x%x) != 0} }; "
            "proc run_watch {} { if {[run_ppid] == $::run_pp && [file exists /proc/%d]} { after 500 run_watch; return }; "
            "catch { if {[run_halted]} { if {$::run_touched} { catch { reset run } }; "
            "if {[catch run_halted h] || $h} { resume } } }; shutdown }" % (DHCSR, S_HALT, pid),
            "run_watch")


class OcdTcl:
    """One openocd with its Tcl port on localhost; closed (and its log recorded) by close(). It runs in
    a session of its own, so a stop sent to the run's process group (timeout, a closed terminal, Ctrl-C)
    leaves it there to resume the core (review-342-4 medium 1); close() or parent_watch ends it."""
    mine = False            # a halt of ours is under way: from the halt command to a resume read back
    touched = False         # a write went out in this halt (run_touched in openocd: parent_watch)
    unresumed = None        # close()'s ResumeFailed
    late = False            # close()'s own resume worked, after the halt's had failed or a stop came before it

    def __init__(self, exe, cfg, log_path, connect_s=15):
        try:
            if testguard.in_test() and exe != testguard.exe("openocd"):
                raise Refused("in a test, and %s is not the stand-in openocd" % exe)
        except testguard.Refused as e:
            raise Refused(str(e))
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
        s.close()
        if "tcl_port disabled" not in cfg:
            raise RunError("internal: the openocd configuration has no tcl_port line")
        self.resume_cmd = shlex.join([exe] + list(cfg) + ["-c", "init", "-c", "halt", "-c", "resume", "-c", "shutdown"])
        if os.environ.get("OPENPMR_PROBE"):    # a computer's own guard in front of openocd wants it on this command too
            self.resume_cmd = "OPENPMR_PROBE=%s %s" % (shlex.quote(os.environ["OPENPMR_PROBE"]), self.resume_cmd)
        before, after = parent_watch(os.getpid())
        self.argv = [exe] + [("tcl_port %d" % port if c == "tcl_port disabled" else c) for c in cfg] \
            + ["-c", before, "-c", "init", "-c", after]
        self.log_path, self.sock, self.port = log_path, None, port
        with open(log_path, "w") as log:
            self.p = subprocess.Popen(self.argv, stdin=subprocess.DEVNULL, stdout=log,
                                      stderr=subprocess.STDOUT, pass_fds=PASS_FDS, start_new_session=True)
        try:
            self.connect(time.monotonic() + connect_s, connect_s)
        except BaseException:
            self.end(0)
            raise

    def connect(self, end, connect_s):
        own = "Listening on port %d for tcl connections" % self.port   # this openocd's own line: whatever else answers there isn't it
        while self.sock is None:
            try:
                with open(self.log_path, errors="replace") as f:
                    if own not in f.read():
                        raise OSError("not listening yet")
                self.sock = socket.create_connection(("127.0.0.1", self.port), timeout=1)
            except OSError:
                if self.p.poll() is not None:
                    with open(self.log_path, errors="replace") as f:
                        why = f.read().strip().rpartition("\n")[2]
                    raise RunError("openocd ended (%d) before its Tcl port opened: %s" % (self.p.returncode, why))
                if time.monotonic() > end:
                    raise RunError("openocd's Tcl port did not open in %d s" % connect_s)
                time.sleep(0.2)

    def cmd(self, script, link_s=30):
        """script's reply. A call that ends without its reply (a timeout, a lost link, a stop signal)
        drops the connection, so a late reply is never taken for the next call's; the next call
        connects again."""
        try:
            if self.sock is None:
                self.sock = socket.create_connection(("127.0.0.1", self.port), timeout=1)
            self.sock.settimeout(link_s)
            self.sock.sendall(script.encode() + b"\x1a")
            buf = b""
            while not buf.endswith(b"\x1a"):
                d = self.sock.recv(65536)
                if not d:
                    raise RunError("openocd closed its Tcl link")
                buf += d
        except BaseException as e:
            if self.sock is not None:
                self.sock.close()
                self.sock = None
            if isinstance(e, OSError):
                raise RunError("openocd's Tcl link: %s" % (str(e) or type(e).__name__))
            raise
        return buf[:-1].decode(errors="replace")

    def exec(self, ops):
        vals, part = [], []
        for op in ops + [None]:
            if part and (op is None or op[0] in ("x", "d") or len(part) == CHUNK):
                if self.mine and not self.touched and any(o[0] == "w" for o in part):
                    self.cmd("set run_touched 1")
                    self.touched = True
                vals += parse_tcl(self.cmd(tcl_script(part)), sum(1 for o in part if o[0] == "r"))
                part = []
            if op is None:
                break
            if op[0] not in ("x", "d"):
                part.append(op)
                continue
            if op[0] == "d":
                sr = parse_tcl(self.cmd(drain_script(op[1], op[2])), 1)[0]
                if sr & drain_mask(op[2]):
                    raise RunError("SPI2's receive FIFO not empty after %d reads (SR %08x)" % (op[1], sr))
                continue
            for k in range(0, op[1], SPI_CHUNK):
                m = min(SPI_CHUNK, op[1] - k)
                got = parse_tcl(self.cmd(spi_loop_script(m, op[2])), None)
                if len(got) != m:
                    raise RunError("SPI2 read stopped after %d of %d frames" % (k + len(got), op[1]))
                vals += got
        return vals

    def halted(self):
        return bool(self.exec([R(DHCSR)])[0] & S_HALT)

    def halt(self):
        self.cmd("set run_touched 0")
        self.touched, self.mine = False, True
        self.cmd("halt")
        if not self.halted():
            raise RunError("the core did not halt")

    def resume(self):
        self.cmd("resume", RESUME_LINK_S)
        if parse_tcl(self.cmd(tcl_script([R(DHCSR)]), RESUME_LINK_S), 1)[0] & S_HALT:
            raise RunError("the core did not resume")
        self.mine = False

    def close(self):
        """openocd ended, whatever happens: (return code, log text). First the core is resumed when a halt
        of ours may still stand (a stop between a halt's last reply and its resume); a resume that
        fails here is left in unresumed, for the caller to raise once the log is kept."""
        try:
            if self.mine:
                try:
                    resume_core(self)
                    self.late = True
                except ResumeFailed as e:
                    self.unresumed = e
            if self.p.poll() is None:
                try:
                    self.cmd("shutdown", RESUME_LINK_S)
                except RunError:
                    pass
            if self.sock:
                self.sock.close()
        finally:
            self.end(10)
        with open(self.log_path, errors="replace") as f:
            return self.p.returncode, f.read()

    def end(self, wait_s):
        """openocd ended: by itself within wait_s, else by SIGTERM, else by SIGKILL."""
        try:
            self.p.wait(wait_s)
        except subprocess.TimeoutExpired:
            self.p.terminate()
            try:
                self.p.wait(5)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait(5)


def frame_summary(bands, dummy=None, png_path=None):
    """A frame read in bands: [(region, state, out, ok, info)], one halt each. The state line of
    the first, a line a band (its halt, SR at the end, the restore), the PNG and its raw words
    (screen.py decode RAW W H DUMMY OUT ROWS redoes it)."""
    off = DUMMY_DEFAULT if dummy is None else dummy
    lines = summary("probe", bands[0][1], [[]], True)[:1]
    rows, words_all = [], []
    for (x, y, w, h), st, out, ok, info in bands:
        words, sr = out[2][:-1], out[2][-1]
        whole = sr & EOT and not sr & (OVR | RXP)
        lines.append("band y %d-%d: %d halt(s) to an idle bus; halt %.2f s; SPI2 at the end SR %08x%s; restore %s" % (
            y, y + h - 1, info.get("tries", 1), info.get("halt_s", 0.0), sr, "" if whole else " NOT whole (EOT %d, OVR %d, RXP %d)"
            % (sr >> 3 & 1, sr >> 6 & 1, sr & 1), "read back as saved" if ok else
            "DIFFERS: " + "; ".join(info.get("diffs") or ["not named"])))
        rows += pixels(word_bits(words), off, w, h)
        words_all += words
    (x, y, w, _), h = bands[0][0], sum(b[0][3] for b in bands)
    bs = word_bits(bands[0][2][2][:-1])
    n = 3 * w * bands[0][0][3]
    lines.append("RAMRD on PI3 by SPI2: %d dummy clock(s) (%s); first band, bytes with the low two bits 0: %s"
                 % (off, "--dummy" if dummy is not None else "the default", " ".join(
                     "%d:%.2f" % (o, low2_score(bs, o, n)) for o in range(DUMMY_MAX + 1))))
    halts = [b[4].get("halt_s", 0.0) for b in bands]
    bad = sum(1 for b in bands if not b[3])
    lines.append("%d band(s) of %d row(s), halts %.2f s longest, %.1f s in all; restore %s" % (
        len(bands), bands[0][0][3], max(halts), sum(halts),
        "read back as saved every time" if not bad else "DIFFERS in %d band(s)" % bad))
    if png_path:
        with open(png_path[:-4] + ".raw", "wb") as f:
            f.write(raw_bytes(words_all))
        with open(png_path, "wb") as f:
            f.write(png_bytes(w, h, rows))
        lines.append("%dx%d at %d,%d: %s (raw words %s.raw, %d rows a band)" % (
            w, h, x, y, png_path, png_path[:-4], bands[0][0][3]))
    return lines


def summary(kind, st, out, ok, region=None, dummy=None, png_path=None):
    """The row's lines; writes the PNG for a pixel read."""
    lines = ["state: GPIOI MODER %08x ODR %08x, GPIOD ODR %08x, SPI2 CR1 %08x SR %08x, "
             "DMA1 S4 CR %08x NDTR %d; PD7 %s"
             % (st[(GPIOI, MODER)], st[(GPIOI, ODR)], st[(GPIOD, ODR)], st[(SPI2, SPI_CR1)],
                st[(SPI2, SPI_SR)], st[(DMA1, S4CR)], st[(DMA1, S4NDTR)] & 0xFFFF,
                "low as the firmware left it, held low, not written" if held(st)
                else "high, taken low for each frame")]
    if kind == "frame":
        x, y, w, h = region
        words, sr = out[2][:-1], out[2][-1]
        whole = sr & EOT and not sr & (OVR | RXP)
        lines.append("SPI2 at the end: SR %08x: %s" % (sr, "EOT, no overrun, FIFO empty: every frame "
                     "read once" if whole else "NOT whole (EOT %d, OVR %d, RXP %d)"
                     % (sr >> 3 & 1, sr >> 6 & 1, sr & 1)))
        bs, n = word_bits(words), 3 * w * h
        scores = [low2_score(bs, o, n) for o in range(DUMMY_MAX + 1)]
        off = dummy if dummy is not None else max(range(DUMMY_MAX + 1), key=lambda o: scores[o])
        lines.append("RAMRD on PI3 by SPI2: %d dummy clock(s) (%s); bytes with the low two bits 0: %s"
                     % (off, "--dummy" if dummy is not None else "the best score; not settled by it",
                        " ".join("%d:%.2f" % (o, s) for o, s in enumerate(scores))))
        if png_path:
            with open(png_path[:-4] + ".raw", "wb") as f:
                f.write(raw_bytes(words))
            with open(png_path, "wb") as f:
                f.write(png_bytes(w, h, pixels(bs, off, w, h)))
            lines.append("%dx%d at %d,%d: %s (raw words %s.raw)" % (w, h, x, y, png_path, png_path[:-4]))
    elif kind == "probe":
        lines += [id_line("PI2 (MISO)", bits(out[0], MISO)), id_line("PI3 (SDA)", bits(out[0], MOSI))]
    else:
        x, y, w, h = region
        n = 3 * w * h
        for name, pin in (("PI2", MISO), ("PI3", MOSI)):
            bs = bits(out[2], pin)
            if len(set(bs)) == 1:
                lines.append("RAMRD on %s: all %d, the line's idle level" % (name, bs[0]))
                continue
            scores = [low2_score(bs, o, n) for o in range(DUMMY_MAX + 1)]
            off = dummy if dummy is not None else max(range(DUMMY_MAX + 1), key=lambda o: scores[o])
            lines.append("RAMRD on %s: %d dummy clock(s) (%s); bytes with the low two bits 0: %s"
                         % (name, off, "--dummy" if dummy is not None else
                            "the best score; assumes the read's low two bits are 0, not known",
                            " ".join("%d:%.2f" % (o, s) for o, s in enumerate(scores))))
            if png_path:
                p = png_path if name == "PI2" else png_path[:-4] + "-pi3.png"
                with open(p, "wb") as f:
                    f.write(png_bytes(w, h, pixels(bs, off, w, h)))
                lines.append("%dx%d at %d,%d from %s: %s" % (w, h, x, y, name, p))
    lines.append("restore: %s; core resumed" % ("read back as saved" if ok else "DIFFERS from the saved state"))
    return lines


def decode_main(argv):
    """screen.py decode RAW W H DUMMY OUT.png [ROWS]: a frame's raw words again at another dummy
    count; ROWS, the rows a band of a banded read (each band its own RAMRD)."""
    raw, w, h, off, png = argv[0], int(argv[1]), int(argv[2]), int(argv[3]), argv[4]
    band = int(argv[5]) if len(argv) > 5 else h
    with open(raw, "rb") as f:
        words = raw_words(f.read())
    rows, k = [], 0
    for y in range(0, h, band):
        bh = min(band, h - y)
        rows += pixels(word_bits(words[k:k + nwords(w, bh)]), off, w, bh)
        k += nwords(w, bh)
    with open(png, "wb") as f:
        f.write(png_bytes(w, h, rows))
    return 0


if __name__ == "__main__":
    if len(sys.argv) not in (7, 8) or sys.argv[1] != "decode":
        sys.exit("usage: screen.py decode RAW W H DUMMY OUT.png [ROWS]")
    sys.exit(decode_main(sys.argv[2:]))
