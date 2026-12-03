#!/usr/bin/env python3
"""pinmap: list the GPIO pins an STM32H7 firmware image sets up.

  pinmap.py IMAGE [--base ADDR] [--offset N] [--json OUT]

IMAGE is an ELF (load address from its program headers; symbol names, if any, are
used only to label results) or a raw binary, where --base is the address its first
byte (after skipping --offset bytes) runs at.

Static only.  A recursive Thumb disassembly from the vector table and from code
pointers found in the image, then one forward constant-propagation pass per function
that records calls to HAL_GPIO_Init / WritePin / ReadPin / TogglePin (found by their
structure, not by name) and direct stores to the GPIO and RCC registers.  Also finds
tables of (port, pin) pairs, as used by key-scan loops.
"""
import argparse
import bisect
import json
import re
import struct
import sys

from capstone import Cs, CS_ARCH_ARM, CS_MODE_MCLASS, CS_MODE_THUMB
from capstone import arm as A

M = 0xFFFFFFFF
GPIO0, NPORT, PORTS = 0x58020000, 11, "ABCDEFGHIJK"
RCC = 0x58024400
CANON = {"sb": "r9", "sl": "r10", "fp": "r11", "ip": "r12"}
_N = ("UBFX TST B BL BLX BX CBZ CBNZ TBB TBH POP PUSH LDR LDRB LDRH LDRSB LDRSH LDRD STR STRB "
      "STRH STRD STM STMDB LDM LDMDB MOV MOVW MOVT MVN ADD ADDW SUB SUBW ORR AND BIC EOR "
      "LSL LSR UXTH UXTB ADR RSB ORN UDF BKPT VLDR VSTR").split()
I = type("I", (), {n: getattr(A, "ARM_INS_" + n, -1000 - i) for i, n in enumerate(_N)})
LOADS = {I.LDR: 4, I.LDRB: 1, I.LDRH: 2, I.LDRSB: 1, I.LDRSH: 2}
STORES = {I.STR: 4, I.STRB: 1, I.STRH: 2}
ALU = {I.ADD: "add", I.ADDW: "add", I.SUB: "sub", I.SUBW: "sub", I.ORR: "orr", I.AND: "and",
       I.BIC: "bic", I.EOR: "eor", I.LSL: "lsl", I.LSR: "lsr", I.RSB: "rsb", I.ORN: "orn"}
GPR = {"r%d" % i for i in range(13)} | {"sp", "lr"}


def isfp(n):
    """An FP register name (s0-s31, d0-d31, q0-q15), not sp."""
    return n[:1] in ("s", "d", "q") and n[1:].isdigit()

# RCC enable registers (offset from RCC) and the bit of each peripheral (RM0433).
RCC_EN = {
    0xD4: {0: "MDMA", 4: "DMA2D", 5: "JPGDEC", 12: "FMC", 14: "QSPI", 16: "SDMMC1"},
    0xD8: {0: "DMA1", 1: "DMA2", 5: "ADC12", 15: "ETH1MAC", 16: "ETH1TX", 17: "ETH1RX",
           25: "USB1OTGHS", 26: "USB1OTGHSULPI", 27: "USB2OTGFS", 28: "USB2OTGFSULPI"},
    0xDC: {0: "DCMI", 4: "CRYP", 5: "HASH", 6: "RNG", 9: "SDMMC2"},
    0xE0: {**{i: "GPIO" + PORTS[i] for i in range(11)},
           19: "CRC", 21: "BDMA", 24: "ADC3", 25: "HSEM", 28: "BKPRAM"},
    0xE4: {3: "LTDC", 6: "WWDG1"},
    0xE8: {0: "TIM2", 1: "TIM3", 2: "TIM4", 3: "TIM5", 4: "TIM6", 5: "TIM7", 6: "TIM12",
           7: "TIM13", 8: "TIM14", 9: "LPTIM1", 14: "SPI2", 15: "SPI3", 16: "SPDIFRX",
           17: "USART2", 18: "USART3", 19: "UART4", 20: "UART5", 21: "I2C1", 22: "I2C2",
           23: "I2C3", 27: "CEC", 29: "DAC12", 30: "UART7", 31: "UART8"},
    0xEC: {1: "CRS", 2: "SWPMI1", 4: "OPAMP", 5: "MDIOS", 8: "FDCAN"},
    0xF0: {0: "TIM1", 1: "TIM8", 4: "USART1", 5: "USART6", 12: "SPI1", 13: "SPI4",
           16: "TIM15", 17: "TIM16", 18: "TIM17", 20: "SPI5", 22: "SAI1", 23: "SAI2",
           24: "SAI3", 28: "DFSDM1", 29: "HRTIM"},
    0xF4: {1: "SYSCFG", 3: "LPUART1", 5: "SPI6", 7: "I2C4", 9: "LPTIM2", 10: "LPTIM3",
           11: "LPTIM4", 12: "LPTIM5", 14: "COMP12", 15: "VREF", 16: "RTCAPB", 21: "SAI4"},
}
NOT_PIN_PERIPH = {"SYSCFG", "DMA1", "DMA2", "BDMA", "MDMA", "CRC", "HSEM", "BKPRAM", "DMA2D",
                  "JPGDEC", "CRYP", "HASH", "RNG", "TIM6", "TIM7", "WWDG1", "RTCAPB", "VREF",
                  "CRS"}

# Peripherals each alternate-function number can carry on the STM32H743 (datasheet AF table).
AF_FAMILY = {
    0: "SYS", 1: "TIM1/2/16/17,LPTIM1,HRTIM", 2: "SAI1,TIM3/4/5/12,HRTIM",
    3: "TIM8,LPTIM2/3/4/5,LPUART1,DFSDM1,HRTIM", 4: "I2C1/2/3/4,USART1,TIM15,LPTIM2,DFSDM1,CEC",
    5: "SPI1/2/3/4/5/6,CEC", 6: "SPI2/3,SAI1/3,I2C4,UART4,DFSDM1",
    7: "SPI2/3/6,USART1/2/3/6,UART7,SDMMC1", 8: "SPI6,SAI2/4,UART4/5/8,LPUART1,SDMMC1,SPDIFRX",
    9: "SAI4,FDCAN,TIM13/14,QSPI,FMC,SDMMC2,LTDC,SPDIFRX",
    10: "SAI2/4,TIM8,QSPI,SDMMC2,USB1OTGHS,USB2OTGFS,LTDC",
    11: "I2C4,UART7,SWPMI1,TIM1/8,DFSDM1,SDMMC2,MDIOS,ETH1MAC", 12: "TIM1/8,FMC,SDMMC1,MDIOS,USB1OTGHS,LTDC",
    13: "TIM1,DCMI,LTDC,COMP12", 14: "UART5,LTDC", 15: "EVENTOUT"}


def af_fits(af, periph):
    """True when the peripheral can sit on alternate function `af`."""
    if not isinstance(af, int) or af not in AF_FAMILY or not periph:
        return False
    periph = periph.replace("ULPI", "")
    m = re.match(r"^(I2C|[A-Z]+?)(\d*)$", periph)
    if not m:
        return periph in AF_FAMILY[af].split(",")
    for tok in AF_FAMILY[af].split(","):
        t = re.match(r"^(I2C|[A-Z]+?)([\d/]*)$", tok)
        if t and t.group(1) == m.group(1):
            if not t.group(2) or m.group(2) in t.group(2).split("/"):
                return True
        if tok == periph:
            return True
    return False


def port_of(v):
    if isinstance(v, int) and GPIO0 <= v < GPIO0 + 0x400 * NPORT and not (v - GPIO0) % 0x400:
        return PORTS[(v - GPIO0) // 0x400]
    return None


def bits(v, n=16):
    return [i for i in range(n) if v >> i & 1] if isinstance(v, int) else []


def mode_str(m):
    if not isinstance(m, int):
        return "?"
    base, od, exti, trig = m & 3, m >> 4 & 1, m >> 16 & 3, m >> 20 & 3
    if exti:
        return "in-%s-%s" % ("irq" if exti & 1 else "evt", {1: "rise", 2: "fall", 3: "both"}.get(trig, "?"))
    s = ["in", "out", "af", "analog"][base]
    return s + ("-od" if od else "-pp") if base in (1, 2) else s


PULL = {0: "none", 1: "up", 2: "down"}
SPEED = {0: "low", 1: "med", 2: "high", 3: "vhigh"}


def is_sp(v):
    return isinstance(v, tuple) and v[0] == "sp"


def vadd(v, k):
    if isinstance(v, int):
        return (v + k) & M
    if is_sp(v):
        return ("sp", v[1] + k)
    return None


def binop(op, x, y):
    if isinstance(x, int) and isinstance(y, int):
        r = {"add": x + y, "sub": x - y, "orr": x | y, "and": x & y, "bic": x & ~y,
             "eor": x ^ y, "lsl": x << (y & 31), "lsr": x >> (y & 31), "rsb": y - x,
             "orn": x | ~y}[op]
        return r & M
    if op in ("add", "sub") and is_sp(x) and isinstance(y, int):
        return vadd(x, y if op == "add" else -y)
    if op == "add" and is_sp(y) and isinstance(x, int):
        return vadd(y, x)
    if isinstance(x, tuple) and x[0] == "io" and isinstance(y, int):
        _, ad, s, c = x
        if op == "orr":
            return ("io", ad, s | y, c & ~y & M)
        if op == "bic":
            return ("io", ad, s & ~y & M, c | y)
        if op == "and":
            return ("io", ad, s & y, c | (~y & M))
    return None


def parse_elf(d):
    phoff, shoff = struct.unpack_from("<II", d, 0x1C)
    phsz, phn, shsz, shn = struct.unpack_from("<HHHH", d, 0x2A)
    segs = []
    for i in range(phn):
        t, off, va, pa, fsz, msz, fl, al = struct.unpack_from("<8I", d, phoff + i * phsz)
        if t == 1 and fsz:
            segs.append((pa, d[off:off + fsz], fl))
    base = min(s[0] for s in segs)
    img = bytearray(max(s[0] + len(s[1]) for s in segs) - base)
    for pa, b, fl in segs:
        img[pa - base:pa - base + len(b)] = b
    code_end = max(pa + len(b) for pa, b, fl in segs if fl & 1)
    shs = [struct.unpack_from("<10I", d, shoff + i * shsz) for i in range(shn)]
    syms = []
    for sh in shs:
        if sh[1] == 2:
            so = shs[sh[6]][4]
            for j in range(sh[5] // 16):
                nm, val, sz, info, oth, ndx = struct.unpack_from("<IIIBBH", d, sh[4] + j * 16)
                if info & 0xF == 2 and val:
                    syms.append((val & ~1, sz, d[so + nm:d.index(b"\0", so + nm)].decode()))
    return bytes(img), base, code_end, sorted(syms)


class St:
    def __init__(self):
        self.regs = {"sp": ("sp", 0)}
        self.stack = {}


class Image:
    def __init__(self, data, base, code_end=None, syms=()):
        self.img, self.base = data, base
        self.end = base + len(data)
        self.code_end = code_end or self.end
        self.syms = list(syms)
        self.symaddr = [s[0] for s in self.syms]
        # M-class: without it MRS/MSR of the core registers (IPSR, PRIMASK) do not decode
        # and the walk stops there, missing the rest of the function
        self.md = Cs(CS_ARCH_ARM, CS_MODE_THUMB | CS_MODE_MCLASS)
        self.md.detail = True
        self.ins, self.cover, self.data = {}, set(), set()
        self.fstarts, self.calls = set(), {}
        self.flits = {}
        self.events, self.rcc = [], {}

    # ---- memory
    def word(self, a, n=4):
        if isinstance(a, int) and self.base <= a and a + n <= self.end:
            return int.from_bytes(self.img[a - self.base:a - self.base + n], "little")
        return None

    def cstring(self, a):
        if not (isinstance(a, int) and self.base <= a < self.end):
            return None
        o = a - self.base
        e = self.img.find(b"\0", o, o + 200)
        s = self.img[o:e] if e > o else b""
        return s.decode() if len(s) > 3 and all(32 <= c < 127 for c in s) else None

    def rn(self, ins, r):
        n = ins.reg_name(r)
        return CANON.get(n, n)

    def dis(self, a):
        o = a - self.base
        for ins in self.md.disasm(self.img[o:o + 4], a, 1):
            return ins
        return None

    # ---- pass 1: recursive descent
    def walk(self, seeds):
        todo = list(seeds)
        while todo:
            a = todo.pop()
            while self.base <= a < self.code_end - 1 and a not in self.ins:
                if a in self.cover or a in self.data:
                    break
                ins = self.dis(a)
                if ins is None or (ins.size == 4 and (a + 2 in self.ins or a + 2 in self.data)):
                    break
                self.ins[a] = ins
                if ins.size == 4:
                    self.cover.add(a + 2)
                iid, ops = ins.id, ins.operands
                cond = ins.cc not in (A.ARM_CC_AL, A.ARM_CC_INVALID)
                if iid in LOADS or iid == I.LDRD:
                    for op in ops:
                        if op.type == A.ARM_OP_MEM and op.mem.base == A.ARM_REG_PC:
                            la = ((a + 4) & ~3) + self.disp(op)
                            self.data.update(range(la, la + (8 if iid == I.LDRD else 4), 2))
                if iid == I.B:
                    todo.append(ops[0].imm)
                    if not cond:
                        break
                elif iid in (I.CBZ, I.CBNZ):
                    todo.append(ops[1].imm)
                elif iid == I.BL and ops and ops[0].type == A.ARM_OP_IMM:
                    t = ops[0].imm
                    todo.append(t)
                    self.fstarts.add(t)
                    self.calls.setdefault(t, []).append(a)
                elif iid in (I.TBB, I.TBH):
                    n = self.case_count(a, ops[0].mem.index)
                    tb, sz = a + 4, (1 if iid == I.TBB else 2)
                    for k in range(n):
                        off = self.word(tb + k * sz, sz)
                        if off is not None:
                            todo.append(tb + 2 * off)
                    self.data.update(range(tb, tb + ((n * sz + 1) & ~1), 2))  # whole halfwords only
                    break
                elif not cond and (iid in (I.BX, I.UDF, I.BKPT) or
                                   (iid in (I.POP, I.LDM, I.LDR, I.MOV) and ops and
                                    any(o.type == A.ARM_OP_REG and o.reg == A.ARM_REG_PC for o in ops))):
                    break
                a += ins.size

    def case_count(self, a, idx):
        for back in (2, 4, 6, 8):
            p = self.ins.get(a - back)
            if p and p.mnemonic.startswith("cmp") and len(p.operands) == 2 and \
                    p.operands[0].type == A.ARM_OP_REG and p.operands[0].reg == idx and \
                    p.operands[1].type == A.ARM_OP_IMM:
                return p.operands[1].imm + 1
        return 0

    @staticmethod
    def disp(op):
        d = op.mem.disp
        if getattr(op, "subtracted", False) and d > 0:
            d = -d
        return d

    def disassemble(self):
        vec = []
        for k in range(1, 200):
            w = self.word(self.base + 4 * k)
            if w is None or (w and not (w & 1 and self.base <= w < self.code_end)):
                break
            if w:
                vec.append(w & ~1)
        self.fstarts.update(vec)
        self.walk(vec)
        # code pointers in data, literal pools and tables: odd words into the code that
        # start a function the ELF names (leaf functions too), or, with no names (a raw
        # image), that start with a prologue
        named = {s[0] for s in self.syms}
        ptrs = set()
        for o in range(0, len(self.img) - 3, 4):
            w = int.from_bytes(self.img[o:o + 4], "little")
            if w & 1 and self.base <= w < self.code_end and (w & ~1) not in self.ins:
                if (w & ~1) in named:
                    ptrs.add(w & ~1)
                    continue
                ins = self.dis(w & ~1)
                if ins and (ins.id == I.PUSH or (ins.id == I.STMDB and ins.writeback and
                            self.rn(ins, ins.operands[0].reg) == "sp")):
                    ptrs.add(w & ~1)
        self.fstarts.update(ptrs)
        self.walk(ptrs)
        for a in [a for a, i in self.ins.items() if a in self.data or (i.size == 4 and a + 2 in self.data)]:
            del self.ins[a]

    # ---- the GPIO driver functions, by structure
    def body(self, f, starts):
        k = bisect.bisect_right(starts, f)
        stop = starts[k] if k < len(starts) else self.code_end
        return [self.ins[a] for a in self.order[bisect.bisect_left(self.order, f):
                                                 bisect.bisect_left(self.order, stop)]]

    def find_gpio_funcs(self):
        self.order = sorted(self.ins)
        starts = sorted(self.fstarts)
        self.gfun, init_c = {}, []
        for f in self.calls:
            b = self.body(f, starts)
            if not b:
                continue
            lits = {self.word(((i.address + 4) & ~3) + self.disp(o)) for i in b for o in i.operands
                    if o.type == A.ARM_OP_MEM and o.mem.base == A.ARM_REG_PC}
            lits |= {o.imm & M for i in b for o in i.operands if o.type == A.ARM_OP_IMM}
            if len(b) > 40 and any(isinstance(v, int) and 0x58000000 <= v < 0x58000800 for v in lits):
                init_c.append((len(self.calls[f]), f, b))
            if len(b) <= 12 and not any(i.id in (I.BL, I.BLX) for i in b):
                mems = [(i.id, o.mem.base, o.mem.disp) for i in b for o in i.operands if o.type == A.ARM_OP_MEM]
                if mems and all(self.rn(b[0], m[1]) == "r0" for m in mems):
                    st = {d for iid, _, d in mems if iid in STORES}
                    ld = {d for iid, _, d in mems if iid in LOADS}
                    if 0x18 in st and 0x14 in ld:
                        self.gfun[f] = "toggle"
                    elif 0x18 in st and not ld:
                        self.gfun[f] = "write"
                    elif ld == {0x10} and not st:
                        self.gfun[f] = "read"
        if init_c:
            n, f, b = max(init_c)
            alias, struct_abi = {"r1"}, False
            for i in b:
                ops = i.operands
                if i.id == I.MOV and len(ops) == 2 and ops[1].type == A.ARM_OP_REG and \
                        self.rn(i, ops[1].reg) in alias:
                    alias.add(self.rn(i, ops[0].reg))
                if any(o.type == A.ARM_OP_MEM and self.rn(i, o.mem.base) in alias for o in ops):
                    struct_abi = True
                    break
            self.gfun[f] = "init" if struct_abi else "init-args"
        return self.gfun

    # ---- pass 2: forward constant propagation, one state per function
    def propagate(self):
        self._starts, self._clob = sorted(self.fstarts), {}
        f, st, pend, dead = None, St(), {}, False
        for a in self.order:
            if a in self.fstarts:
                f, st, pend = a, St(), {}
                self.flits.setdefault(f, set())
            elif dead:
                # after an unconditional branch the line-by-line state is not this
                # instruction's: take the state a forward branch brings, else none
                st = pend.pop(a, None) or St()
            dead = False
            if f is not None:
                ins = self.ins[a]
                if ins.id in (I.B, I.CBZ, I.CBNZ) and ins.operands and ins.operands[-1].type == A.ARM_OP_IMM \
                        and ins.operands[-1].imm > a:
                    c = St()
                    c.regs, c.stack = dict(st.regs), dict(st.stack)
                    pend.setdefault(ins.operands[-1].imm, c)
                self.step(st, ins, f)
                dead = ins.id == I.B and ins.cc in (A.ARM_CC_AL, A.ARM_CC_INVALID)

    def opval(self, st, ins, op):
        if op.type == A.ARM_OP_IMM:
            return op.imm & M
        if op.type != A.ARM_OP_REG:
            return None
        v = st.regs.get(self.rn(ins, op.reg))
        sh = op.shift
        if sh.type and sh.value:
            if not isinstance(v, int):
                return None
            if sh.type == A.ARM_SFT_LSL:
                return (v << sh.value) & M
            if sh.type == A.ARM_SFT_LSR:
                return v >> sh.value
            return None
        return v

    def memaddr(self, st, ins, op):
        m = op.mem
        if m.base == A.ARM_REG_PC:
            return ((ins.address + 4) & ~3) + self.disp(op)
        b = st.regs.get(self.rn(ins, m.base))
        k = self.disp(op)
        if m.index:
            iv = st.regs.get(self.rn(ins, m.index))
            if not isinstance(iv, int):
                return None
            sh = op.shift.value if op.shift.type == A.ARM_SFT_LSL else 0
            k += (iv << sh) * (-1 if getattr(op, "subtracted", False) else 1)
        return vadd(b, k)

    def load(self, st, ad, n):
        if is_sp(ad):
            o = ad[1]
            w = st.stack.get(o)
            if n == 4 and w and w[0] == "w":
                return w[1]
            bs = [st.stack.get(o + i) for i in range(n)]
            if all(b and b[0] == "b" for b in bs):
                return sum(b[1] << (8 * i) for i, b in enumerate(bs))
            return None
        if isinstance(ad, int):
            v = self.word(ad, n)
            if v is not None:
                return v
            if ad >= 0x40000000 and n == 4:
                return ("io", ad, 0, 0)
        return None

    def store(self, st, ad, v, n, ins, f, cond):
        if cond:
            v = None
        if is_sp(ad):
            o = ad[1]
            for i in range(-3, n):
                w = st.stack.get(o + i)
                if w and w[0] == "w" and (i >= 0 or -i < 4):
                    st.stack.pop(o + i)
            if isinstance(v, int):
                for i in range(n):
                    st.stack[o + i] = ("b", v >> (8 * i) & 0xFF)
            else:
                for i in range(n):
                    st.stack.pop(o + i, None)
                if n == 4:
                    st.stack[o] = ("w", v)
        elif isinstance(ad, int):
            self.on_store(ins.address, f, ad, v, n)

    def writeback(self, st, ins, mop, ops):
        if not ins.writeback:
            return
        name = self.rn(ins, mop.mem.base)
        last = ops[-1]
        if last.type == A.ARM_OP_IMM:
            st.regs[name] = vadd(st.regs.get(name), last.imm)
        elif last.type == A.ARM_OP_MEM:
            st.regs[name] = self.memaddr(st, ins, mop)

    def step(self, st, ins, f):
        iid, ops, a = ins.id, ins.operands, ins.address
        cond = ins.cc not in (A.ARM_CC_AL, A.ARM_CC_INVALID)
        R = st.regs

        def setr(op, v):
            R[self.rn(ins, op.reg)] = None if cond else v

        if iid in (I.BL, I.BLX):
            clob = ("r0", "r1", "r2", "r3", "r12", "lr")
            if iid == I.BL and ops and ops[0].type == A.ARM_OP_IMM:
                self.on_call(st, a, f, ops[0].imm)
                clob = self.clobbers(ops[0].imm)
            for r in list(clob) + [k for k in R if isfp(k)]:
                R[r] = None
            return
        if iid in (I.VLDR, I.VSTR):
            # an FP register as one word (s) or two (d): a constant from the pool copied to the stack
            mop = [o for o in ops if o.type == A.ARM_OP_MEM][0]
            ad = self.memaddr(st, ins, mop)
            r = self.rn(ins, ops[0].reg)
            n = 2 if r.startswith("d") else 1
            if iid == I.VLDR:
                v = tuple(self.load(st, vadd(ad, 4 * k) if ad is not None else None, 4) for k in range(n))
                for k in [k for k in R if isfp(k)]:
                    R[k] = None
                R[r] = None if cond else v
            else:
                v = R.get(r) or (None,) * n
                for k in range(n):
                    self.store(st, vadd(ad, 4 * k) if ad is not None else None, v[k], 4, ins, f, cond)
            return
        if iid in LOADS or iid == I.LDRD:
            mop = [o for o in ops if o.type == A.ARM_OP_MEM][0]
            ad = self.memaddr(st, ins, mop)
            regs = [o for o in ops if o.type == A.ARM_OP_REG]
            n = LOADS.get(iid, 4)
            for k, r in enumerate(regs):
                v = self.load(st, vadd(ad, 4 * k) if ad is not None else None, n)
                if mop.mem.base == A.ARM_REG_PC and isinstance(v, int):
                    self.flits[f].add(v)
                if k == 0 and isinstance(ad, int) and GPIO0 <= ad < GPIO0 + 0x400 * NPORT and \
                        (ad - GPIO0) % 0x400 == 0x10:
                    self.on_idr(ins, f, ad, self.rn(ins, r.reg))
                setr(r, v)
            self.writeback(st, ins, mop, ops)
            return
        if iid in STORES or iid == I.STRD:
            mop = [o for o in ops if o.type == A.ARM_OP_MEM][0]
            ad = self.memaddr(st, ins, mop)
            regs = [o for o in ops if o.type == A.ARM_OP_REG]
            for k, r in enumerate(regs):
                self.store(st, vadd(ad, 4 * k) if ad is not None else None,
                           self.opval(st, ins, r), STORES.get(iid, 4), ins, f, cond)
            self.writeback(st, ins, mop, ops)
            return
        if iid in (I.PUSH, I.STMDB, I.STM, I.POP, I.LDM):
            if iid in (I.PUSH, I.POP):
                bname, regs = "sp", ops
            else:
                bname, regs = self.rn(ins, ops[0].reg), ops[1:]
            b, n = R.get(bname), len(regs)
            start = vadd(b, -4 * n) if iid in (I.PUSH, I.STMDB) else b
            for k, r in enumerate(regs):
                ad = vadd(start, 4 * k) if start is not None else None
                if iid in (I.POP, I.LDM):
                    R[self.rn(ins, r.reg)] = None if cond else self.load(st, ad, 4)
                else:
                    self.store(st, ad, self.opval(st, ins, r), 4, ins, f, cond)
            if iid in (I.PUSH, I.POP) or ins.writeback:
                R[bname] = start if iid in (I.PUSH, I.STMDB) else vadd(b, 4 * n)
            return
        if iid == I.MOV and len(ops) == 2:
            return setr(ops[0], self.opval(st, ins, ops[1]))
        if iid == I.MVN and len(ops) == 2:
            v = self.opval(st, ins, ops[1])
            return setr(ops[0], ~v & M if isinstance(v, int) else None)
        if iid == I.MOVW:
            return setr(ops[0], ops[1].imm & 0xFFFF)
        if iid == I.MOVT:
            v = R.get(self.rn(ins, ops[0].reg))
            return setr(ops[0], (v & 0xFFFF) | (ops[1].imm & 0xFFFF) << 16 if isinstance(v, int) else None)
        if iid == I.ADR:
            return setr(ops[0], ((a + 4) & ~3) + ops[1].imm)
        if iid in ALU and len(ops) in (2, 3):
            x, y = (ops[0], ops[1]) if len(ops) == 2 else (ops[1], ops[2])
            return setr(ops[0], binop(ALU[iid], self.opval(st, ins, x), self.opval(st, ins, y)))
        if iid in (I.UXTH, I.UXTB) and len(ops) == 2:
            v = self.opval(st, ins, ops[1])
            return setr(ops[0], v & (0xFFFF if iid == I.UXTH else 0xFF) if isinstance(v, int) else None)
        try:
            w = ins.regs_access()[1]
        except Exception:
            w = []
        for r in w:
            n = self.rn(ins, r)
            if n in GPR:
                R[n] = None
            elif isfp(n):  # an FP write: forget every FP register (d, s and q overlap)
                for k in [k for k in R if isfp(k)]:
                    R[k] = None

    def clobbers(self, t):
        """Caller-saved registers a leaf callee really writes (LTO builds rely on this)."""
        full = ("r0", "r1", "r2", "r3", "r12", "lr")
        if t in self._clob:
            return self._clob[t]
        b = self.body(t, self._starts)
        end = b[-1].address + b[-1].size if b else t
        out = set()
        for i in b:
            if i.id in (I.BL, I.BLX) or (i.id in (I.B, I.CBZ, I.CBNZ) and not t <= i.operands[-1].imm < end) \
                    or i.id in (I.TBB, I.TBH) and False:
                out = set(full)
                break
            if i.id == I.BX and self.rn(i, i.operands[0].reg) != "lr":
                out = set(full)
                break
            try:
                w = i.regs_access()[1]
            except Exception:
                w = []
            out |= {self.rn(i, r) for r in w} & set(full)
        if not b:
            out = set(full)
        self._clob[t] = tuple(sorted(out))
        return self._clob[t]

    # ---- events
    def on_call(self, st, a, f, t):
        kind = self.gfun.get(t)
        if not kind:
            return
        R = st.regs
        ev = {"kind": kind, "site": a, "func": f, "port": port_of(R.get("r0")),
              "port_raw": R.get("r0") if isinstance(R.get("r0"), int) else None}
        if kind == "init":
            p = R.get("r1")
            fld = [self.load(st, vadd(p, 4 * k), 4) if p is not None else None for k in range(5)]
        elif kind == "init-args":
            sp = R.get("sp")
            fld = [R.get("r1"), R.get("r2"), R.get("r3")] + \
                  [self.load(st, vadd(sp, 4 * k), 4) if sp is not None else None for k in range(2)]
        else:
            fld = [R.get("r1"), None, None, None, None]
            if kind == "write":
                ev["level"] = R.get("r2") if isinstance(R.get("r2"), int) else None
        ev["pin"] = fld[0] if isinstance(fld[0], int) else None
        if kind.startswith("init"):
            ev["kind"] = "init"
            for k, nm in enumerate(("mode", "pull", "speed", "af"), 1):
                ev[nm] = fld[k] if isinstance(fld[k], int) else None
        self.events.append(ev)

    def on_idr(self, ins, f, ad, reg):
        """A direct IDR read: its pins from the uses of the loaded register (UBFX,
        TST/AND with a constant, or LSLS to the sign bit), looked for in the next 12
        instructions on the fall-through path, up to an unconditional branch or a write
        to the register. Every use counts, so one read of two pins (two UBFX) gives both;
        a read whose pin it cannot tell is not recorded."""
        a, pin = ins.address + ins.size, 0
        for _ in range(12):
            i = self.ins.get(a)
            if i is None or i.id in (I.BX, I.BL, I.BLX, I.POP) or \
                    (i.id == I.B and i.cc in (A.ARM_CC_AL, A.ARM_CC_INVALID)):
                break
            ops = i.operands
            regs = [self.rn(i, o.reg) for o in ops if o.type == A.ARM_OP_REG]
            imms = [o.imm & M for o in ops if o.type == A.ARM_OP_IMM]
            if reg in regs[1:] or (i.id == I.TST and regs[:1] == [reg]):
                if i.id == I.UBFX and len(imms) == 2:
                    pin |= ((1 << imms[1]) - 1) << imms[0]
                elif i.id in (I.TST, I.AND) and imms:
                    pin |= imms[0]
                elif i.id == I.LSL and imms:
                    pin |= 1 << (31 - imms[0])
                elif i.id == I.LSL and len(ops) == 2 and ops[1].shift.type == A.ARM_SFT_LSL:
                    pin |= 1 << (31 - ops[1].shift.value)
                else:
                    break
            if regs[:1] == [reg] and i.id != I.TST:
                break
            a += i.size
        if pin and pin < 1 << 16:
            self.events.append({"kind": "read", "site": ins.address, "func": f,
                                "port": PORTS[(ad - GPIO0) // 0x400], "port_raw": ad - 0x10, "pin": pin})

    def on_store(self, a, f, ad, v, n):
        if GPIO0 <= ad < GPIO0 + 0x400 * NPORT:
            port, reg = PORTS[(ad - GPIO0) // 0x400], (ad - GPIO0) % 0x400
            if isinstance(v, tuple) and v[0] == "io" and v[1] == ad:
                s, c = v[2], v[3]
            elif isinstance(v, int):
                s, c = v, (~v & M)
            else:
                s = c = None
            if reg == 0x1A and n == 2 and isinstance(v, int):
                reg, s, c = 0x18, v << 16, 0
            self.events.append({"kind": "reg", "site": a, "func": f, "port": port, "reg": reg,
                                "set": s, "clr": c, "full": isinstance(v, int)})
        elif RCC + 0xD4 <= ad <= RCC + 0xF4 and ad - RCC in RCC_EN:
            if isinstance(v, tuple) and v[0] == "io" and v[1] == ad:
                on = v[2]
            elif isinstance(v, int):
                on = v
            else:
                return
            names = [RCC_EN[ad - RCC][b] for b in bits(on, 32) if b in RCC_EN[ad - RCC]]
            if names:
                self.rcc.setdefault(f, []).append((a, names))

    # ---- (port, pin) tables in data
    def find_tables(self):
        tabs, used = [], set()
        n = len(self.img)
        for o in range(0, n - 8, 4):
            if o in used or not port_of(int.from_bytes(self.img[o:o + 4], "little")):
                continue
            best = None
            for stride in (8, 12, 16, 20, 24):
                k = 0
                while o + k * stride + 6 <= n:
                    p = o + k * stride
                    pin = int.from_bytes(self.img[p + 4:p + 6], "little")
                    if not port_of(int.from_bytes(self.img[p:p + 4], "little")) or not pin or pin & (pin - 1):
                        break
                    k += 1
                if k >= 3 and (best is None or k > best[1]):
                    best = (stride, k)
            if best:
                stride, k = best
                ents = []
                for j in range(k):
                    p = o + j * stride
                    ents.append((port_of(int.from_bytes(self.img[p:p + 4], "little")),
                                 bits(int.from_bytes(self.img[p + 4:p + 6], "little"))[0]))
                used.update(range(o, o + k * stride, 4))
                tabs.append({"addr": self.base + o, "stride": stride, "entries": ents})
        return tabs

    # ---- naming
    def symname(self, a):
        k = bisect.bisect_right(self.symaddr, a) - 1
        if k >= 0:
            s, sz, nm = self.syms[k]
            if a < s + max(sz, 2):
                return nm
        return None

    def files(self, f):
        out = set()
        for v in self.flits.get(f, ()):
            s = self.cstring(v)
            if s and re.search(r"\.[ch]$", s):
                out.add(s.replace("\\", "/").split("/")[-1])
        return sorted(out)

    def periph_near(self, f, a, af):
        """Peripheral clocks enabled next to an init call: those between the previous and
        the next init call of the same function (CubeMX enables I2C clocks after the pins,
        the others before), narrowed to the ones the alternate function can carry; failing
        that, the last one enabled before the call."""
        inits = sorted(e["site"] for e in self.events if e["kind"] == "init" and e["func"] == f)
        k = bisect.bisect_left(inits, a)
        lo = inits[k - 1] if k else -1
        hi = inits[k + 1] if k + 1 < len(inits) else 1 << 33
        win, after, before = [], [], None
        for site, names in self.rcc.get(f, ()):
            names = [x for x in names if not x.startswith("GPIO") and x not in NOT_PIN_PERIPH]
            if not names:
                continue
            if lo < site < hi:
                win += names
                after += names if site > a else []
            if site < a:
                before = names
        fit = [x for x in win if af_fits(af, x)] if af is not None else []
        if len(fit) > 1:
            late = [x for x in fit if x in after and x.startswith("I2C")]
            fit = late or [x for x in fit if x not in after] or fit
        return fit or win or before

    def run(self):
        self.disassemble()
        self.find_gpio_funcs()
        self.propagate()
        self.tables = self.find_tables()
        return self.report()

    def report(self):
        pins, unresolved = {}, []

        def pin(port, b):
            return pins.setdefault("P%s%d" % (port, b), {"cfg": [], "set": [], "reset": [], "read": []})

        for ev in self.events:
            f = ev["func"]
            ctx = {"site": "0x%08x" % ev["site"], "func": "0x%08x" % f, "sym": self.symname(ev["site"]),
                   "files": self.files(f)}
            if ev["kind"] == "init":
                af = ev["af"] if (ev["mode"] or 0) & 3 == 2 else None
                per = self.periph_near(f, ev["site"], af)
                c = dict(ctx, mode=mode_str(ev["mode"]), mode_raw=ev["mode"],
                         pull=PULL.get(ev["pull"], "?"), speed=SPEED.get(ev["speed"], "?"),
                         af=ev["af"] if (ev["mode"] or 0) & 3 == 2 else None, rcc=per, via="HAL_GPIO_Init")
                if c["af"] is not None:
                    c["af_periph"] = [p for p in (per or []) if af_fits(c["af"], p)]
                if ev["port"] and ev["pin"]:
                    for b in bits(ev["pin"]):
                        pin(ev["port"], b)["cfg"].append(c)
                else:
                    unresolved.append(dict(c, port=ev["port"], pin=ev["pin"]))
            elif ev["kind"] in ("write", "read", "toggle"):
                if ev["port"] and ev["pin"]:
                    for b in bits(ev["pin"]):
                        lv = ev.get("level")
                        key = {"read": "read", "toggle": "set"}.get(ev["kind"], "set" if lv else "reset")
                        if ev["kind"] == "write" and lv is None:
                            key = "set"
                        pin(ev["port"], b)[key].append(ctx["site"])
                else:
                    unresolved.append(dict(ctx, kind=ev["kind"], port=ev["port"], pin=ev["pin"]))
            elif ev["kind"] == "reg":
                r, s, c = ev["reg"], ev["set"], ev["clr"]
                if r == 0x18 and isinstance(s, int):
                    for b in bits(s):
                        pin(ev["port"], b)["set"].append(ctx["site"])
                    for b in bits(s >> 16):
                        pin(ev["port"], b)["reset"].append(ctx["site"])
                elif r == 0x14 and isinstance(s, int) and not ev["full"]:
                    for b in bits(s):
                        pin(ev["port"], b)["set"].append(ctx["site"])
                    for b in bits(c):
                        pin(ev["port"], b)["reset"].append(ctx["site"])
                elif r == 0x10:
                    pass
                elif r == 0x00 and isinstance(s, int) and not ev["full"]:
                    for b in range(16):
                        if (s | c) >> (2 * b) & 3 == 3:
                            pin(ev["port"], b)["cfg"].append(dict(
                                ctx, mode=mode_str(s >> (2 * b) & 3), mode_raw=s >> (2 * b) & 3,
                                pull="?", speed="?", af=None, rcc=None, via="MODER"))
        # key-scan tables: the mode of an unresolved init in a function that points at the table
        for t in self.tables:
            lo, hi = t["addr"], t["addr"] + t["stride"] * len(t["entries"])
            users = [u for u in unresolved if "mode" in u and any(
                lo - 16 <= v < hi or (isinstance(self.word(v), int) and lo - 16 <= self.word(v) < hi)
                for v in self.flits.get(int(u["func"], 16), ()))]
            blind = [u for u in unresolved if "mode" in u and u["port"] is None and u["pin"] is None]
            if not users and len(blind) == 1:
                users = [dict(blind[0], via_note="only init call with neither port nor pin known")]
            t["users"] = [u["site"] for u in users]
            for port, b in t["entries"]:
                for u in users:
                    pin(port, b)["cfg"].append(dict(u, via="table 0x%08x" % lo))
        return {"base": "0x%08x" % self.base, "instructions": len(self.ins), "functions": len(self.fstarts),
                "gpio_funcs": {"0x%08x" % k: v for k, v in sorted(self.gfun.items())},
                "init_sites": sum(1 for e in self.events if e["kind"] == "init"),
                "pins": dict(sorted(pins.items(), key=lambda kv: (kv[0][1], int(kv[0][2:])))),
                "unresolved": unresolved,
                "tables": [dict(t, addr="0x%08x" % t["addr"]) for t in self.tables]}


def load_image(path, base=None, offset=0):
    d = open(path, "rb").read()
    if d[:4] == b"\x7fELF":
        img, b, ce, syms = parse_elf(d)
        return Image(img, b, ce, syms)
    if base is None:
        sys.exit("a raw image needs --base")
    return Image(d[offset:].rstrip(b"\xff"), base)


def analyse(path, base=None, offset=0):
    return load_image(path, base, offset).run()


def fmt_cfg(c):
    s = "%-9s pull=%-4s speed=%-5s" % (c["mode"], c["pull"], c["speed"])
    if c.get("af") is not None:
        s += " AF%d%s" % (c["af"], "(" + "/".join(c["af_periph"]) + ")" if c.get("af_periph") else "")
    return s


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("image")
    ap.add_argument("--base", type=lambda s: int(s, 0))
    ap.add_argument("--offset", type=lambda s: int(s, 0), default=0)
    ap.add_argument("--json")
    a = ap.parse_args()
    r = analyse(a.image, a.base, a.offset)
    if a.json:
        with open(a.json, "w") as fh:
            json.dump(r, fh, indent=1)
    print("base %s: %d instructions, %d functions, GPIO functions %s, %d init sites, %d unresolved"
          % (r["base"], r["instructions"], r["functions"], r["gpio_funcs"], r["init_sites"], len(r["unresolved"])))
    for name, p in r["pins"].items():
        for c in p["cfg"]:
            print("%-5s %s  %s  %s %s %s" % (name, fmt_cfg(c), c["site"], c["sym"] or c["func"],
                                            ",".join(c["files"]), c["via"]))
        if p["set"] or p["reset"] or p["read"]:
            print("%-5s levels: set %s reset %s read %s" % (name, " ".join(p["set"][:4]) or "-",
                                                             " ".join(p["reset"][:4]) or "-", " ".join(p["read"][:4]) or "-"))
    print("%d pins, %d with a setup, %d tables" % (len(r["pins"]), sum(1 for p in r["pins"].values() if p["cfg"]),
                                                   len(r["tables"])))


if __name__ == "__main__":
    main()
