# settings-proto: every menu setting and every key over the open protocol, and the web app's settings and panel views

Agent: pmr171-dev, Opus high. Call budget 50, hard, host only: about 12 for the protocol and its three codecs, 20 for the web app's views and the demo radio, the last 18 for the tests, the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 29 Nov 2026 23:00 UTC by the coordinator. Owner's word (29 Nov 2026): "i want to be able to completely control the radio and settings 100% from either a phone or laptop's extension application". Owner's decisions: `STATUS.md` § Decisions in force. Roadmap 51-54, `docs/coverage.md` rows "browser panel from a web app" and "settings and channel backup".

## Why

The open protocol today sets frequency, mode, filter and power, and reads memories; nothing reaches the menu's other settings or the keys. Full control means every setting the radio's menu has, and every key on its front panel, from the web app. Listing the radio's own menu over the link, rather than a list kept in the app, keeps every future setting and the TBR-119 and Q900 covered with no app change.

## Read only

- `docs/protocol.md` (all, as `channels-proto` left it), `docs/reports/channels-proto.md`, `docs/reports/open-protocol.md` § Choices, `docs/reports/web-app.md`, `web/README.md`, then `web/` (open by function).
- `firmware/oproto/` (codec, `vectors.json`), `pmr171/pmr171/oproto.py`, `firmware/keys/keys_map.c` (the key names).
- Fork, branch `pmr171`, read only at `~/Work/pmr171-open-source/uhsdr`: UHSDR's menu (`drivers/ui/menu/ui_menu_internal.h` `MenuDescriptor`, `ui_menu_structure.c`, how a handler shows a value and steps it in `ui_menu.c`), open by function, so the messages fit how the menu works.
- `~/claude-guides/claude-style-guide/STYLE.md` in full before changing the page.

## What to change

Worktree `~/Work/pmr171-wt/settings-proto`, branch `settings-proto` (the coordinator makes it and sets the commit identity). No fork changes.

1. Protocol 1.1 additions in `docs/protocol.md`, ids from the free ones: a menu read (the radio's menu tree: group, item id, label, kind, whether it is on now, and flags for TX-related and needs-a-restart); a setting read answered with the radio's own value text and, where the item has one, its number and range; a setting change as steps up or down, or a value where the item takes one, answered by the value as stored, through the same code path as the menu so the checks and side effects match; a push when a setting changes on the radio; a key message (press, hold, release, by the key map's names) that needs control, as PTT does; settings in the backup file beside the channels. TX-related settings need control and stay behind the TX check; the filter and PA bound is never a setting. Capability bits for each. The codec in `firmware/oproto` (C), `oproto.py` and `web/oproto.js`, all three tested against new vectors, good and bad. Also `cw-text`'s two asks (`docs/reports/cw-text.md` § Stopping a send, added 29 Nov 2026 23:24 UTC): TEXT_SEND flags bit 1 "clear the queue first", which with empty text cancels within one tick, and the keyer speed and the queue's length in STATE or a TEXT_STATE reply; then the web app's CW view paces by the radio's queue instead of its own speed setting, with its Node test.
2. The web app: a Settings view built from the radio's menu tree (groups, search, each item's value as the radio shows it, steps and set, TX-related ones marked, changes pushed from the radio shown live), a Panel view with the radio's keys and the encoder as buttons (press and hold), and settings in the backup and restore with the list of what will change. The demo radio holds a made-up menu of about 30 items, each kind at least once, with a TX-related one and one that needs a restart. Node tests: a menu read, a step and a set, a refused value, a push from the radio, a key press and hold refused while listen-only and accepted with control, a backup and restore of settings.
3. From `oproto-fix` (added 30 Nov 2026 00:25 UTC): SPECTRUM's floor gets a flag saying whether it is dB relative to full scale or calibrated dBm (the radio sends relative today), and the web app labels its scale by it; `docs/protocol.md` §2 and §3 say a HELLO resets access to listen and that a refused client can't raise the prompt again for 10 s.
4. `docs/roadmap.md` 51-54 and the two coverage rows' notes point to the report.

## Leave alone

The fork and every build, no `tools/build-uhsdr.sh`; no device, no `openocd`. The protocol's existing messages and frame; `firmware/cat`. Copy no code or text from any other project; no outside libraries or downloads; nothing published. Commit nothing from `vendor/` or `swd/`, no values from this unit; never commit build files.

## Checks

- `make -C firmware check test`, `make -C firmware hamlib`, `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`, `node --test web/test/`, `timeout 120 node tools/web-smoke.js <out dir in your job's tmp>` with one settings check and one panel check added (blur focus after their clicks).
- Run anything that can loop under `timeout`. Before handing back, list the processes in your worktree and stop yours by pid.
- Small commits, plain one-line messages, no trailers; push each (`git push -u origin settings-proto` the first time). Docs in commits of their own.
- Context: past about 150k tokens with work left, commit, push, list what's left in the report and stop.
- Running record: write `docs/reports/settings-proto.md` at your first commit and keep it current (items done with their commits, a Next line), inside a command you run anyway.

## Done when

All checks pass on the final commits. Report at `docs/reports/settings-proto.md` (at most 50 lines): commits, each item with its tests, the message ids and capability bits, the page's new size, what the owner can try in the demo, what the fork glue needs (the menu walk, the step path, the push, key injection), what the screen-mirror idea would need (the radio's screen shown in the page), Next.

## After

The coordinator merges `settings-proto`; `settings-link` puts it on the radio.
