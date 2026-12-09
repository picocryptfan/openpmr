#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/dmrboot.py, made-up blocks only: random bytes made here, their hashes worked out here
and passed in. Run: python3 -I tools/test-dmrboot.py"""
import hashlib
import os
import random
import runpy
import struct
import sys
import threading

M = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "dmrboot.py"))
find, weak, derive, frame, crc16 = M["find"], M["weak"], M["derive"], M["frame"], M["crc16"]
LEN = M["LEN"]
rng = random.Random(171)
fails = 0


def check(cond, what):
    global fails
    if not cond:
        fails += 1
        print("FAIL:", what)


def forms_for(block0, changes):
    """a forms table for a made-up form 0 and a form 3 with its two bytes set to changes"""
    b3 = bytearray(block0)
    b3[0x34C], b3[0x352] = changes
    t = {0: (hashlib.sha256(block0).hexdigest(), weak(block0), ()),
         3: (hashlib.sha256(bytes(b3)).hexdigest(), weak(bytes(b3)), (0x34C, 0x352))}
    return t, bytes(b3)


def noise(n):
    return bytes(rng.getrandbits(8) for _ in range(n))


block0 = noise(LEN)
changes = (block0[0x34C] ^ 0x5A, block0[0x352] ^ 0xA5)
forms, block3 = forms_for(block0, changes)

# the CRC of docs/protocol.md §1
check(crc16(b"123456789") == 0x29B1, "crc16 check value")
# the rolling sum agrees with weak() at each window
data = noise(3000)
check(find(data + block0, forms)[0][0] == 3000, "form 0 after 3000 bytes")
# each form, at any offset: 0, odd, the very end
for off in (0, 1, 777, 4093):
    f = noise(off) + block0 + noise(rng.choice((0, 5, 300)))
    r = find(f, forms)
    check(r.get(0) == (off, block0), "form 0 at %d" % off)
    check(r.get(3) == (off, block3), "form 3 derived at %d" % off)
# form 3 held as is, with no form 0 in the file
r = find(noise(99) + block3 + noise(10), forms)
check(r.get(3) == (99, block3) and 0 not in r, "form 3 as is")
# nothing in a file without it: random bytes, a block one byte off, a short file
check(find(noise(20000), forms) == {}, "nothing in noise")
near = bytearray(block0)
near[1000] ^= 1
check(find(noise(50) + bytes(near) + noise(50), forms) == {}, "nothing for a block one byte off")
check(find(block0[:LEN - 1], forms) == {}, "nothing in a short file")
# derive finds the values, or None when no two bytes give the hash
check(derive(block0, bytes.fromhex(forms[3][0]), (0x34C, 0x352)) == block3, "derive form 3")
check(derive(bytes(near), bytes.fromhex(forms[3][0]), (0x34C, 0x352)) is None, "derive refuses another base")
# the payloads and the state parse
p = M["begin_payload"](3, block3)
check(len(p) == 35 and p[0] == 3 and struct.unpack_from("<H", p, 1)[0] == LEN and p[3:] == hashlib.sha256(block3).digest(), "BEGIN payload")
check(M["chunk_payload"](512, b"ab") == b"\x00\x02ab", "CHUNK payload")
s = M["state_parse"](bytes([0, 0xFF, 0, 8, 4, 3, 0, 1, 0]))
check(s["result"] == 0 and s["next"] == 2048 and s["stored"] == [True, False, True, False] and s["hash_ok"] == [True, False, False, False], "STATE parse")
try:
    M["state_parse"](bytes([0, 0xFF, 0, 8, 4, 3]))
    check(False, "a short STATE is refused")
except ValueError:
    pass


# --send over a pty, a made-up radio answering each message
def fake_radio(fd, got):
    port = M["Port"].__new__(M["Port"])
    port.fd, port.buf, port.seq = fd, b"", 0
    want = set(range(256))
    held = bytearray()
    while True:
        try:
            t, p = port.wait(want, 10)
        except (TimeoutError, OSError):
            return
        got.append(t)
        if t == 0x01:
            port.send(0x02, struct.pack("<BBHBBIB", 1, 6, 1024, 0, 0, 1 << 30, 0))
        elif t == 0x10:
            port.send(0x11, b"\x01\x00")
            port.send(0x11, b"\x02\x00")
        elif t == 0xC0:
            held = bytearray()
            port.send(0xC3, bytes([0, p[0], 0, 0, 4, 0, 0, 0, 0]))
        elif t == 0xC1:
            held += p[2:]
            port.send(0xC3, bytes([0, 0, len(held) & 0xFF, len(held) >> 8, 4, 0, 0, 0, 0]))
        elif t == 0xC2:
            got.append(bytes(held))
            port.send(0xC3, bytes([0, 0xFF, 0, 8, 4, 3, 0, 0, 3]))
        elif t == 0xC3:
            port.send(0xC3, bytes([0, 0xFF, 0, 8, 4, 3, 0, 0, 3]))
        elif t == 0x03:
            return


master, slave = os.openpty()
got = []
th = threading.Thread(target=fake_radio, args=(master, got), daemon=True)
th.start()
rc = M["send"](os.ttyname(slave), {0: block0, 3: block3})
th.join(5)
check(rc == 0, "send returns 0")
check(got.count(0xC1) == 2 * LEN // M["CHUNK"] and block0 in got and block3 in got and got[-1] == 0x03, "send: both forms whole, then BYE")
os.close(master)
os.close(slave)

print("dmrboot: %s" % ("all passed" if not fails else "%d failed" % fails))
sys.exit(1 if fails else 0)
