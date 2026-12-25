# SPDX-License-Identifier: GPL-3.0-or-later
"""The real fldigi under Xvfb, its sound the files feed.so hands it, driven over XML-RPC."""
import glob, os, shutil, socket, subprocess, time, xmlrpc.client
socket.setdefaulttimeout(3600)      # longer than a merge check holds the container
class Fldigi:
    def __init__(self, home, port, cfg=None):
        self.home, self.ctl = home, home + "/ctl"; shutil.rmtree(home, ignore_errors=True); os.makedirs(self.ctl)
        d = {"AUDIOIO": 2, "MYCALL": "VE9XXX", "CONFIRMEXIT": 0}; d.update(cfg or {})
        os.makedirs(home + "/cfg")
        with open(home + "/cfg/fldigi_def.xml", "w") as f:
            f.write('<?xml version="1.0"?>\n<FLDIGI_DEFS>\n' + "".join("<%s>%s</%s>\n" % (k, v, k) for k, v in d.items()) + "</FLDIGI_DEFS>\n")
        env = dict(os.environ, HOME=home, FEED_CTL=self.ctl); disp = ":%d" % (port % 1000 + 10)
        self.x = subprocess.Popen(["Xvfb", disp, "-screen", "0", "1024x768x24", "-fbdir", home, "-nolisten", "tcp"], stderr=subprocess.DEVNULL)
        time.sleep(1); env["DISPLAY"] = disp; env["LD_PRELOAD"] = os.environ.get("FEED_SO", "/w/bin/feed-step.so")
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
    def there(self, n): return os.path.exists(self.ctl + "/" + n)
    def put(self, n, s="yes"):
        with open(self.ctl + "/%s.t" % n, "w") as f: f.write(s + "\n")
        os.rename(self.ctl + "/%s.t" % n, self.ctl + "/" + n)
    def until(self, ok, what, limit=600):
        k = 0                       # waits counted, not a clock: a held container loses one
        while not ok():
            time.sleep(0.01); k += 1
            if self.p.poll() is not None: raise SystemExit("fldigi crashed: see its log")
            if k > 100 * limit: raise SystemExit("fldigi: %s took over %d s" % (what, limit))
    def mode(self, name, carrier):
        """A new modem (fldigi deletes the old one), which has heard nothing yet and hears nothing until rx() or tx()."""
        if self.there("gated"): self.put("disarm"); self.until(lambda: not self.there("gated"), "letting go")
        if self.there("flowing"): os.unlink(self.ctl + "/flowing")
        self.r.modem.set_by_name("NULL"); self.until(lambda: self.there("flowing") and self.r.modem.get_name() == "NULL", "NULL")
        self.put("arm"); self.r.modem.set_by_name(name); self.until(lambda: self.there("gated"), "mode " + name)
        if self.r.modem.get_name() != name: raise SystemExit("fldigi refused mode " + name)
        self.last = (name, carrier); self.r.modem.set_carrier(int(carrier)); self.data()
    def data(self):
        b = self.r.rx.get_data(); return b.data if hasattr(b, "data") else b.encode("latin-1", "replace")
    def rx(self, base, limit=1800):
        """Plays base.<rate>.f32; the text printed meanwhile (as shipped: call squelch() to change it)."""
        d = self.ctl + "/done"
        if not self.there("gated"): self.mode(*self.last)
        for n in ("done", "hold"):
            if self.there(n): os.unlink(self.ctl + "/" + n)
        self.data(); self.put("play", base); out = b""; k = 0
        while not os.path.exists(d):
            if self.there("hold"): out += self.data(); os.unlink(self.ctl + "/hold")
            time.sleep(0.01); k += 1
            if self.p.poll() is not None: raise SystemExit("fldigi crashed: see its log")
            if k > 100 * limit: raise SystemExit("fldigi took over %d s on %s" % (limit, base))
        s = open(d).read()
        if s != "ok": raise SystemExit("feed: " + s)
        self.stats = open(self.ctl + "/stats").read().strip(); return out + self.data()
    def tx(self, text, limit=600):
        """Sends text: (rate, float32 samples as bytes' path)."""
        if self.there("gated"): self.put("disarm"); self.until(lambda: not self.there("gated"), "letting go")
        for f in glob.glob(self.ctl + "/tx.*"): os.unlink(f)
        self.r.text.clear_tx(); self.r.text.add_tx(text + "^r"); self.r.main.tx(); k = 0; time.sleep(1)
        while not glob.glob(self.ctl + "/tx.*.f32") or self.r.main.get_trx_status() != "rx":      # a busy computer starts it late
            time.sleep(0.2); k += 1
            if self.p.poll() is not None: raise SystemExit("fldigi crashed: see its log")
            if k > 5 * limit: raise SystemExit("fldigi, sending: over %d s; its state is %s, files %s" % (limit, self.r.main.get_trx_status(), glob.glob(self.ctl + "/tx.*")))
        time.sleep(0.5); f = glob.glob(self.ctl + "/tx.*.f32")[0]
        return int(f.split(".")[-2]), f
    def state(self):
        m = self.r.main
        return dict(squelch=m.get_squelch(), level=m.get_squelch_level(), afc=m.get_afc(), rev=m.get_reverse(), carrier=self.r.modem.get_carrier())
