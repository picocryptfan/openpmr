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
gi.require_version("Gdk", "3.0")
gi.require_version("WebKit2", "4.1")
from gi.repository import Gdk, Gio, GLib, Gtk, WebKit2  # noqa: E402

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

    def show_all(self):
        self.order("show")
        return json.loads(self.p.stdout.readline())

    def __getattr__(self, name):
        self.order("show")
        return json.loads(self.p.stdout.readline())[name]


radio = Radio()
radio.order(f"caps {sim_radio.CAPS | 1 << 13 | 1 << 9} {1 << 9}")
radio.order("stores")
port = radio.port
keep = tempfile.TemporaryDirectory()
beats = []                                        # when the connector asked whether the page is alive, and when it answered
con, asked, press, down = None, [], 0, False      # press: Dashboard's count of touches in the page; down: the finger is there


def start():
    global con
    con = subprocess.Popen([str(a.folder / "openpmr-connector")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    say(type="hello", id=1, speaks=1, program="webview.py", settings={"road": "This computer's cable", "port": port}, folder=keep.name)

    def read(p=con):
        for line in p.stdout:
            m = json.loads(line)
            if m["type"] == "page":
                if m["data"] == {"beat": True}:
                    beats.append([time.monotonic(), None])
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
    if "got" in d and beats and beats[-1][1] is None:
        beats[-1][1] = time.monotonic()
    asked.append(d)
    say(type="page", data=d, press=press, down=down)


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
    """A touch on a key that asks for one: Dashboard counts it and says so, down and up."""
    finger(True)
    finger(False)
    js(f"document.getElementById('{what}').click(); return 1")


def mouse(what, on):
    """The mouse's own button, down or up, in the middle of that key as it is drawn now; or up where it went down: on is a place."""
    at = js(f"const r = document.getElementById('{what}').getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 2]")
    x, y = at if on is True else on
    if on is True:
        move = Gdk.Event.new(Gdk.EventType.MOTION_NOTIFY)
        move.motion.window, move.motion.x, move.motion.y, move.motion.time = view.get_window(), x, y, int(time.monotonic() * 1000) & 0xFFFFFFFF
        move.set_device(Gdk.Display.get_default().get_default_seat().get_pointer())
        view.event(move)
    e = Gdk.Event.new(Gdk.EventType.BUTTON_PRESS if on is True else Gdk.EventType.BUTTON_RELEASE)
    e.button.window, e.button.x, e.button.y, e.button.button, e.button.time = view.get_window(), x, y, 1, int(time.monotonic() * 1000) & 0xFFFFFFFF
    e.button.state = 0 if on is True else Gdk.ModifierType.BUTTON1_MASK
    e.set_device(Gdk.Display.get_default().get_default_seat().get_pointer())
    view.event(e)
    return at


def finger(on):
    """A finger, or the mouse's button, goes down in the page or up: Dashboard says so itself, and again every 250 ms."""
    global press, down
    press, down = press + on, on
    if on:
        js("document.body.dispatchEvent(new PointerEvent('pointerdown', { bubbles: true })); return 1")
    say(type="page", press=press, down=on)


GLib.timeout_add(250, lambda: down and say(type="page", press=press, down=True) or True)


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
radio.order("row 16553 0")   # TX lock, which the order "stores" turned on
turn(0.3)
WHY = "document.getElementById('ptt-why').textContent"
js("for (const t of ['keydown', 'keyup']) document.body.dispatchEvent(new KeyboardEvent(t, { key: ' ', bubbles: true, cancelable: true })); return 1")
turn(0.7)
ok(not radio.offs and not radio.keyed and js("return pmrApp.session().keep.held") is False and "inside Dashboard" in js("return " + WHY), f"the space bar keys nothing here, and a line says so: {js('return ' + WHY)}")
js("pmrApp.session().pttOn(); return 1")
turn(0.7)
ok(not radio.offs and not radio.keyed, "nor does the page's own word that its key is held, with no finger on it")
js("pmrApp.session().pttOff(); return 1")
turn(0.3)
ok(js("const seen = q => [...document.querySelectorAll(q)].some(e => getComputedStyle(e).display !== 'none'); return !seen('.no-space') && seen('.space-off')") is True, "the list of keys says what holds the key here")
# Dashboard's own space bar: a finger for the connector, and a plain call to the page
SPACE = "const b = document.getElementById('ptt'); document.activeElement && document.activeElement.blur(); return window.radioPage.ontalk(true)"
def space(on):
    global press, down
    press, down = press + on, on
    say(type="page", press=press, down=on)
    return js(SPACE if on else "return window.radioPage.ontalk(false)")
js("document.body.dispatchEvent(new KeyboardEvent('keydown', { key: 'a', bubbles: true })); return 1")
ok(space(True) is True and until("!!(pmrApp.session().ptt && pmrApp.session().ptt.on)", 1), "Dashboard's space bar held: the radio sends")
turn(2)
ok(radio.keyed, "for as long as it is held")
space(False)
turn(0.4)
ok(not radio.keyed, "let go, it is off")
space(True)
turn(0.7)
on, down, was = radio.keyed, False, time.monotonic()          # Dashboard's repeats stop, and no word of an end
while radio.keyed and time.monotonic() - was < 3:
    turn(0.05)
ok(on and time.monotonic() - was < 1.6, f"its repeats that stop end it: off after {time.monotonic() - was:.1f} s")
turn(1)
ok(not radio.keyed and js(SPACE) is False and not radio.keyed, "and nothing starts again under the same hold")
space(False)
press += 1
say(type="page", press=press, down=True)
js("const f = document.getElementById('freq'); f.dataset.was = f.style.cssText; f.style.cssText = 'display: block !important'; f.focus(); return 1")
ok(js("return [document.activeElement.id, window.radioPage.ontalk(true)]") == ["freq", False] and (turn(0.5) or not radio.keyed), "with a field in use it is a space and starts nothing")
js("const f = document.getElementById('freq'); f.blur(); f.style.cssText = f.dataset.was; return 1")
space(False)
radio.order("unsaid")
finger(True)
js("pmrApp.session().pttOn(); return 1")
ok(until("!!(pmrApp.session().ptt && pmrApp.session().ptt.on)", 1) and radio.keyed, f"the page's own key-up keys the radio: {js('const s = pmrApp.session(); return [s.has(Oproto.Cap.PTT), s.keep.held, s.ptt]')}")
js("pmrApp.session().pttOff(); return 1")
finger(False)
ok(until("!pmrApp.session().ptt.on", 1) and not radio.keyed, "and its PTT off ends it")
ok(js("return getComputedStyle(document.getElementById('ptt')).display") != "none", "the transmit key is there")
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
ok(until("pmrApp.session().state.rx_hz === 14075000", 5) and radio.hz == 14_075_000, "with VOX left on a change goes through, as in the app")
radio.order("row 16890 0")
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
ok(until(f"!/Stop|stop/.test({KEY}.textContent)", 2), f"then it is the transmit key again: {js('return ' + KEY + '.textContent')}")
# ---- a stop from anywhere ends a CW text for good: the page hands it over a word at a time, and must not send the rest
radio.order(f"caps {sim_radio.CAPS | 1 << 13 | 1 << 9 | 1 << 5 | 1 << 12} {1 << 9}")
radio.order("wpm 25")
radio.order("row 16553 0")   # TX lock, which the order "stores" turned on
con.kill()
con.wait()
start()
UP = "!!(pmrApp.session() && pmrApp.session().connected && pmrApp.session().state && pmrApp.session().access === 2)"
turn(1)
ok(until(UP, 25), "a radio that takes CW text: the page is back")
js("location.hash = 'operate/cw'; return 1")
ok(until("!document.getElementById('cw-send').disabled", 10), "Send can be tapped")
# words typed, and Send pressed with the mouse while the field is in use: the page holds still under it
for w in (win, view):            # the window is in use, as Dashboard's is: else no field has the focus in the page's own eyes
    e = Gdk.Event.new(Gdk.EventType.FOCUS_CHANGE)
    e.focus_change.window, e.focus_change.in_ = w.get_window(), 1
    w.event(e)
view.grab_focus()
TOP = "return Math.round(document.getElementById('cw-send').getBoundingClientRect().top)"
view.set_size_request(1280, 601)          # there the field lies in the lower half, and the page goes up under the finger
win.resize(1280, 601)
turn(0.8)
rest = js(TOP)
js("const f = document.getElementById('cw-text'); f.focus(); f.value = 'EE'; return 1")
turn(0.5)
used, was = js("return document.getElementById('cw-text').matches(':focus')"), js(TOP)
at = mouse("cw-send", True)
turn(0.3)
held = js(TOP)
mouse("cw-send", at)
turn(0.5)
ok(used is True and was < rest - 50, f"a field in use in the lower half goes up, and the key with it: from {rest} to {was}")
ok(held == was and until("document.getElementById('cw-text').value === ''", 3) and bool(radio.said), f"the first press on Send beside a field in use sends: the key at {was}, {held} while pressed, {js(TOP)} after, {radio.said}")
ok(js("return document.activeElement.id !== 'cw-text'") is True, "and the field is let go")
turn(2)
n = radio.asks
js("const f = document.getElementById('cw-text'); f.value = 'EE'; f.dispatchEvent(new KeyboardEvent('keydown', { key: 'Enter', bubbles: true })); document.getElementById('cw-form').requestSubmit(); return 1")
turn(1)
ok(radio.asks == n and "keyboard" in str(js("return document.getElementById('cw-why').textContent")), "Enter in the box sends nothing inside Dashboard, and the page says so")
js("document.getElementById('cw-text').value = ''; document.body.dispatchEvent(new PointerEvent('pointerdown', { bubbles: true })); return 1")
radio.order("unsaid")
beat = GLib.timeout_add(1000, lambda: say(type="ping") or True)     # as Dashboard does while the radio sends
LONG = "PARIS PARIS PARIS PARIS PARIS PARIS PARIS PARIS"


def text(words=LONG):
    """Puts it in the box and taps Send; true once it is on the air."""
    global press
    js(f"document.getElementById('cw-text').value = '{words}'; return 1")
    tap("cw-send")
    end = time.monotonic() + 3
    while not radio.keyed and time.monotonic() < end:
        turn(0.05)
    return radio.keyed


def ends(stop, what, after=6):
    """A text is on the air and has words left; `stop` ends it, and the radio stays off."""
    on = text()
    turn(2)
    left = js("return document.getElementById('cw-queue').textContent.length")
    n = len(radio.said)
    stop()
    turn(after)
    r = radio.show_all()
    late = [round(t - r["offs"][-1][0], 2) for t in r["ons"] if t > r["offs"][-1][0]]
    ok(on and n and isinstance(left, int) and left > 12 and not r["keyed"] and not late and len(r["said"]) <= n + 2 and not r["cw"],
       f"{what}: the text is over, {len(r['said'])} of {len(LONG)} characters went out{', ON THE AIR AGAIN' if late or r['keyed'] else ''}, the page says {js('return document.getElementById(`cw-why`).textContent')!r}")
    ok(js("return document.getElementById('cw-queue').textContent") == "empty", "and the page holds none of it")
    radio.order("press 0")
    turn(0.3)
    radio.order("unsaid")


ends(lambda: say(type="stop", id=60), "Dashboard's Stop")
ends(lambda: js("document.getElementById('ptt').dispatchEvent(new PointerEvent('pointerdown', { button: 0, pointerId: 1, bubbles: true, cancelable: true })); return 1"), "the page's own Stop")
ends(lambda: radio.order("press 1") or turn(1) or radio.order("press 0"), "the radio's own PTT, a second long")
ends(lambda: radio.order("press 1") or turn(0.1) or radio.order("press 0"), "the radio's own PTT, a short press")
ends(lambda: radio.order("trip"), "the TX timer")
ends(lambda: radio.order("lock"), "TX lock turned on at the radio")
turn(0.5)
# locked: the page says so and asks for nothing; and a start that comes all the same, the radio refuses
SAYS = "document.getElementById('cw-why').textContent"
n = radio.asks
ok(not text("CQ TEST") and "TX lock is on" in str(js("return " + SAYS)) and js("return document.getElementById('cw-queue').textContent") == "empty", f"with TX lock on a tapped text goes nowhere: {js('return ' + SAYS)!r}")
STARTS = "[['TUNER_CTL', { action: 1 }], ['SWEEP', { op: 1 }], ['PTT', { on: 1 }], ['FT8_SEND', { action: 1, parity: 0, hz: 1500, text: 'CQ' }], ['TEXT_SEND', { target: 3, flags: 1, text: 'CQ' }]]"
ok(js(f"const s = pmrApp.session(); return {STARTS}.every(([t, f]) => s.send(Oproto.T[t], f) === -1)") is True and radio.asks == n and until(STATUS + ".includes('TX lock is on')", 1), f"nor any other start, and the line at the top says it: {js('return ' + STATUS)!r}")
js("const s = pmrApp.session(); s.locked = false; s.send(Oproto.T.PTT, { on: 1 }); s.send(Oproto.T.TEXT_SEND, { target: 1, flags: 1, text: 'E' }); return 1")
turn(1)
ok(not radio.keyed and radio.asks > n and not radio.ons, "and the radio itself refuses what a page asks that doesn't know")
js("document.getElementById('cw-text').value = ''; return 1")
radio.order("row 16553 0")
turn(0.5)
ends(lambda: say(type="page", data={"shown": False}) or say(type="stop", id=61) or turn(1) or say(type="page", data={"shown": True}), "Dashboard's Stop with another of its pages shown")
ok(text("CQ TEST") and until("document.getElementById('cw-queue').textContent === 'empty'", 12) and "".join(c for _, c in radio.said).strip() == "CQ TEST", "a text started after a Stop goes out whole, and ends by itself")
turn(2)
radio.order("unsaid")
ok(text("CQ CQ DE TEST TEST K"), "one whose next word is late")
turn(0.8)
js("const t = performance.now(); while (performance.now() - t < 3500); return 1", 8)
ok(until("document.getElementById('cw-queue').textContent === 'empty'", 20) and "".join(c for _, c in radio.said).strip() == "CQ CQ DE TEST TEST K", f"goes on where it was: {''.join(c for _, c in radio.said)!r}, on the air {len(radio.ons)} times")
radio.order("unsaid")
# the page in the background goes on answering; its process killed, what it started ends with Dashboard still there
def lag(since):
    l = [round(b - a, 2) for a, b in beats[since:-1] if b]
    return f"{len(l)} of {len(beats[since:-1])} answered, the slowest after {max(l, default=None)} s"
n, on = len(beats), text(" ".join([LONG] * 3))
turn(6)
seen, n = lag(n), len(beats)
view.hide()
turn(25)
ok(on and radio.keyed and js("return document.hidden") is True and all(b and b - a < 2 for a, b in beats[n:-1]) and len(beats) - n > 15, f"a tapped text goes on with the page hidden 25 s: {lag(n)} (shown: {seen})")
view.show()
turn(1)
on, was = radio.keyed, time.monotonic()
view.terminate_web_process()
while radio.keyed and time.monotonic() - was < 15:
    turn(0.1)
gone = time.monotonic() - was
ok(on and not radio.keyed and gone < 7, f"the page's process killed: the radio is off after {gone:.1f} s")
view.load_uri("radio-page://openpmr/index.html")
turn(2)
ok(until(UP, 25), "and a page opened again is there")
js("location.hash = 'operate/cw'; return 1")
turn(1)
radio.order("unsaid")
GLib.source_remove(beat)
radio.order("wpm 0")
radio.order("row 16553 1")
js("location.hash = 'radio'; return 1")
# a channel read before is gone when the connector comes back: it may be another radio
js("document.getElementById('ch-read').click(); return 1")
ok(until("pmrChannels.work().length === 4", 5), "the channels are read")
js("const e = document.querySelector('#ch-table tr[data-i=\"1\"] [data-k=name]'); e.value = 'EDITED'; e.dispatchEvent(new Event('change', { bubbles: true })); window.radioPage.files = true; return 1")
ok(js("return pmrChannels.pending()") == 1, "one is changed and not written")
js("location.hash = 'system/update'; return 1")
turn(0.5)
ok(js("return PmrNav.away('radio/update') && document.getElementById('stock-backup').hidden && document.getElementById('connection').hidden && !document.body.innerText.includes('Connect radio')") is True, "a radio that takes no firmware over its cable: no update, no ports, no Connect key")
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
tap("ch-plan-go")
ok(until(f"/^Wrote 1 channel/.test({WHY})", 5) and b"BARN".hex() in radio.chans["1"], f"it is written: {js('return ' + WHY)} {radio.chans['1']}")
def named(record):
    """A channel's fields that hold anything: a write from the page names the empty ones too (no tone, no flags)."""
    b, out = bytes.fromhex(record), {}
    while b:
        out[b[0]], b = b[2:2 + b[1]], b[2 + b[1]:]
    return {k: v for k, v in out.items() if any(v)}


pick("ch-restore", files / "channels-backup.json")
ok(until("/writes these 1 channels/.test(document.getElementById('ch-plan-text').textContent) && !document.getElementById('ch-plan').hidden", 5) and b"BARN".hex() in radio.chans["1"], "a restore shows what it writes first")
tap("ch-plan-go")
ok(until(f"/^Wrote 1 channel/.test({WHY})", 5) and {k: named(v) for k, v in radio.chans.items()} == {k: named(v) for k, v in was.items()}, f"and then the radio holds what it held: {radio.chans}, before {was}")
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
ok("3 settings will change" in text, f"VOX is among them, as in the app: {text}")
js(TICK)
tap("set-plan-go")
ok(until(f"/^Set 3/.test({SET})", 5) and {k: v for k, v in radio.rows.items() if v != now[k]} == {"4154": 7, "16553": 0, "16890": 1}, f"and sets all three, each with its tick: {js('return ' + SET)}")
AWAY = "const t = pmrApp.session().t, c = document.documentElement.classList, on = c.contains('dash-files'); t.onWhole(false); const off = c.contains('dash-files'); t.onWhole(true); return [on, off, c.contains('dash-files')]"
ok(js(AWAY) == [True, False, True], "from away there are no files, whatever Dashboard says")
js("location.hash = 'operate/radio'; return 1")
turn(3)
pictures("with its pictures")
# ---- the radio's firmware from the Update page: another radio now, with a flash and its own writer
OLD, NEW = sim_radio.firm(200 * 1024, "old-1", 1), sim_radio.firm(400 * 1024, "new-2", 2)
for name, b in (("old", OLD), ("new", NEW), ("tbr", sim_radio.firm(400 * 1024, "tbr", 4, 0x20))):
    (files / (name + ".bin")).write_bytes(b)
UPD = "document.getElementById('upd-why').textContent"
SHOWN = "!PmrNav.away('radio/update')"
READY = "!!(pmrApp.session() && pmrApp.session().connected && pmrApp.session().state)"
upd = lambda: js("return " + UPD)
there = lambda i: f"(e => !!e && e.getClientRects().length > 0)(document.getElementById('{i}'))"


def back():
    """The connector again, on the new port."""
    con.kill()
    con.wait()
    start()


def holds(image):
    """The flash holds this image, and nothing else of the radio was touched."""
    f = files / "flash.bin"
    f.unlink(missing_ok=True)
    radio.order(f"dump {f}")
    s = radio.flash
    return f.read_bytes()[:len(image)] == image and s["kept"] and not s["erased"][0] and not any(s["erased"][12:])


def write(want, wait=10):
    """The key, and the page's question when it has one; then the words that hold this."""
    global press
    tap("upd-write")
    end = time.monotonic() + wait
    while time.monotonic() < end:
        turn(0.3)
        if js("return " + there("ask-yes")) is True:    # whenever it comes: on a busy computer later than one look
            press += 1
            js("document.querySelector('#ask-yes button').click(); return 1")
        if until(f"{want}.test({UPD})", 0.3):
            return True
    return False


port = str(pathlib.Path(keep.name) / "radio-port")
radio.order("row 16890 0")      # VOX, which the restore above turned on: no firmware is written over it
radio.order(f"flash {port} {files / 'old.bin'}")
radio.order(f"caps {sim_radio.CAPS | 1 << 13 | 1 << 9 | sim_radio.UPDATES} {1 << 9}")
js("window.old = pmrApp.session(); return 1")
back()
ok(until("!window.old.connected", 20) and until(f"{READY} && {SHOWN}", 25), "a radio that takes one over its cable: the Update page is there")
js("document.getElementById('dash-menu').click(); return 1")
ways = js("return [...document.querySelectorAll('a[href=\"#radio/update\"], [data-addr=\"radio/update\"]')].length")
js("document.getElementById('dash-menu').click(); location.hash = 'radio/update'; return 1")
turn(0.5)
ok(ways >= 1 and js(f"return [{', '.join(there(i) for i in ('dfu', 'dfu-start', 'dfu-other', 'stock-backup', 'upd-stick', 'fw-github', 'fwn-on'))}]") == [True] * 3 + [False] * 4,
   f"it opens from the menu ({ways}), without the stick, GitHub and the stock radio's backup")
shot("dash-update-webview")
saved.clear()
tap("dfu-start")
ok(until(f"/^Backed up|failed/.test({UPD})", 120) and upd().startswith("Backed up"), f"it backs up first: {upd()}")
end = time.monotonic() + 8
while not saved and time.monotonic() < end:
    turn(0.1)
kept = [n for n in saved if n.endswith(".bin")]
ok(len(kept) == 1 and (files / kept[0]).read_bytes().startswith(OLD), f"and saves the backup where the person says: {saved}")
CHOSEN = "document.getElementById('dfu-fw').textContent"
pick("dfu-file", files / "tbr.bin")
until(f"{CHOSEN}.includes('tbr.bin')")
turn(1)
ok(write("/Nothing was written/") and not any(radio.flash["erased"]), f"a firmware for another model is refused: {upd()}")
pick("dfu-file", files / "new.bin")
until(f"{CHOSEN}.includes('new.bin')")
turn(1)
radio.order("ptt 1")
turn(0.5)
ok(write("/The radio is sending. Nothing was written/") and not any(radio.flash["erased"]), f"while the radio sends: {upd()}")
radio.order("ptt 0")
turn(1)
radio.order("mv 10000")
ok(write("/too low for an update/", 20) and not any(radio.flash["erased"]), f"with too little supply: {upd()}")
radio.order("mv 14000")
ok(until(READY, 25) and js("return location.hash") == "#radio/update", "the page is with the radio again, and on the same page")
turn(1)
radio.order("slow 0.12")
radio.order(f"cut {len(NEW) // 3}")
ok(write("/^Writing/", 25), f"then it is written: {upd()}")
turn(8)
ok(js(f"return {SHOWN} && {there('upd-flow')}") is True and not radio.flash["runs"], f"the cable comes out at a third: the steps stay, and say {upd()}")
radio.order("in")
ok(until(f"/^Writing/.test({UPD})", 40), f"in again, it carries on without a tap: {upd()}")
view.reload()
turn(1)
ok(until(f"!!window.PmrNav && {SHOWN} && !document.getElementById('upd-flow').hidden", 25), "the page is closed and opened meanwhile: it shows the update that is on")
js("window.radioPage.files = true; location.hash = 'radio/update'; return 1")
ok(until(f"/^Done\\. The radio runs new-2/.test({UPD})", 60) and holds(NEW), f"and its end; the flash holds the file, byte for byte: {upd()}")
ok(until(f"{READY} && {SHOWN}", 25), "the page is with the new firmware")
# the radio left in its own writer, and nothing kept to carry on with: the page writes one without a session
tap("upd-close")
pick("dfu-file", files / "old.bin")
until(f"{CHOSEN}.includes('old.bin')")
tap("dfu-start")
until(f"/^Backed up|failed/.test({UPD})", 120)
turn(3)
ok(write("/^Writing/", 25), f"another is written: {upd()}")
turn(2)
con.kill()
con.wait()
for f in (pathlib.Path(keep.name) / "firmware").iterdir():
    f.unlink()
radio.order("slow 0")
view.reload()
start()
ok(until(f"!!window.PmrNav && {SHOWN} && OprotoLink.PageTransport.waits === true", 40) and js(f"return {READY}") is not True, f"the radio waits in its own writer: {js('return ' + STATUS)}")
js("window.radioPage.files = true; location.hash = 'radio/update'; return 1")
turn(0.5)
pick("dfu-file", files / "new.bin")
until(f"{CHOSEN}.includes('new.bin')")
ok(js(f"return !document.getElementById('dfu-start').disabled && {there('dfu-start')}") is True, "the page offers the update with no session")
tap("dfu-start")
until(f"/nothing to back up/.test({UPD})", 10)
ok(js(f"return {there('upd-backup')}") is False and "nothing to back up" in upd(), f"without a backup: {upd()}")
ok(write("/^Done\\. The radio runs/", 60) and holds(NEW) and radio.flash["runs"] == "new-2", f"and it is written: {upd()}")
tap("upd-close")
ok(until(READY, 25), "the page is with the radio at the end")
js("location.hash = 'operate/radio'; return 1")
turn(1)
wrong = js("return window.wrong")
ok(wrong == [], f"nothing failed in the page: {wrong}")
con.kill()
radio.p.kill()
print(f"{good} right, {len(bad)} failed")
sys.stdout.flush()
os._exit(1 if bad else 0)       # the radio's thread and the web view's processes go with it
