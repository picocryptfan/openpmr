"""verify.py: fldigi with its drawing (FEED_DRAW=1) and without gives the same text on the same files."""
import os, time, sig, fld
t = sig.text(250, 1); os.makedirs("/w/run", exist_ok=True); first = {}
for b, x, s in (("va", sig.cw(t, 20), 3), ("vb", sig.psk31(t), -11), ("vc", sig.rtty(t), -3)): sig.write("/w/run/" + b, sig.audio(x, 0.5, s, 3), 8000)
for name, draw in (("drawn", 1), ("not drawn", 0), ("drawn again", 1)):
    os.environ.pop("FEED_DRAW", None)
    if draw: os.environ["FEED_DRAW"] = "1"
    F = fld.Fldigi("/w/run/v", 7460)
    for m, c, b in (("CW", 750, "va"), ("BPSK31", 500, "vb"), ("RTTY", 1000, "vc")):
        for sq in (True, False):
            F.mode(m, c); F.r.main.set_squelch(sq); k = time.time(); o = F.rx("/w/run/" + b); f = first.setdefault((m, sq), o)
            print("%-11s %-6s squelch %d: %4d bytes, %.0f s, %s" % (name, m, sq, len(o), time.time() - k, "same" if o == f else "NOT the same"), flush=True)
    F.close()
