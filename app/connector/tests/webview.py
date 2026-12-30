#!/usr/bin/env python3
"""Our page in a real web view (WebKitGTK 4.1, off screen) from radio-page://, as Dashboard holds it, with the built connector
and a simulated radio behind it. No window comes up.

    python3 webview.py FOLDER [--plain] [--shots DIR]

FOLDER is what pack.sh made. --plain registers the scheme and allows it nothing more, to see what the page needs. --shots
keeps pictures of the Radio and FT8 pages. Ends with the counts; 0 when nothing failed.
"""
import argparse
import json
import mimetypes
import os
import pathlib
import subprocess
import sys
import tempfile
import threading
import time

# An off-screen window has no OpenGL: the web view draws without it.
os.environ.update(WEBKIT_DISABLE_COMPOSITING_MODE="1", WEBKIT_DISABLE_DMABUF_RENDERER="1")
import gi
gi.require_version("Gtk", "3.0")
gi.require_version("WebKit2", "4.1")
from gi.repository import Gio, GLib, Gtk, WebKit2  # noqa: E402

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import sim_radio  # noqa: E402

DOOR = """window.radioPage = { onmessage: null, onback: null, send(d) { window.webkit.messageHandlers.radio.postMessage(JSON.stringify(d)); } };
document.documentElement.dataset.look = 'night'; document.documentElement.dataset.units = 'km ft nm';
window.wrong = []; addEventListener('error', e => window.wrong.push(e.message || ('not loaded: ' + (e.target.src || e.target.href))), true);
addEventListener('unhandledrejection', e => window.wrong.push('rejected: ' + (e.reason && e.reason.message || e.reason)));"""

q = argparse.ArgumentParser()
q.add_argument("folder", type=pathlib.Path)
q.add_argument("--plain", action="store_true")
q.add_argument("--shots", type=pathlib.Path)
q.add_argument("--speaker", action="store_true", help="press Play too: it needs GStreamer's autoaudiosink, and is heard")
a = q.parse_args()
root = (a.folder / "page").resolve()
good, bad = 0, []


def ok(yes, what):
    global good
    print(("  ok     " if yes else "  FAILED ") + what, flush=True)
    good += bool(yes)
    if not yes:
        bad.append(what)


def turn(seconds):
    """Lets the web view run for a while."""
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if not Gtk.main_iteration_do(False) and not Gtk.events_pending():
            time.sleep(0.002)


# ---- the radio and the connector
class Radio:
    """sim_radio.py in a process of its own, so that the web view's work here doesn't hold it up."""

    def __init__(self):
        self.p = subprocess.Popen([sys.executable, sim_radio.__file__], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.port = self.p.stdout.readline().strip()

    def order(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()

    def __getattr__(self, name):
        self.order("show")
        return json.loads(self.p.stdout.readline())[name]


radio = Radio()
radio.order(f"caps {sim_radio.CAPS | 1 << 13 | 1 << 9} {1 << 9}")
radio.order("stores")
keep = tempfile.TemporaryDirectory()
con, asked, press = None, [], 0      # press: Dashboard's count of touches in the page


def start():
    global con
    con = subprocess.Popen([str(a.folder / "openpmr-connector")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    say(type="hello", id=1, speaks=1, program="webview.py", settings={"road": "This computer's cable", "port": radio.port}, folder=keep.name)

    def read(p=con):
        for line in p.stdout:
            m = json.loads(line)
            if m["type"] == "page":
                GLib.idle_add(give, m["data"], priority=GLib.PRIORITY_DEFAULT)     # not after every redraw
    threading.Thread(target=read, daemon=True).start()


def say(**m):
    try:
        con.stdin.write(json.dumps(m) + "\n")
        con.stdin.flush()
    except OSError:
        pass


# ---- the web view
ctx = WebKit2.WebContext.new_ephemeral()


def serve(req):
    path = (root / (req.get_path().lstrip("/") or "index.html")).resolve()
    if root not in path.parents or not path.is_file():
        return req.finish_error(GLib.Error("there is no such file"))
    body = path.read_bytes()
    req.finish(Gio.MemoryInputStream.new_from_bytes(GLib.Bytes.new(body)), len(body), mimetypes.guess_type(path.name)[0] or "application/octet-stream")


ctx.register_uri_scheme("radio-page", serve)
if not a.plain:
    ctx.get_security_manager().register_uri_scheme_as_secure("radio-page")
    ctx.get_security_manager().register_uri_scheme_as_cors_enabled("radio-page")
ucm = WebKit2.UserContentManager()
ucm.add_script(WebKit2.UserScript.new(DOOR, WebKit2.UserContentInjectedFrames.TOP_FRAME, WebKit2.UserScriptInjectionTime.START, None, None))
ucm.register_script_message_handler("radio")


def came(_, r):
    d = json.loads(r.get_js_value().to_string())
    asked.append(d)
    say(type="page", data=d, press=press, down=False)


ucm.connect("script-message-received::radio", came)
view = WebKit2.WebView(web_context=ctx, user_content_manager=ucm)
view.get_settings().set_hardware_acceleration_policy(WebKit2.HardwareAccelerationPolicy.NEVER)
view.get_settings().set_enable_write_console_messages_to_stdout(True)
view.get_settings().set_media_playback_requires_user_gesture(False)
win = Gtk.OffscreenWindow()
win.set_default_size(1280, 568)
view.set_size_request(1280, 568)
win.add(view)
win.show_all()


def give(d):
    view.evaluate_javascript("window.radioPage.onmessage && window.radioPage.onmessage(" + json.dumps(d) + ")", -1, None, None, None, None)
    return False


def js(code, wait=5):
    """What `code`, the body of an async function, returns."""
    got = []

    def done(v, res):
        try:
            got.append(json.loads(v.call_async_javascript_function_finish(res).to_string()))
        except (GLib.Error, ValueError) as e:
            got.append(str(e))
    view.call_async_javascript_function("return JSON.stringify(await (async () => {" + code + "})() ?? null)", -1, None, None, None, None, done)
    end = time.monotonic() + wait
    while not got and time.monotonic() < end:
        turn(0.02)
    return got[0] if got else "no answer"


def until(code, wait=10):
    end, v = time.monotonic() + wait, None
    while time.monotonic() < end:
        v = js("return " + code)
        if v is True:
            return True
        turn(0.1)
    return False


def tap(what):
    """A touch on a key that asks for one: Dashboard counts it, and says so with the page's next message."""
    global press
    press += 1
    js(f"document.getElementById('{what}').click(); return 1")


# ---- files, as Dashboard has them: it asks where an ordinary download goes, and gives an ordinary file field one file
saved, picked = {}, None


def download(_, d):
    def where(d, name):
        # the person takes longer to pick a place than the page keeps its blob address (1 s)
        GLib.timeout_add(2500, lambda: d.set_destination(str(files / name)) or False)
        return True
    d.connect("decide-destination", where)
    d.connect("failed", lambda d, e: saved.update({"failed": str(e.message)}))
    d.connect("finished", lambda d: saved.update({pathlib.Path(d.get_destination() or "-").name: True}))


def chosen(_, req):
    req.select_files([str(picked)])
    return True


files = pathlib.Path(keep.name) / "files"
files.mkdir()
ctx.connect("download-started", download)
view.connect("run-file-chooser", chosen)


def save(key, name):
    """What the page saved at a press on this key, or None."""
    saved.clear()
    js(f"document.getElementById('{key}').click(); return 1")
    end = time.monotonic() + 8
    while not saved and time.monotonic() < end:
        turn(0.1)
    return (files / name).read_bytes().decode() if name in saved else print("  (saved:", saved, ")")


def pick(field, path):
    global picked
    picked = path
    js(f"document.getElementById('{field}').click(); return 1")


def shot(name):
    if not a.shots:
        return
    got = []
    view.get_snapshot(WebKit2.SnapshotRegion.VISIBLE, WebKit2.SnapshotOptions.NONE, None, lambda v, r: got.append(v.get_snapshot_finish(r)))
    while not got:
        turn(0.05)
    got[0].write_to_png(str(a.shots / (name + ".png")))


start()
view.load_uri("radio-page://openpmr/index.html")
STATUS = "document.getElementById('status').textContent"
ok(until("!!(window.pmrApp && pmrApp.session() && pmrApp.session().connected && pmrApp.session().state)", 20), f"it connects by itself: {js('return ' + STATUS)}")
turn(4)
ok(js("return isSecureContext") is True, "the page is a secure context (the audio worklet needs it)")
ok(js("await document.fonts.ready; return [...document.fonts].some(f => f.status === 'loaded') && ![...document.fonts].some(f => f.status === 'error')") is True, "its own fonts load")
ok(js("try { localStorage.setItem('t', '1'); return localStorage.getItem('t') === '1'; } catch (e) { return e.message; }") is True, "localStorage works")
ok(radio.streams.get("7") == 1, "the waterfall asks for the I/Q")


def pictures(what):
    """The page gets what the radio sent: held against that and not against the clock, as on a busy computer the radio is late too."""
    row, no = radio.row, radio.iq_no
    n = js(SEEN)
    row, no = radio.row - row, radio.iq_no - no
    ok(isinstance(n, dict) and row >= 1 and no > 100 and n["spectrum"] >= 0.8 * row - 2 and n["iq"] >= 0.8 * no - 20, f"{what}: {n} in 2 s, of {row} and {no} that the radio sent")


SEEN = "const s = pmrApp.session(), n = { spectrum: 0, iq: 0 }; for (const k in n) s.on(k, () => n[k]++); await new Promise(r => setTimeout(r, 2000)); return n;"
pictures("spectrum and I/Q arrive in the page")
ink = js("const o = []; for (const c of document.querySelectorAll('canvas')) { if (!c.clientWidth || c.width < 300) continue; const x = c.getContext('2d'); if (!x) continue; const d = x.getImageData(0, 0, c.width, c.height).data, k = new Set(); for (let i = 0; i < d.length; i += 404) k.add(d[i] << 16 | d[i + 1] << 8 | d[i + 2]); o.push([c.id, k.size]); } return o;")
ok(isinstance(ink, list) and any(k > 20 for _, k in ink), f"the pictures are drawn (canvas, colours): {ink}")
shot("dash-radio-webview")
js("const f = document.getElementById('freq'); f.value = '14.074'; f.dispatchEvent(new Event('change')); return 1")
turn(1)
if radio.hz != 14_074_000:
    js("await pmrApp.session().request(Oproto.T.STATE_SET, { rx_hz: 14074000, mode: 1 }, [Oproto.T.STATE]); return 1")
    print("  (tuned by the session, not by the field)")
ok(radio.hz == 14_074_000 and until("pmrApp.session().state.rx_hz === 14074000"), "it tunes the radio, and shows it")
no = js("try { await pmrApp.session().request(Oproto.T.PTT, { on: 1 }, [Oproto.T.PTT_STATE]); return 'taken'; } catch (e) { return e.message; }")
ok(no.startswith("Not available inside Dashboard") and not radio.keyed, f"PTT is refused: {no}")
ok(js("return getComputedStyle(document.getElementById('ptt')).display === 'none' && document.getElementById('ptt-why').textContent") == "Transmit from here comes later.", "in place of the transmit key: Transmit from here comes later.")
mod = js("const c = new OfflineAudioContext(1, 480, 48000); await c.audioWorklet.addModule('rxaudio-worklet.js'); return 'loaded'")
ok(mod == "loaded", f"the audio worklet's module loads: {mod}")
made = radio.made
snd = js("const s = pmrApp.session(); let n = 0; s.on('audio', () => n++); await s.subscribe(Oproto.Stream.AUDIO, 1, 0); await new Promise(r => setTimeout(r, 2000)); await s.subscribe(Oproto.Stream.AUDIO, 0, 0); return n;", 8)
made = radio.made - made
ok(isinstance(snd, int) and made > 50 and snd >= 0.8 * made - 10, f"the sound arrives: {snd} frames of 20 ms, of {made} that the radio made")
if a.speaker:
    snd = js("document.getElementById('rxa-play').click(); await new Promise(r => setTimeout(r, 2500)); return window.pmrHear.playing();", 8)
    ok(snd is True, f"Play plays it: {snd}")
js("location.hash = 'digital/ft8'; return 1")
turn(1)
radio.order("decode CQ TEST AA00")
ok(until("document.getElementById('ft8').innerText.includes('CQ TEST AA00')", 5), "a decoded line is in the FT8 list")
shot("dash-ft8-webview")
ok(js("const h = location.hash; const y = window.radioPage.onback(); await new Promise(r => setTimeout(r, 300)); return y === true && h !== location.hash && window.radioPage.onback() === false") is True, "the back key goes back a page, and from the first it leaves")
ok(js("return document.documentElement.classList.contains('dash-whole') && !!document.querySelector('#dash-tabs a[href=\"#settings/radio\"]') && !document.querySelector('#dash-tabs a[href=\"#radio/update\"]') && document.getElementById('dash-ctl').textContent === 'You have control'") is True, "on the cable the bar leads to the radio's settings, and the page has control")
SAVES = "[...document.querySelectorAll('.saves')].map(e => getComputedStyle(e).display === 'none')"
LINE = "getComputedStyle(document.querySelector('#channels .no-files')).display"
js("location.hash = 'channels/channels'; return 1")
ok(js(f"const s = {SAVES}; return s.length > 15 && s.every(x => x) && {LINE} === 'block'") is True, "a Dashboard that doesn't say files work: no key saves or opens one, and a line says what is missing")
radio.order("row 16890 1")   # VOX, left on
turn(1)
TUNE = "pmrApp.session().setState({ rx_hz: 14075000 }).catch(() => {}); return 1"
js(TUNE)
ok(until("!document.getElementById('left-on').hidden && /^VOX is on/.test(document.getElementById('left-on-say').textContent)", 5) and radio.hz != 14_075_000, "with VOX left on nothing is changed, and a line says so")
js("document.getElementById('left-on-off').click(); return 1")
ok(until("/^VOX is off/.test(document.getElementById('left-on-say').textContent)", 5), "Turn it off turns VOX off")
js(TUNE)
ok(until("pmrApp.session().state.rx_hz === 14075000", 5) and radio.hz == 14_075_000, "then the change goes through")
# Dashboard's own Hold to talk sends: the page's key is red, and a press on it stops that
say(type="send", id=50, press=1, on=True)
for _ in range(4):
    turn(0.2)
    say(type="send", press=1, on=True)
KEY = "document.getElementById('ptt')"
ok(radio.keyed and until(f"{KEY}.textContent === 'Keyed elsewhere. Stop' && getComputedStyle({KEY}).display !== 'none'", 1), f"while Dashboard's key sends the page shows a Stop: {js('return ' + KEY + '.textContent')}")
say(type="send", press=1, on=True)
js(f"{KEY}.dispatchEvent(new PointerEvent('pointerdown', {{ button: 0, pointerId: 1, bubbles: true, cancelable: true }})); return 1")
end = time.monotonic() + 0.6        # before Dashboard's last repeat runs out by itself
while radio.keyed and time.monotonic() < end:
    turn(0.05)
ok(not radio.keyed and radio.offs[-1][1] == "asked", "a press on it stops the sending")
say(type="send", press=1, on=False)
turn(1)
ok(js(f"return getComputedStyle({KEY}).display") == "none", "then the key is gone")
# a channel read before is gone when the connector comes back: it may be another radio
js("document.getElementById('ch-read').click(); return 1")
ok(until("pmrChannels.work().length === 4", 5), "the channels are read")
js("const e = document.querySelector('#ch-table tr[data-i=\"1\"] [data-k=name]'); e.value = 'EDITED'; e.dispatchEvent(new Event('change', { bubbles: true })); window.radioPage.files = true; return 1")
ok(js("return pmrChannels.pending()") == 1, "one is changed and not written")
js("location.hash = 'system/update'; return 1")
turn(0.5)
ok(js("return document.getElementById('dfu').hidden && document.getElementById('connection').hidden && !document.body.innerText.includes('Connect radio')") is True, "no update, no ports, no Connect key")
con.kill()
con.wait()
turn(1)
js("window.old = pmrApp.session(); return 1")
start()
ok(until("!window.old.connected", 20), "the page hears that the connector is a new one")
ok(until("!!(pmrApp.session() && pmrApp.session().connected && pmrApp.session().state)", 25), "the connector was killed and started again: the page is back by itself")
ok(until("document.getElementById('ch-table').hidden && document.getElementById('ch-tools').hidden && pmrChannels.work().length === 0", 5), "and the channels read before are gone")
said = js("return document.getElementById('ch-why').textContent")
ok(said.startswith("1 change not yet written is gone: the connection was lost") and radio.chans["1"].endswith(b"SHOP".hex()), f"a line says so, and nothing went to the radio: {said}")
# this connection: a Dashboard that says files work
js("location.hash = 'channels/channels'; return 1")
ok(js(f"const s = {SAVES}; return !s.some(x => x) && {LINE} === 'none'") is True, "with radioPage.files the keys are there, and the line is gone")
WHY = "document.getElementById('ch-why').textContent"
SET = "document.getElementById('set-why').textContent"
js("document.getElementById('ch-read').click(); return 1")
until("pmrChannels.work().length === 4", 5)
was = radio.chans
csv = save("ch-export", "channels.csv")
ok(csv is not None and csv == js("return OprotoChan.exportCsv(pmrChannels.work())") and "SHOP" in csv, "Export CSV saves the channels, where the person says and when they say it")
js("document.getElementById('set-read').click(); return 1")
ok(until("!document.getElementById('set-backup').disabled", 8), "the settings are read")
both = save("ch-backup", "channels-backup.json")
got = json.loads(both or "{}")
ok(len(got.get("channels", [])) >= 2 and len(got.get("settings", [])) == 3, f"Back up saves channels and settings in one file: {list(got)}")
alone = save("set-backup", "settings-backup.json")
ok(json.loads(alone or "{}").get("format") == "pmr171-settings", "Back up of the settings saves them alone")
# in again: a CSV, written after a look; then the backup puts back what was
(files / "in.csv").write_text((csv or "").replace("SHOP", "BARN"))
pick("ch-import", files / "in.csv")
ok(until("pmrChannels.pending() === 1", 5) and radio.chans == was, f"a CSV opened changes the table and not the radio: {js('return ' + WHY)}")
js("document.getElementById('ch-write').click(); return 1")
js("document.getElementById('ch-plan-go').click(); return 1")
turn(1.5)
ok(radio.chans == was, "without a touch it isn't written")
js("document.getElementById('ch-write').click(); return 1")
tap("ch-plan-go")
ok(until(f"/^Wrote 1 channel/.test({WHY})", 5) and radio.chans["1"].endswith(b"BARN".hex()), "with one it is")
radio.order("row 16890 1")   # VOX, left on
turn(1)
pick("ch-restore", files / "channels-backup.json")
until("!document.getElementById('ch-plan').hidden", 5)
tap("ch-plan-go")
ok(until(f"/^VOX is on.*still in the table/.test({WHY})", 5) and radio.chans["1"].endswith(b"BARN".hex()), f"a restore with VOX left on writes nothing: {js('return ' + WHY)}")
radio.order("row 16890 0")
turn(1)
pick("ch-restore", files / "channels-backup.json")
ok(until("/writes these 1 channels/.test(document.getElementById('ch-plan-text').textContent) && !document.getElementById('ch-plan').hidden", 5) and radio.chans["1"].endswith(b"BARN".hex()), "a restore shows what it writes first")
tap("ch-plan-go")
ok(until(f"/^Wrote 1 channel/.test({WHY})", 5) and radio.chans == was, "and then the radio holds what it held")
# the settings: another volume, TX lock off, VOX on
now = {**radio.rows}
new = json.loads(alone or "{}")
for s in new.get("settings", []):
    s["value"] = {4154: 7, 16553: 0, 16890: 1}[s["item"]]
    s.pop("text", None)
CRC = "return OprotoChan.crc32(JSON.stringify(" + json.dumps(new.get("settings", [])) + "))"
new["settings_checksum"] = js(CRC)
(files / "set.json").write_text(json.dumps(new))
OPEN = "!document.getElementById('set-plan').hidden"
TICK = "for (const b of document.querySelectorAll('#set-plan-list input')) b.click(); return 1"
pick("set-restore", files / "set.json")
ok(until(OPEN, 5) and radio.rows == now, "a settings file shows what it will change first")
text = js("return document.getElementById('set-plan-text').textContent")
ok("2 settings will change" in text and "transmit by itself: VOX" in text, f"VOX isn't turned on from there, and it says so: {text}")
js(TICK)
say(type="send", id=60, press=press + 1, on=True)      # Dashboard's Hold to talk sends
press += 1
for _ in range(3):
    turn(0.2)
    say(type="send", press=press, on=True)
tap("set-plan-go")
for _ in range(4):
    turn(0.2)
    say(type="send", press=press - 1, on=True)
ok(radio.rows == now and "sending" in js("return " + SET), f"a restore while the radio sends changes nothing: {js('return ' + SET)}")
say(type="send", press=press, on=False)
turn(1.5)
pick("set-restore", files / "set.json")
until(OPEN, 5)
js(TICK)
tap("set-plan-go")
ok(until(f"/^Set 2/.test({SET})", 5) and {k: v for k, v in radio.rows.items() if v != now[k]} == {"4154": 7, "16553": 0}, f"then it does, TX lock with the same touch: {js('return ' + SET)}")
AWAY = "const t = pmrApp.session().t, c = document.documentElement.classList, on = c.contains('dash-files'); t.onWhole(false); const off = c.contains('dash-files'); t.onWhole(true); return [on, off, c.contains('dash-files')]"
ok(js(AWAY) == [True, False, True], "from away there are no files, whatever Dashboard says")
js("location.hash = 'operate/radio'; return 1")
turn(3)
pictures("with its pictures")
wrong = js("return window.wrong")
ok(wrong == [], f"nothing failed in the page: {wrong}")
con.kill()
radio.p.kill()
print(f"{good} right, {len(bad)} failed")
sys.stdout.flush()
os._exit(1 if bad else 0)       # the radio's thread and the web view's processes go with it
