# dash-js8: the JS8 dashboard (app dashboard, build job 7)

22 Dec 2026. Branch `dash-js8` from `dash-frame` (#273), base `09f43594`. Page only: no decoder, protocol or demo change. No radio, no firmware build.

## Done

| Commit | What |
|---|---|
| `68c935e8` | `web/js8-ui.js` rewritten as the dashboard; `#js8` in `web/index.html` rebuilt, its CSS in a block of its own (`dash-js8:`), laid out as the mock-up (`docs/design/app-dashboard/js8.html`): Heard, Traffic and Send across, the waterfall under, Send on the right; portrait as the mock-up's tablet layout; one column under 40rem. The old phone rule for `#js8-text` went with the old input. New `web/test/js8-dash.test.js`; `tools/web-smoke.js` reads `#js8-traffic li.tm` in place of `#js8-msgs tbody td.utc`. |
| `bd8b8db4` | `web/README.md` § JS8 and `docs/manual/08-the-app.md`: the JS8 page as a dashboard (both still said receive only). |

What the page has: a radio line (dial, mode, Signal or Power and SWR while sending, Band, Speed, Offset and Set, the slot timer, AUTO while on, Clear lists); Heard (call, SNR, grid, last heard, a status dot with its word); Traffic with tabs for all, each @group, each #tag, Band activity (the frames table) and Inbox; incomplete messages (a lost frame) marked, with Ask again (AGN?); Send with To, Send as per group, the message, Send, Clear, the offset, Heartbeat, CQ, SNR?, Check-in, SITREP, Position, Auto replies, Stop; an audio waterfall 0-3000 Hz whose click sets the send offset. Room for more tabs: forms, watches and the map join Traffic's tab row. The FT8 job's structure (#278) is followed: the same radio line, box, list and waterfall code and the same `body[data-view]` frame rules. The existing `#js8-stop` stays; no new stop.

## Tests

- `web/test/js8-dash.test.js`, 5 tests: each box fills from the demo; the tabs filter; AGN? on an incomplete message, sending `<CALL> AGN?`; Auto replies off by default and AUTO only while on; each status colour with its word, the latest `#CHECKIN` or `#SITREP` deciding. Against the old page (`dash-frame`'s `js8-ui.js`) all 5 fail; on `bd8b8db4` all 5 pass.
- On `bd8b8db4`: js8-dash 5/5, js8 5/5, pages 8/8, nav 5/5, shell 2/2, strip 16/16, demo-caps 4/4.
- Not run: `tools/layout-check.js` and `tools/web-smoke.js`. They are heavy and a merge check was running (`pgrep -f '[t]ools/merge-check.sh'` found 2 processes). The fit at the four sizes, no page scroll and 44 px targets under touch are therefore not known. Commands under Next.

## Checked against records

- Band dials (kHz) 1842, 3578, 7078, 10130, 14078, 18104, 21078, 24922, 28078, 50318, 144178: the firmware's dial table, `firmware/uimodes/uimodes.c:435-438` (JS8Call's FrequencyList.cpp).
- Slot lengths 15, 10, 6 and 30 s: `web/js8.js` SLOT_MS (cites `firmware/js8/js8_modem.c`; not re-read).
- `<CALL> AGN?`: `docs/js8-formats.md` l.66. `<CALL> SNR?`, `#CHECKIN S:GOOD L:<grid> N:<text>`, `#POSREP L:<grid>`: `docs/design/js8-tactical.md` § 1. `#SITREP S:` with GREEN, AMBER or RED and keys L R N: `docs/js8-formats.md` l.62. Status levels (EMERG or RED red, NEED or AMBER amber, GOOD or GREEN green; CHECKIN and SITREP only; latest per sender): l.64.
- Not checked: whether JS8-Tactical reads a `#CHECKIN` or `#SITREP` with an empty `N:` (the page leaves `N:` for your note).

## Defaults I chose

- Group tabs: every `@` destination heard except `@HB`, so `@ALLCALL` gets a tab. #tag tabs: a message whose text starts with `#WORD`.
- Traffic oldest at the top, newest at the foot (as the mock-up), kept at the foot while you're there.
- Today's "Messages to you" list became a mark on the row ("to you", the amber fill); today's Inbox table became a Traffic tab; the Heartbeats table is no longer shown on its own. Heard fills from messages and the radio's activity table. Whether the firmware's activity table holds every heartbeat station is not checked (the demo's does).
- Send as is kept per group in the browser (`localStorage` key `pmr.js8.sendAs`), JS8-Tactical when unset; it's greyed when To isn't a group. Check-in, SITREP and Position as CommStat or JS8Spotter say "not built yet" (the js8-codec job builds them) and leave the message alone.
- SNR? needs one station's call in To (a tap on Heard puts it there). Ask again sends at once (one tap, needs control).
- Status colours: green `--ok`, amber `--accent`, red `--tx`; each with its word, in the row's spoken label too.

## Findings

- AUTO follows the page's own toggle. JS8_TX has no "auto replies on" bit (`web/js8.js`: its flag 0x01 marks one automatic send), and the radio keeps the setting until it restarts, so after a reconnect the page shows off while the radio may still hold it on. Same as before this job; fixing it needs a protocol field. Firmware not read. Confidence: high for the page, not known for the firmware.
- The manual line keeps the `<!-- TX -->` marker the FT8 line has; what reads that marker was not found in `tools/`.

## Next

1. Coordinator, when no merge check runs: from `~/Work/pmr171-wt/dash-js8`, `timeout 480 node tools/layout-check.js`, then `node tools/web-smoke.js <outdir>`. A new JS8 failure in either is this job's to fix.
2. Merging beside #278 (FT8): both add a CSS block just before `</style>` in `web/index.html` and both edit `tools/web-smoke.js` and `web/README.md`; expect small conflicts there, kept by keeping both blocks.
