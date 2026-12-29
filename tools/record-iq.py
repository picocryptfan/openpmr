#!/usr/bin/env python3
"""Records the receiver's I/Q over the USB cable (stream 7, docs/protocol.md section 4). Receive only: it says hello
without asking for control, asks for the stream, keeps what comes, and asks for nothing else.

    python3 tools/record-iq.py /dev/ttyACM0 60 band.cf32      (the port, seconds, the file)
    python3 tools/record-iq.py --check                        (no radio: made-up frames through the same reader)

band.cf32 holds I and Q as 32-bit floats, -1 to 1, 48 000 pairs a second (GNU Radio, SDR++ and inspectrum read it);
band.cf32.json beside it the middle's frequency, and what was lost. A lost frame is 224 pairs of zeros, so time stays
right, but for the time the radio itself sends: that isn't counted, and shows as one lost frame. Only the first frequency is kept: a dial turned while it records ends the recording. The file is what was on the
air: it stays on your computer and is never committed."""
import array, binascii, importlib.util, io, json, pathlib, struct, sys, time

RATE, BLOCKS, BLOCK = 48000, 7, 32
FRAME, BODY, CAP2_IQ = BLOCKS * BLOCK, 8 + BLOCKS * BLOCK * 4, 1 << 9
IQ, STREAM = 0xDC, 7


def frames(raw):
    """Every good IQ frame in the bytes as (counter, centre, body), and how many bad checksums stood between."""
    out, bad, i = [], 0, 0
    while (i := raw.find(b"\xc3\x5a", i)) >= 0 and i + 8 <= len(raw):
        n = raw[i + 2] | raw[i + 3] << 8
        end = i + 8 + n
        if n > 1024 or end > len(raw):
            i += 1
            continue
        if binascii.crc_hqx(raw[i + 2:end - 2], 0xFFFF) != (raw[end - 2] | raw[end - 1] << 8):
            bad += 1
            i += 1
            continue
        if raw[i + 4] == IQ and n == 8 + BODY:
            counter, form, _, centre = struct.unpack_from("<HBBI", raw, i + 6)
            if form == 1:
                out.append((counter, centre, raw[i + 14:end - 2]))
        i = end
    return out, bad


def samples(got):
    """The frames as floats, -1 to 1, lost ones as zeros; the middle; the frames lost."""
    pcm, lost, centre, last = array.array("f"), 0, got[0][1], None
    for counter, mid, body in got:
        if mid != centre:
            break
        gap = 0 if last is None else (counter - last - 1) & 0xFFFF
        lost += gap
        pcm.extend([0.0] * (gap * FRAME * 2))
        s = struct.unpack_from("<%dh" % (FRAME * 2), body, 8)
        for b in range(BLOCKS):
            by = 1.0 / (32768 << body[b])
            pcm.extend(v * by for v in s[b * BLOCK * 2:(b + 1) * BLOCK * 2])
        last = counter
    return pcm, centre, lost


def check():
    def frame(counter, shift, level, centre=14062000):
        body = bytes([shift] * BLOCKS + [0]) + struct.pack("<hh", level, -level) * FRAME
        p = struct.pack("<HBH", 8 + BODY, IQ, 0)[:4] + struct.pack("<HBBI", counter, 1, 0, centre) + body
        return b"\xc3\x5a" + p + struct.pack("<H", binascii.crc_hqx(p, 0xFFFF))
    broken = bytearray(frame(2, 0, 5)); broken[100] ^= 1
    raw = b"\xc3\x5a\xff\xff junk" + frame(65535, 8, 16384) + frame(0, 0, 16384) + bytes(broken) + frame(3, 1, 16384) + frame(4, 0, 1, 7000000) + b"\xc3"
    got, bad = frames(raw)
    pcm, centre, lost = samples(got)
    want = [(0, 0.5 / 256), (1, 0.5), (2, 0.0), (3, 0.0), (4, 0.25)]
    assert [g[0] for g in got] == [65535, 0, 3, 4] and bad >= 1, "the frames"
    assert centre == 14062000 and lost == 2 and len(pcm) == 5 * FRAME * 2, "the middle, the lost, the length"
    assert all(abs(pcm[k * FRAME * 2] - v) < 1e-7 and abs(pcm[k * FRAME * 2 + 1] + v) < 1e-7 for k, v in want), "the scale"
    print("record-iq: the check passed")


def record(rx, port, secs):
    """The bytes of `secs` seconds of the stream from the port; ends the program where the radio hasn't got it."""
    link = rx.Link(port, io.StringIO())
    if not rx.hello(link, control=False).get("caps2", 0) & CAP2_IQ:
        sys.exit("this radio's firmware doesn't list the I/Q (second capability word, bit 9): nothing was asked for")
    told = link.request(rx.T.SUBSCRIBE, struct.pack("<BBH", STREAM, 1, 0), {rx.T.SUBSCRIBED})
    if not told[1]:
        sys.exit("this link doesn't carry the I/Q: only the USB cable does")
    raw, ping, end = bytearray(), time.monotonic(), time.monotonic() + secs
    try:
        while time.monotonic() < end:
            raw += port.read(0.1)                          # read now, taken apart after: Python must not hold the cable up
            if time.monotonic() - ping > 2:                # the radio closes a session silent for 5 s
                link.send(rx.T.PING, struct.pack("<I", link.seq))
                ping = time.monotonic()
    finally:
        link.send(rx.T.SUBSCRIBE, struct.pack("<BBH", STREAM, 0, 0))
    return raw


def main():
    if sys.argv[1:] == ["--check"]:
        return check()
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    path = pathlib.Path(__file__).resolve().parent / "rx-trial.py"
    spec = importlib.util.spec_from_file_location("rx_trial", path)
    rx = importlib.util.module_from_spec(spec)
    sys.modules["rx_trial"] = rx
    spec.loader.exec_module(rx)
    port, secs, out = rx.Port(sys.argv[1]), float(sys.argv[2]), pathlib.Path(sys.argv[3])
    raw = record(rx, port, secs)
    got, bad = frames(raw)
    if not got:
        sys.exit("the radio took the request and no I/Q came: is it sending?")
    pcm, centre, lost = samples(got)
    out.write_bytes(pcm.tobytes())
    top = max(max(pcm), -min(pcm))
    info = dict(rate=RATE, centre_hz=centre, seconds=round(len(pcm) / 2 / RATE, 2), frames=len(got), lost=lost, bad_checksums=bad,
                bytes_a_second=round(len(raw) / secs), strongest=round(top, 6), least_shift=min(b for _, _, body in got for b in body[:BLOCKS]))
    pathlib.Path(str(out) + ".json").write_text(json.dumps(info))
    print(json.dumps(info))


if __name__ == "__main__":
    main()
