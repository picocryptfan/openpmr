#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""dmrboot: finds the DMR module's 2048-byte boot block in your own vendor file by its SHA-256, and with
--send sends it to the radio over the open protocol (docs/dmr-design.md, The parts item 3).

The block is the vendor's code: this tool holds only its hashes, reads your file and writes nothing to
disk. Run it as `python3 -I tools/dmrboot.py FILE [--send PORT] [--form N]`.

Forms (docs/dmr-design.md, the boot forms table): form 0 is the block as stored; form 3 is form 0 with
the bytes at 0x34C and 0x352 changed. A window whose hash is a form's is that form as it is; for form 3
the tool also tries every value of its two changed bytes on each form-0 window (65,536 hashes).

Messages (oproto 0xC0-0xC3, docs/protocol.md): DMRBOOT_BEGIN u8 form, u16 length, 32-byte SHA-256;
DMRBOOT_CHUNK u16 offset, data; DMRBOOT_END empty; DMRBOOT_STATE empty to ask, from the radio u8
result, u8 form receiving (0xFF none), u16 next offset, u8 n, n bytes of flags (bit 0 stored, bit 1
its hash checks). Every BEGIN, CHUNK, END and STATE is answered with DMRBOOT_STATE.
"""
import argparse
import hashlib
import os
import select
import struct
import sys
import time

LEN = 2048
WEAK0, WEAK3 = 0xDA1C6175, 0x87D660F6   # weak() of forms 0 and 3
FORMS = {   # form: (SHA-256 of the 2048 bytes sent, their rolling sum (weak()), offsets the form changes)
    0: ("743515b9f7cd90737c1fff29b652b7558bc5a56487ec38df4fdea8877e7a619a", WEAK0, ()),
    3: ("5348d6ac5afe87b7bb4143e7d941cfe6d0ed65821b6980a0376d304621bd29ff", WEAK3, (0x34C, 0x352)),
}
BASE = 0                                    # the form the others are changed from

T_HELLO, T_HELLO_ACK, T_BYE, T_ERROR, T_CONTROL, T_ACCESS = 0x01, 0x02, 0x03, 0x06, 0x10, 0x11
T_BEGIN, T_CHUNK, T_END, T_STATE = 0xC0, 0xC1, 0xC2, 0xC3
CAP_DMRBOOT = 1 << 30   # HELLO_ACK's capability bit for the four (docs/protocol.md)
CHUNK = 512
RESULTS = ["ok", "unknown form", "wrong length", "wrong SHA-256", "chunk out of order", "no transfer begun",
           "store failed", "busy (transmitting)", "bad message"]


def weak(block: bytes) -> int:
    """rsync's rolling sum: a = the bytes' sum, b = each byte times its distance from the end, each mod
    2^16; b << 16 | a. Only a candidate window's SHA-256 is worked out."""
    a = sum(block) & 0xFFFF
    b = sum((len(block) - i) * x for i, x in enumerate(block)) & 0xFFFF
    return b << 16 | a


def find(data: bytes, forms: dict = FORMS, length: int = LEN) -> dict:
    """form -> (offset, block) for each form found; the first window wins. A window whose rolling sum is
    a form's is hashed. Forms with changed bytes are also tried on each base-form window, every value of
    up to two changed bytes."""
    want = {bytes.fromhex(h): f for f, (h, _, _) in forms.items()}
    weaks = {w for _, w, _ in forms.values()}
    found = {}
    if len(data) >= length:
        a = sum(data[:length]) & 0xFFFF
        b = sum((length - i) * x for i, x in enumerate(data[:length])) & 0xFFFF
        for i in range(len(data) - length + 1):
            if i:
                out, new = data[i - 1], data[i + length - 1]
                a = (a - out + new) & 0xFFFF
                b = (b - length * out + a) & 0xFFFF
            if (b << 16 | a) in weaks:
                f = want.get(hashlib.sha256(data[i:i + length]).digest())
                if f is not None and f not in found:
                    found[f] = (i, bytes(data[i:i + length]))
                    if len(found) == len(forms):
                        break
    if BASE in found:
        off, base = found[BASE]
        for f, (h, _, changed) in forms.items():
            if f not in found and 0 < len(changed) <= 2:
                block = derive(base, bytes.fromhex(h), changed)
                if block is not None:
                    found[f] = (off, block)
    return found


def derive(base: bytes, digest: bytes, changed) -> bytes | None:
    """base with the bytes at changed set to the values whose SHA-256 is digest, or None."""
    first = min(changed) & ~63                      # hash the unchanged 64-byte blocks once
    head = hashlib.sha256(base[:first])
    b = bytearray(base[first:])
    rel = [c - first for c in changed]
    for v in range(256 ** len(rel)):
        for k, r in enumerate(rel):
            b[r] = (v >> (8 * k)) & 0xFF
        h = head.copy()
        h.update(b)
        if h.digest() == digest:
            return base[:first] + bytes(b)
    return None


# --- the open protocol, enough of it to send the block ----------------------------------------------------

def crc16(p: bytes) -> int:
    """CRC-16/CCITT-FALSE, as docs/protocol.md §1."""
    c = 0xFFFF
    for x in p:
        c ^= x << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def frame(mtype: int, seq: int, payload: bytes = b"") -> bytes:
    body = struct.pack("<HBB", len(payload), mtype, seq) + payload
    return b"\xC3\x5A" + body + struct.pack("<H", crc16(body))


def begin_payload(form: int, block: bytes) -> bytes:
    return struct.pack("<BH", form, len(block)) + hashlib.sha256(block).digest()


def chunk_payload(offset: int, data: bytes) -> bytes:
    return struct.pack("<H", offset) + data


def state_parse(p: bytes) -> dict:
    if len(p) < 5 or len(p) != 5 + p[4]:
        raise ValueError("DMRBOOT_STATE of %d bytes" % len(p))
    result, form, nxt, n = struct.unpack_from("<BBHB", p)
    return {"result": result, "form": form, "next": nxt,
            "stored": [bool(x & 1) for x in p[5:5 + n]], "hash_ok": [bool(x & 2) for x in p[5:5 + n]]}


class Port:
    """A serial port in raw mode (termios), frames in and out."""

    def __init__(self, path: str):
        import termios
        import tty
        self.fd = os.open(path, os.O_RDWR | os.O_NOCTTY)
        tty.setraw(self.fd)
        a = termios.tcgetattr(self.fd)
        a[4] = a[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, a)
        self.buf = b""
        self.seq = 0

    def send(self, mtype: int, payload: bytes = b"") -> int:
        self.seq = (self.seq + 1) & 0xFF
        os.write(self.fd, frame(mtype, self.seq, payload))
        return self.seq

    def wait(self, types, timeout: float) -> tuple:
        """the next frame of one of types, or an ERROR; raises TimeoutError"""
        end = time.monotonic() + timeout
        while True:
            while True:
                i = self.buf.find(b"\xC3\x5A")
                if i < 0 or len(self.buf) - i < 8:
                    break
                n = struct.unpack_from("<H", self.buf, i + 2)[0]
                if n > 1024:
                    self.buf = self.buf[i + 1:]
                    continue
                if len(self.buf) - i < n + 8:
                    break
                fr = self.buf[i:i + n + 8]
                if crc16(fr[2:6 + n]) != struct.unpack_from("<H", fr, 6 + n)[0]:
                    self.buf = self.buf[i + 1:]
                    continue
                self.buf = self.buf[i + n + 8:]
                if fr[4] in types or fr[4] == T_ERROR:
                    return fr[4], fr[6:6 + n]
            left = end - time.monotonic()
            if left <= 0:
                raise TimeoutError("no answer")
            if select.select([self.fd], [], [], left)[0]:
                self.buf += os.read(self.fd, 4096)

    def close(self):
        os.close(self.fd)


def expect_state(port: Port, timeout: float = 5.0) -> dict:
    t, p = port.wait({T_STATE}, timeout)
    if t == T_ERROR:
        raise RuntimeError("the radio answered ERROR %d" % p[0])
    return state_parse(p)


def send(path: str, blocks: dict) -> int:
    port = Port(path)
    try:
        port.send(T_HELLO, struct.pack("<BBHB", 1, 6, 1024, 7) + b"dmrboot")
        t, p = port.wait({T_HELLO_ACK}, 5)
        if t == T_ERROR:
            raise RuntimeError("HELLO refused, ERROR %d" % p[0])
        if len(p) < 10 or not struct.unpack_from("<I", p, 6)[0] & CAP_DMRBOOT:
            raise RuntimeError("this radio's firmware can't store the DMR start-up code: update the radio first")
        port.send(T_CONTROL, b"\x01")
        print("Answer the control prompt on the radio.")
        while True:
            t, p = port.wait({T_ACCESS}, 60)
            if t == T_ERROR or p[0] == 0:
                raise RuntimeError("control refused")
            if p[0] == 2:
                break
        for form, block in sorted(blocks.items()):
            port.send(T_BEGIN, begin_payload(form, block))
            st = expect_state(port)
            for off in range(0, len(block), CHUNK):
                if st["result"]:
                    break
                port.send(T_CHUNK, chunk_payload(off, block[off:off + CHUNK]))
                st = expect_state(port)
            if not st["result"]:
                port.send(T_END)
                st = expect_state(port)
            print("form %d: %s" % (form, RESULTS[st["result"]] if st["result"] < len(RESULTS) else st["result"]))
            if st["result"]:
                return 1
        port.send(T_STATE)
        st = expect_state(port)
        for f, (s, ok) in enumerate(zip(st["stored"], st["hash_ok"])):
            print("radio form %d: %s" % (f, ("stored, hash ok" if ok else "stored, hash wrong") if s else "not stored"))
        port.send(T_BYE)
        return 0
    finally:
        port.close()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description="Find the DMR module's boot block in your vendor file by its SHA-256.")
    ap.add_argument("files", nargs="+", help="your vendor update file or flash backup")
    ap.add_argument("--send", metavar="PORT", help="send the forms found to the radio on this serial port")
    ap.add_argument("--form", type=int, choices=sorted(FORMS), action="append", help="only this form (repeatable)")
    a = ap.parse_args(argv)
    want = {f: FORMS[f] for f in (a.form or FORMS)}
    if a.form and BASE not in want:
        want_find = dict(FORMS)                     # the base form is needed to derive the others
    else:
        want_find = want
    blocks = {}
    for path in a.files:
        with open(path, "rb") as fh:
            data = fh.read()
        found = find(data, want_find)
        for f in sorted(want):
            if f in found:
                print("%s: form %d at offset 0x%X" % (path, f, found[f][0]))
                blocks.setdefault(f, found[f][1])
            else:
                print("%s: form %d not found" % (path, f))
    if len(blocks) != len(want):
        print("Not every form was found: nothing to send." if a.send else "Not every form was found.")
        return 1
    return send(a.send, blocks) if a.send else 0


if __name__ == "__main__":
    sys.exit(main())
