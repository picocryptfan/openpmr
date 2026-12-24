"""The real fldigi under Xvfb, its sound the files feed.so hands it, driven over XML-RPC."""
import glob, os, shutil, subprocess, time, xmlrpc.client
class Fldigi:
    def __init__(self, home, port, cfg=None):
        self.home, self.ctl = home, home + "/ctl"; shutil.rmtree(home, ignore_errors=True); os.makedirs(self.ctl)
        d = {"AUDIOIO": 2, "MYCALL": "VE9XXX", "CONFIRMEXIT": 0}; d.update(cfg or {})
        os.makedirs(home + "/cfg")
        with open(home + "/cfg/fldigi_def.xml", "w") as f:
            f.write('<?xml version="1.0"?>\n<FLDIGI_DEFS>\n' + "".join("<%s>%s</%s>\n" % (k, v, k) for k, v in d.items()) + "</FLDIGI_DEFS>\n")
        env = dict(os.environ, HOME=home, FEED_CTL=self.ctl); disp = ":%d" % (port % 1000 + 10)
        self.x = subprocess.Popen(["Xvfb", disp, "-screen", "0", "1024x768x24", "-nolisten", "tcp"], stderr=subprocess.DEVNULL)
        time.sleep(1); env["DISPLAY"] = disp; env["LD_PRELOAD"] = "/w/bin/feed.so"
        self.log = open(home + "/log", "w")
        self.p = subprocess.Popen(["fldigi", "--config-dir", home + "/cfg", "--home-dir", home, "--xmlrpc-server-port", str(port)], env=env, stdout=self.log, stderr=self.log)
        self.r = xmlrpc.client.ServerProxy("http://127.0.0.1:%d/RPC2" % port, allow_none=True)
        for _ in range(720):
            try: self.version = self.r.fldigi.version(); break
            except Exception: time.sleep(0.25)
            if self.p.poll() is not None: raise SystemExit("fldigi ended: see " + home + "/log")
        else: raise SystemExit("fldigi never answered")
        time.sleep(1)
    def close(self):
        self.p.kill(); self.x.kill(); self.p.wait(); self.x.wait()
    def mode(self, name, carrier):
        self.r.modem.set_by_name("NULL"); time.sleep(0.3); self.r.modem.set_by_name(name); time.sleep(0.5)
        if self.r.modem.get_name() != name: raise SystemExit("fldigi refused mode " + name)
        self.r.modem.set_carrier(int(carrier)); time.sleep(0.2); self.data()
    def data(self):
        b = self.r.rx.get_data(); return b.data if hasattr(b, "data") else b.encode("latin-1", "replace")
    def rx(self, base, limit=86400):
        """Plays base.<rate>.f32; the text printed meanwhile (as shipped: call squelch() to change it)."""
        d = self.ctl + "/done"
        if os.path.exists(d): os.unlink(d)
        self.data()
        with open(self.ctl + "/play.t", "w") as f: f.write(base + "\n")
        os.rename(self.ctl + "/play.t", self.ctl + "/play"); out = b""; t = time.time()
        while not os.path.exists(d):
            time.sleep(0.1); out += self.data()
            if self.p.poll() is not None: raise SystemExit("fldigi crashed: see its log")
            if time.time() - t > limit: raise SystemExit("fldigi took over %d s on %s" % (limit, base))
        s = open(d).read()
        if s != "ok": raise SystemExit("feed: " + s)
        quiet = 0
        while quiet < 4:
            time.sleep(0.15); b = self.data(); out += b; quiet = 0 if b else quiet + 1
        return out
    def tx(self, text, limit=900):
        """Sends text: (rate, float32 samples as bytes' path)."""
        for f in glob.glob(self.ctl + "/tx.*"): os.unlink(f)
        self.r.text.clear_tx(); self.r.text.add_tx(text + "^r"); self.r.main.tx(); t = time.time(); time.sleep(1)
        while self.r.main.get_trx_status() != "rx":
            time.sleep(0.2)
            if time.time() - t > limit: raise SystemExit("fldigi never stopped sending")
        time.sleep(0.5); f = glob.glob(self.ctl + "/tx.*.f32")[0]
        return int(f.split(".")[-2]), f
    def state(self):
        m = self.r.main
        return dict(squelch=m.get_squelch(), level=m.get_squelch_level(), afc=m.get_afc(), rev=m.get_reverse(), carrier=self.r.modem.get_carrier())
