# app-gaps: what's left of the app's "world class" phase

16 Dec 2026, job `app-gaps`, read only, on master `1eda9894`. Work-plan phase 5.1. The 1.0 scope (the owner, 16 Dec) is the web app and the Linux and Windows desktop apps; the phone app and Bluetooth come after; Hamlib through the app is held.

## The items

No file defines the ids. R-n is `docs/roadmap.md` item n (51-56, lines 97-103). A-n is taken to be item n of `docs/app-review.md` §3 (lines 46-58), because items 4-13 there match the words of `docs/work-plan.md:43` one for one. If the coordinator meant something else by A-n, the A rows below need checking again.

Counts: done 2, part done 7, not started 6, not known 1 (16 in all).

| Item | State | Evidence and what's missing |
|---|---|---|
| R-51 protocol | part done | Framed protocol on USB and Bluetooth SPP (`web/link.js:264`); settings, keys and the front panel go over it. Audio: AUDIO 0x70 is coded both ways (`oproto.c:457,1055`; `web/oproto.js:194`), but the radio's caps `OP_CAPS 0x1BAE4F` (`pmr171_oproto_glue.c:62`) leave out bit 8 (AUDIO), and no firmware code outside the codec builds an AUDIO frame. LAN WebSocket: not found in `web/` or `firmware/` |
| R-52 app design | done | `docs/app-design.md`, `docs/native-app.md` §3 (Tauri 2) |
| R-53 desktop app | part done | Tauri around `web/` with native serial (`app/src/serial.rs:101-143`). Linux bundles only: `"targets": ["deb", "appimage"]` (`app/tauri.conf.json:28`). No Windows target, and no `.github/workflows`. Windows is in 1.0 |
| R-54 Android | not started | No Android project in `app/` (after 1.0) |
| R-55 remote | not started | No WireGuard or pairing code in `app/`, `web/`, `firmware/` |
| R-56 Hamlib | part done | `tools/catsim/hamlib.sh` tests our CAT on the host (in `tools/merge-check.sh`). Through the app: held by the owner, left out |
| A-4 navigation | part done | nav-shell (`web/nav.js:11`, six groups), nav-strip and nav-polish merged. Design jobs 3-7 (`docs/app-nav-design.md` §6: nav-scope, nav-keys, nav-stop, nav-station, nav-text) have no brief or report. Keys today: Space, Esc, arrows only (`web/app.js:469-476`); `web/index.html` still has 55 px lengths for nav-text. nav-polish's "Left" list (`docs/reports/nav-polish.md:14`) is still open |
| A-5 phone fit | part done | The phone strip and sheets are done. Front panel keys overflow at 390 px, an allowed known failure (`tools/layout-check.js:30`). Channels have no list or edit sheet (no "sheet" in `web/channels.js`). The Restore field: not checked |
| A-6 RX and TX audio | not started | Nothing in `web/` plays AUDIO (the one AudioContext, `web/app.js:857`, is the CW trainer's); the radio doesn't send it (R-51) |
| A-7 direct controls | not started | No settings row for AF volume, RF gain or squelch (`settings.c:143` is "Volume limit" only). STATE_SET has no VFO, split or RIT/XIT bit (`docs/protocol.md:46`), and there's no scan message. The TX frequency is shown when it differs (`web/app.js:262`). Tuner: open PR #35 (the T, on/off, the last tune) |
| A-8 front panel by model | not started | A fixed 21-key `ORDER` (`web/settings-ui.js:148`) |
| A-9 settings controls | part done | A number gets a typed field with Set (`settings-ui.js:32`); a list is still − and + (`settings-ui.js:30`). No select, and nothing sets on change |
| A-10 demo from the table | part done | The demo copies the radio table's layout (`web/demo.js:41-43`) with 10 group ids (0xD000-D005, D00B-D00E). Whether that matches the radio's group count today: not checked |
| A-11 small finish | not known | S units not started (`web/app.js:323`, dBm only). DSP labels, the GPS and DSP layout, and Stop sending: not checked |
| A-12 look checks | done | `tools/layout-check.js`: both sizes, light and dark, 16 and 24 px, run in merge-check (`05e68c7c`). The keyed TX panel at both sizes: not known |
| A-13 VSWR sweep | not started | No sweep message in `docs/protocol.md` or `oproto.h`. It transmits |

Open PRs touching `web/` or `app/`: #35 tuner-app (part of A-7), #61 watt-protect, #48 pa-temp-limit, #25 link-keyed, #6 fix-store-v3. Only #35 is one of these items.

## Jobs, best first for the 1.0 web and desktop apps

Sizes are in agent calls. Host tests are `node --test web/test/` plus `tools/layout-check.js`; panelsim where the radio's screen changes.

1. **ctl-rx: AF volume, RF gain and squelch in the app (A-7a).** Settings rows in `firmware/settings/settings.c` tied to the existing AF and RF key paths, plus a strip control or Receive view sliders (`web/strip.js`, `web/app.js`). Link: carried once the rows exist (MENU_READ, SET_VALUE). Tests: settings host test, `strip.test.js`, layout-check. Radio: a receive-only check. About 50. No TX.
2. **app-panel-model: the front panel from a model table (A-8, the A-5 panel grid).** `web/settings-ui.js:148` becomes a table keyed by the model and variant from HELLO_ACK (`oproto.c:484`), with every key including knob press, fitted at 390 px, which removes the KNOWN line in `tools/layout-check.js:30`. Link: KEY carries every key already. Tests: a new `web/test/panel.test.js`, layout-check. Radio: confirming which keys the PMR-171 has (receive only). About 30.
3. **app-settings-rows: one control per row, and the demo from the table (A-9, A-10).** A list becomes a select, a number a stepper you can type in, and both set on change (`web/settings-ui.js`). The demo's table is generated from `settings.c` so it shows every group (`web/demo.js`). Link: carried. Tests: `settings.test.js`, `demo-caps.test.js`. No radio. About 35.
4. **app-rx-audio (A-6, receive half).** The firmware sends stream 5 and sets cap bit 8 (`pmr171_oproto_glue.c`), and the web plays it through an AudioWorklet with a volume control. A USB AUDIO stream at 48 kHz may not fit the link's rate; that's for the job to measure. Tests: codec host tests exist (`test_oproto.c:182`), plus a web playback test. Radio: needed. About 60. The TX half (mic over AUDIO while keyed) is a separate job under the TX rules.
5. **ctl-vfo: VFO A/B, swap, copy, split, RIT/XIT (A-7b).** New STATE fields and STATE_SET bits (a protocol minor version), firmware glue, and the strip. Tests: oproto host tests both sides, `strip.test.js`. Radio: needed. About 60. Split and XIT set the TX frequency: the TX rules apply to any on-air check.
6. **desktop-windows (R-53).** A Windows bundle target in `app/tauri.conf.json` and a build. Not known: whether this machine can cross-build it, or whether a Windows host or CI is needed. Settle that first. About 25.
7. **ctl-scan (A-7c).** Scan start and stop from the app: an action row or a message. Tests: host plus web. Radio: receive only. About 40.
8. **The rest of navigation (A-4):** nav-keys, nav-text, nav-scope, nav-station, nav-stop, at 40-60 each (`docs/app-nav-design.md` §6). nav-stop stops every kind of sending: its radio check needs the TX rules.
9. **phone-channels (A-5):** the channels list and its edit sheet on a phone, and the Restore field. Web only. About 40.
10. **small-finish (A-11):** S units beside dBm, and checks of the other three. Web only, Sonnet. About 20.
11. **vswr-sweep (A-13):** a sweep message and a plot. It transmits: TX rules, the owner there. After 1-10, by app-review's advice.

Not for 1.0: R-54 (Android), R-55 (remote), R-56 through the app (held).

## Next
Done: the report. Left: the coordinator turns jobs 1-3 into briefs.
