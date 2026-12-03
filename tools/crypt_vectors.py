#!/usr/bin/env python3
"""Write firmware/test/vectors/crypt.json: the vectors test_crypt (and a
later web test) checks the cipher and key derivation against.

RFC 8439's ChaCha20, Poly1305 and AEAD vectors are the RFC's own bytes.
SHA-512 (FIPS 180-4 examples), HMAC-SHA-512 (RFC 4231 inputs), PBKDF2 and
HKDF over SHA-512 and the key scheme (docs/hop-crypt-design.md §2) are
computed here with hashlib and hmac. One JSON object a line, all bytes in
hex, so the C test reads it a line at a time.

Usage: tools/crypt_vectors.py [OUT]
"""
import hashlib
import hmac
import json
import sys

OUT = sys.argv[1] if len(sys.argv) > 1 else "firmware/test/vectors/crypt.json"
ITER = 200000
SALT_PREFIX = b"pmr171-hc1/"
LABELS = ["voice", "data", "link", "hop", "rendezvous", "id"]


def h(b):
    return b.hex()


def unhex(s):
    return bytes.fromhex("".join(s.split()))


def hkdf(ikm, salt, info, length):
    if not salt:
        salt = bytes(64)
    prk = hmac.new(salt, ikm, hashlib.sha512).digest()
    out, t, i = b"", b"", 1
    while len(out) < length:
        t = hmac.new(prk, t + info + bytes([i]), hashlib.sha512).digest()
        out += t
        i += 1
    return out[:length]


SUNSCREEN = (b"Ladies and Gentlemen of the class of '99: If I could offer you "
             b"only one tip for the future, sunscreen would be it.")
vec = []

# SHA-512, FIPS 180-4 examples (and the empty message)
SHA = [
    (b"abc", "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a"
             "2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f"),
    (b"abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmnhijklmnoijklmnop"
     b"jklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu",
     "8e959b75dae313da8cf4f72814fc143f8f7779c6eb9f7fa17299aeadb6889018"
     "501d289e4900f7e4331b99dec4b5433ac7d329eeb6dd26545e96e55b874be909"),
    (b"", None),
]
for msg, known in SHA:
    d = hashlib.sha512(msg).hexdigest()
    assert known is None or d == known, ("FIPS 180-4 mismatch", msg)
    vec.append({"kind": "sha512", "msg": h(msg), "out": d})

# HMAC-SHA-512, RFC 4231 test cases 1-7 (case 5 is truncated to 128 bits)
HM = [
    (b"\x0b" * 20, b"Hi There", 64),
    (b"Jefe", b"what do ya want for nothing?", 64),
    (b"\xaa" * 20, b"\xdd" * 50, 64),
    (bytes(range(1, 26)), b"\xcd" * 50, 64),
    (b"\x0c" * 20, b"Test With Truncation", 16),
    (b"\xaa" * 131, b"Test Using Larger Than Block-Size Key - Hash Key First", 64),
    (b"\xaa" * 131, b"This is a test using a larger than block-size key and a larger "
     b"than block-size data. The key needs to be hashed before being used by "
     b"the HMAC algorithm.", 64),
]
for i, (k, m, n) in enumerate(HM):
    d = hmac.new(k, m, hashlib.sha512).digest()[:n]
    if i == 0:
        assert h(d) == ("87aa7cdea5ef619d4ff0b4241a1d6cb02379f4e2ce4ec2787ad0b305"
                        "45e17cdedaa833b7d6b8a702038b274eaea3f4e4be9d914eeb61f170"
                        "2e696c203a126854"), "RFC 4231 case 1 mismatch"
    vec.append({"kind": "hmac", "key": h(k), "msg": h(m), "out": h(d)})

# PBKDF2-HMAC-SHA-512 (RFC 6070's inputs, other lengths)
PB = [
    (b"password", b"salt", 1, 64),
    (b"password", b"salt", 2, 64),
    (b"password", b"salt", 4096, 64),
    (b"passwordPASSWORDpassword", b"saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, 100),
    (b"pass\0word", b"sa\0lt", 4096, 16),
    (b"x", b"", 3, 32),
]
for p, s, c, n in PB:
    d = hashlib.pbkdf2_hmac("sha512", p, s, c, n)
    vec.append({"kind": "pbkdf2", "pass": h(p), "salt": h(s), "iter": c, "out": h(d)})

# HKDF-SHA-512 (RFC 5869's test case inputs, run over SHA-512)
HK = [
    (b"\x0b" * 22, bytes(range(13)), bytes(range(0xf0, 0xfa)), 42),
    (bytes(range(80)), bytes(range(0x60, 0xb0)), bytes(range(0xb0, 0x100)), 82),
    (b"\x0b" * 22, b"", b"", 42),
    (b"\x0b" * 22, b"", b"id", 200),
]
for ikm, s, info, n in HK:
    vec.append({"kind": "hkdf", "ikm": h(ikm), "salt": h(s), "info": h(info),
                "out": h(hkdf(ikm, s, info, n))})

# RFC 8439: ChaCha20 block (2.3.2), Poly1305 key generation (2.6.2),
# encryption (2.4.2), Poly1305 (2.5.2), AEAD (2.8.2)
K0 = bytes(range(32))
K8 = bytes(range(0x80, 0xa0))
vec.append({"kind": "chacha20", "key": h(K0), "nonce": "000000090000004a00000000",
            "ctr": 1, "in": h(bytes(64)), "out": h(unhex("""
    10f1e7e4d13b5915500fdd1fa32071c4c7d1f4c733c068030422aa9ac3d46c4e
    d2826446079faa0914c2d705d98b02a2b5129cd1de164eb9cbd083e8a2503c4e"""))})
vec.append({"kind": "chacha20", "key": h(K8), "nonce": "000000000001020304050607",
            "ctr": 0, "in": h(bytes(32)), "out": h(unhex("""
    8ad5a08b905f81cc815040274ab29471a833b637e3fd0da508dbb8e2fdd1a646"""))})
vec.append({"kind": "chacha20", "key": h(K0), "nonce": "000000000000004a00000000",
            "ctr": 1, "in": h(SUNSCREEN), "out": h(unhex("""
    6e2e359a2568f98041ba0728dd0d6981e97e7aec1d4360c20a27afccfd9fae0b
    f91b65c5524733ab8f593dabcd62b3571639d624e65152ab8f530c359f0861d8
    07ca0dbf500d6a6156a38e088a22b65e52bc514d16ccf806818ce91ab7793736
    5af90bbf74a35be6b40b8eedf2785e42874d"""))})
vec.append({"kind": "poly1305",
            "key": "85d6be7857556d337f4452fe42d506a80103808afb0db2fd4abff6af4149f51b",
            "msg": h(b"Cryptographic Forum Research Group"),
            "tag": "a8061dc1305136c6c22b8baf0c0127a9"})
vec.append({"kind": "aead", "key": h(K8), "nonce": "070000004041424344454647",
            "ad": "50515253c0c1c2c3c4c5c6c7", "pt": h(SUNSCREEN), "ct": h(unhex("""
    d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d6
    3dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b36
    92ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc
    3ff4def08e4b7a9de576d26586cec64b6116""")),
            "tag": "1ae10b594f09e26a7e902ecbd0600691"})

# The key scheme: master, sub-keys by label, key id
for pw, net in [(b"correct horse battery staple", b"NET1"),
                (b"tuba olive march quiet ember", b"")]:
    master = hashlib.pbkdf2_hmac("sha512", pw, SALT_PREFIX + net, ITER, 32)
    v = {"kind": "master", "pass": h(pw), "net": h(net), "master": h(master)}
    for lab in LABELS:
        v[lab] = h(hkdf(master, b"", lab.encode(), 32))
    v["key_id"] = v["id"][:4].upper()
    vec.append(v)

with open(OUT, "w") as f:
    f.write('{"format": "pmr171 crypt vectors 1", "vectors": [\n')
    f.write(",\n".join(json.dumps(v) for v in vec))
    f.write("\n]}\n")
print(f"{len(vec)} vectors to {OUT}")
