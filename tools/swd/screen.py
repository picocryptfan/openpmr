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

Bit-banged over SWD, so slow: RDDID is about 130 register accesses, a pixel about 75. The pixel
read is for small regions (MAX_PIXELS); a whole frame needs another path (the report's Next).
"""

import os
import random
import socket
import struct
import subprocess
import time
import zlib

PASS_FDS = ()      # run.py sets the radio lock's descriptor here, so openocd holds it too

M32 = 0xFFFFFFFF
DHCSR, S_HALT = 0xE000EDF0, 1 << 17
GPIOB, GPIOD, GPIOG, GPIOI = 0x58020400, 0x58020C00, 0x58021800, 0x58022000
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
TXTF, RXPLVL, RXWNE = 1 << 4, 3 << 13, 1 << 15   # SR (RM0433 SPI registers)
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
    fork's Pmr171Dma_Busy is asked only while a run is in flight), the receive FIFO empty, no
    flag set but EOT and TXTF (which the read sets again), the panel deselected (PD7 high: no
    command or pixel run of the firmware's half-way), then guard's checks."""
    cr1, sr = st[(SPI2, SPI_CR1)], st[(SPI2, SPI_SR)]
    if st[(DMA1, S4CR)] & DMA_EN:
        return "the panel DMA stream is on"
    if cr1 & SPE:
        return "SPI2 is on (SPE 1)"
    if sr & (RXP | RXPLVL | RXWNE):
        return "SPI2's receive FIFO is not empty"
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


def spi_read_ops(st, cmd, nwords, hold=False):
    """The command bit-banged, then SPI2 a half-duplex receiver on PI3 (its own line) for nwords
    32-bit frames: MASRX stops the clock while the receive FIFO is full, so the SWD reads set the
    pace. Then SR, to show every frame was read once; then SPE off and our pins GPIO again."""
    out = st[(GPIOI, MODER)]
    for p in OUR_PINS:
        out = field(out, p, 1)
    ops = [W(GPIOI + BSRR, rst(SCK) | rst(MOSI) | rst(DC)), W(GPIOI + MODER, out)]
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
        if v != want:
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


def session(bus, kind, region=None, tries=None, wait=time.sleep, info=None, clock=time.monotonic,
            rnd=random.random):
    """Halt, guard, frames, restore, resume. Returns (state, [IDR words per frame], restore ok);
    info, when given, gets the halt's length (halt_s), the halts it took (tries) and every
    register read back otherwise than saved (diffs). A frame band waits for an idle bus
    (idle_guard), resuming between halts for a random time up to IDLE_WAIT_S."""
    frame = kind == "frame"
    tries = tries or (IDLE_TRIES if frame else GUARD_TRIES)
    why, seen, t0 = None, {}, clock()
    for n in range(1, tries + 1):
        t_halt = clock()
        bus.halt()
        st = read_state(bus)
        why = idle_guard(st) if frame else guard(st)
        if why is None:
            break
        seen[why] = seen.get(why, 0) + 1
        bus.resume()
        wait(IDLE_WAIT_S * rnd() if frame else GUARD_WAIT_S)
    else:
        raise Refused("no idle bus in %d halts over %.1f s, gave up at the cap: %s" % (
            tries, clock() - t0, "; ".join("%s %d" % kv for kv in sorted(seen.items(), key=lambda kv: -kv[1])))
            if frame else "%s (%d tries)" % (why, tries))
    if info is not None:
        info["tries"] = n
    out, ok = [], False
    try:
        for cmd, params, nread in plan(kind, region):
            ops = frame_ops_for(st, kind, cmd, params, nread)
            check_ops(st, ops, kind == "frame")
            out.append(bus.exec(ops))
    finally:
        try:
            spi = spi_restore_ops(st) if kind == "frame" else []
            rops = spi + restore_ops(st)
            check_ops(st, rops, kind == "frame")
            back = bus.exec(rops)
            diffs = differences(st, back[:6], back[-4:]) if spi else []
            ok = restored(st, back[-4:]) and not diffs
            if info is not None:
                info["diffs"] = diffs if spi else ([] if ok else ["pins: " + " ".join(
                    "%08x" % v for v in back[-4:])])
        finally:
            bus.resume()
            if info is not None:
                info["halt_s"] = clock() - t_halt
    return st, out, ok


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


def parse_tcl(out, want):
    try:
        vals = [int(t, 0) for t in out.split()]
    except ValueError:
        vals = None
    if vals is None or (want is not None and len(vals) != want):
        raise RunError("openocd: %s" % (out.strip()[:120] or "no reply"))
    return vals


class OcdTcl:
    """One openocd with its Tcl port on localhost; closed (and its log recorded) by close()."""

    def __init__(self, exe, cfg, log_path, connect_s=15):
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
        s.close()
        if "tcl_port disabled" not in cfg:
            raise RunError("internal: the openocd configuration has no tcl_port line")
        self.argv = [exe] + [("tcl_port %d" % port if c == "tcl_port disabled" else c) for c in cfg] \
            + ["-c", "init"]
        self.log_path, self.sock = log_path, None
        with open(log_path, "w") as log:
            self.p = subprocess.Popen(self.argv, stdin=subprocess.DEVNULL, stdout=log,
                                      stderr=subprocess.STDOUT, pass_fds=PASS_FDS)
        end = time.monotonic() + connect_s
        while self.sock is None:
            try:
                self.sock = socket.create_connection(("127.0.0.1", port), timeout=1)
            except OSError:
                if self.p.poll() is not None:
                    raise RunError("openocd ended (%d) before its Tcl port opened" % self.p.returncode)
                if time.monotonic() > end:
                    raise RunError("openocd's Tcl port did not open in %d s" % connect_s)
                time.sleep(0.2)
        self.sock.settimeout(30)

    def cmd(self, script):
        self.sock.sendall(script.encode() + b"\x1a")
        buf = b""
        while not buf.endswith(b"\x1a"):
            d = self.sock.recv(65536)
            if not d:
                raise RunError("openocd closed its Tcl link")
            buf += d
        return buf[:-1].decode(errors="replace")

    def exec(self, ops):
        vals, part = [], []
        for op in ops + [None]:
            if part and (op is None or op[0] == "x" or len(part) == CHUNK):
                vals += parse_tcl(self.cmd(tcl_script(part)), sum(1 for o in part if o[0] == "r"))
                part = []
            if op is None:
                break
            if op[0] != "x":
                part.append(op)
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
        self.cmd("halt")
        if not self.halted():
            raise RunError("the core did not halt")

    def resume(self):
        self.cmd("resume")
        if self.halted():
            raise RunError("the core did not resume")

    def close(self):
        """Returns (return code, log text)."""
        try:
            if self.sock:
                try:
                    self.cmd("shutdown")
                except (OSError, RunError):
                    pass
                self.sock.close()
        finally:
            try:
                self.p.wait(10)
            except subprocess.TimeoutExpired:
                self.p.terminate()
                try:
                    self.p.wait(5)
                except subprocess.TimeoutExpired:
                    self.p.kill()
                    self.p.wait(5)
        with open(self.log_path, errors="replace") as f:
            return self.p.returncode, f.read()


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
    import sys
    if len(sys.argv) not in (7, 8) or sys.argv[1] != "decode":
        sys.exit("usage: screen.py decode RAW W H DUMMY OUT.png [ROWS]")
    sys.exit(decode_main(sys.argv[2:]))
