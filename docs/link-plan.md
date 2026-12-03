# Link plan: the radio and a phone or laptop

Written 29 Nov 2026 (coverage-design), from [x6200-research](reports/x6200-research.md) §4-5 and [x6200-deep-dive](reports/x6200-deep-dive.md) §5. Browser support as of 29 Nov 2026 (caniuse, checked by the coordinator).

## One open protocol
- Taken from x6200-research: one open, versioned, framed protocol (roadmap 51) for control, a spectrum push stream (the client sets the rate and the point count) and, where the link has room, audio. The same frames on USB serial (CDC-ACM), Bluetooth SPP and the LAN. The stock CAT stays beside it, for Hamlib, PanCAT and the stock PC software.
- One change: on the LAN the frames ride inside WebSocket messages, and audio goes the same way, because a page can't open a raw TCP or UDP socket. A plain UDP audio stream is kept only for our native apps, if one needs it.
- Later, for the internet (roadmap 55): compressed audio (Opus) in our app, or on the radio if its CPU allows (to check), while raw PCM stays on the LAN ([potacat](reports/potacat.md) § 4).
- Audio by link: USB is the radio's sound card (UAC1), which the page reads as an input device; the LAN carries 48 kHz 16-bit mono at 96 KB/s in the WebSocket; Bluetooth carries no audio (the module's UART runs at 115200), and its spectrum is 512 points at 10 a second or 256 at 25.

## Where the web app comes from
1. Served by the radio over the LAN at `http://` and its address: works in every browser, iOS included, with no Web Serial. Plain http, because an https page can't open `ws://` to the radio without Chrome's local network permission, and Firefox and Safari refuse it. Costs the LAN stack and the app's files (budget in [coverage-design](reports/coverage-design.md)). Later: a QR code on the radio's screen holding this address, first only the address, then a pairing token and a certificate pin ([protocol](protocol.md) § 2, item 4; [potacat](reports/potacat.md) § 4).
2. A cached offline web app, installed after one visit to an https site of ours: then works offline over Web Serial. Needs a public site, so the owner's word (`LAUNCH.md`).
3. The radio as a USB drive holding the app: adds mass storage to the USB composite device beside serial and audio, and works only if Web Serial runs on `file://` (the test below).
4. The app's file kept on the laptop and opened from disk: the same `file://` test.

## Per platform
| platform | USB | Bluetooth | LAN page |
|---|---|---|---|
| Windows, macOS, Linux, ChromeOS: Chrome, Edge 89+ | Web Serial | Web Serial over SPP (Chrome 117+) | yes |
| desktop Firefox 151+ | Web Serial | only if the system shows SPP as a serial port (check) | yes |
| macOS Safari | no | no | yes |
| Android Chrome | Web Serial (wired from 148, sources disagree: check) | Web Serial over RFCOMM (138+) | yes |
| Android Firefox | no | no | yes |
| iPhone, iPad, any browser | no | no | yes |
- The LAN needs a cable from the radio to a router (the phone on its Wi-Fi) or an Ethernet adapter on the laptop or tablet: the radio has no Wi-Fi.
- Audio in the page from the USB sound card: desktop and Android Chrome (not tested by us); iOS Safari's USB input is unreliable (WebKit bug 211192), so on iOS audio rides the LAN.
- iOS over USB or Bluetooth needs a native app of ours; the LAN page covers it until then.

## The `file://` Web Serial test (for the owner: desktop Chrome, about 2 minutes, no radio needed)
The web app itself opens the same way: [web/README.md](../web/README.md). If its Connect radio button opens a port chooser, this test has passed too.
1. Open a text editor, paste the 11 lines below, and save as `serial-test.html` on the desktop.
2. Drag the file into a desktop Chrome window. The address bar shows `file:///` and the path.
3. Read the two lines the page prints, then click "Pick a port".
4. It works if the page shows `secure context: true` and `navigator.serial: true`, and the click opens a port chooser (an empty list, or cancelling it with `NotFoundError`, counts as working).
5. It doesn't if either line says `false`, or the click prints `SecurityError`.
6. Tell the coordinator which, and the first line of `chrome://version`.
```html
<!doctype html><meta charset="utf-8"><title>Web Serial test</title>
<button id="b">Pick a port</button><pre id="o"></pre>
<script>
const o = document.getElementById('o');
o.textContent = 'secure context: ' + window.isSecureContext +
  '\nnavigator.serial: ' + ('serial' in navigator) + '\n';
document.getElementById('b').onclick = async () => {
  try { const p = await navigator.serial.requestPort(); o.textContent += 'picked: ' + JSON.stringify(p.getInfo()) + '\n'; }
  catch (e) { o.textContent += e.name + ': ' + e.message + '\n'; }
};
</script>
```

## Web app code rule (the user, 29 Nov 2026, 23:06 UTC)

The web app comes first, "if it will be easy to port our work over to an app in the future": its logic stays in plain JS files with no page code mixed in, so an Android or desktop app wraps the same files. The USB accept prompt on each connect stays; it doesn't touch remote pairing (roadmap 55).
