# try.py against made-up lookup computers on this computer only (127.0.0.0/8)
import importlib.util, io, contextlib, os, socket, threading
sp = importlib.util.spec_from_file_location("t", os.path.join(os.path.dirname(os.path.abspath(__file__)), "try.py")); t = importlib.util.module_from_spec(sp); sp.loader.exec_module(t)
def run(name, port_for, want, n=9, ip=lambda i: True, die_after=None, junk=False):
    socks = [socket.socket(socket.AF_INET, socket.SOCK_DGRAM) for _ in range(n)]
    for i, s in enumerate(socks): s.bind((f"127.0.0.{i + 2}", 0)); s.settimeout(0.2)
    nodes = b"".join(os.urandom(20) + socket.inet_aton(s.getsockname()[0]) + s.getsockname()[1].to_bytes(2, "big") for s in socks[1:])
    stop, count, sent = threading.Event(), [0] * n, [0]
    def serve(i, s):
        while not stop.is_set():
            try: b, a = s.recvfrom(2048)
            except OSError: continue
            m, _ = t.dec(b); count[i] += 1; sent[0] += len(b)
            if die_after is not None and count[i] > die_after: continue
            if junk:
                for j in (b"", b"d", b"i9", b"99999999999:x", b"l" * 900, os.urandom(300), t.enc({b"t": b"zzzz", b"y": b"r", b"ip": b"123456"})): s.sendto(j, a)
            r = {b"t": m[b"t"], b"y": b"r", b"r": {b"id": os.urandom(20), b"nodes": nodes}}
            if ip(i): r[b"ip"] = b"\x05\x06\x07\x08" + port_for(i, count[i]).to_bytes(2, "big")
            s.sendto(t.enc(r), a)
    th = [threading.Thread(target=serve, args=(i, s), daemon=True) for i, s in enumerate(socks)]
    [x.start() for x in th]
    out = io.StringIO()
    with contextlib.redirect_stdout(out): t.main([socks[0].getsockname()], wait=1, lab=True)
    stop.set(); [x.join() for x in th]; [s.close() for s in socks]
    o = out.getvalue(); res = [l for l in o.split("\n") if l.startswith("RESULT")][0]
    print("ok  " if want in res and "127." not in o and "5.6.7.8" not in o else "FAIL", name, "|", res[:70], "| most asked", max(count), "| sent", sent[0], "B")
run("one port kept", lambda i, c: 4000, "good. This")
run("a port for each place", lambda i, c: 4000 + i, "changes")
run("port changes after a minute", lambda i, c: 4000 if c < 2 else 5000, "changes")
run("nobody the second time", lambda i, c: 4000, "probably good", die_after=1)
run("nobody says our port", lambda i, c: 4000, "not known", ip=lambda i: False)
run("one in five says our port, 40 computers", lambda i, c: 4000, "good. This", n=41, ip=lambda i: i % 5 == 2)
run("blocked", lambda i, c: 4000, "not known", die_after=0)
run("rubbish in between", lambda i, c: 4000, "good. This", junk=True)
