# ft8-tx: FT8 and FT4 sending on the radio, through the TX check

Agent: pmr171-dev, Opus high (a path that keys TX with no hand on the radio). Call budget 55, hard: about 8 for reading, 28 for code and tests, 9 for builds, the last 10 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 11:00 UTC by the coordinator. Building lane, both repositories.

## Why

The radio decodes FT8 and FT4 (`docs/reports/ft8-rx.md`, `docs/reports/ft8-fixes.md`), and `firmware/ft8` already has the QSO sequencer (`fx_seq`) and the tone synth (`fx_tx`), host-tested, linked in no image. Roadmap 58: decode and send on the radio, run from a phone or laptop with no other software.

## Read only

- `docs/reports/ft8-rx.md`, `docs/reports/ft8-fixes.md`, `docs/reports/tx-policy.md` (the order every TX request goes through), `docs/reports/settings-tx.md` and `docs/reports/vox-fixes.md` (how VOX asks for a key-up through the same entry as CAT TX, and locks after a refusal, trip or TOT: copy that shape).
- `firmware/ft8/fx.h`, `fx_seq.h`, `fx_tx.c`; `firmware/oproto/` (0x90-0x93, control rules); `docs/protocol.md` § control.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_ft8_glue.[ch]`, `pmr171_vox_glue.c` (or wherever VOX keys), the TX audio path's source selection in `audio_driver.c`, `ui_configuration.[ch]` (ids at the end). Open by function.

## What to change

Worktree `~/Work/pmr171-wt/ft8-tx`, branch `ft8-tx` here from local `master` (`91c2610` or later), the fork at its `uhsdr/` on branch `ft8-tx` from local `pmr171` (`7a96b70b` or later); the coordinator makes both and sets the commit identity. Their merge check may still be running when you start: work on, and wait for the build lock as below. Config ids from 524 (`EEPROM_FIRST_UNUSED`); take only what you need and name them in the report.

1. **Station:** the operator's callsign and grid stored in config ids, set from the link (a new message, control needed) and shown read-only in the PMR-171 menu. Empty by default: with no callsign, nothing sends.
2. **Sending:** link messages to start a CQ, answer a decode, send one free text, and stop (control needed; next free types after 0x94, with `docs/protocol.md` rows and codec tests). The glue asks for each key-up through the same entry and TX check as CAT TX, so the hardware bound, TX lock, region and range rules all apply. The audio comes from `fx_tx_fill` into the TX path in the digital mode at dial plus offset. It unkeys at the end of each message and never starts a transmission late in its slot (say the limit). A refused key-up, a trip, the TOT, a link drop (when the link started it), and any key or PTT from the operator stop the sequence; it is never retried in a loop.
3. **TX watchdog:** automatic sending stops after a set time with no new command from the operator, as other FT8 programs do. A config id, 1-30 min, default 6. Host test.
4. **State:** the sending state (idle, sequencer step, the text on the air, the watchdog left) sent on the link when it changes. FT8_STATE (or the new message) is also sent when a link takes control or says HELLO with the FT8 cap, and when the menu changes the mode (`ft8-fixes` § Next).
5. **Receive-only image:** with `-DPMR171_RX_ONLY` none of this links (the rx image keeps 0 `fx_tx_` symbols) and the link's send messages are refused with code 14; a host test shows it.
6. **Small fix:** `firmware/Makefile`'s `build/test_ft8` depends on `ft8/fx.h` (and the other ft8 headers).
7. **Report** `docs/reports/ft8-tx.md`, at most 50 lines: each item with its tests and commits, the new ids and types, how a send reaches the TX check, what stops it, the warnings, what a device run would confirm (with the owner at the radio, on a dummy load first), Next.

## Leave alone

- No device calls. The web app (`web/`): `ft8-tx-web` follows. `decoders-verify` runs meanwhile in `firmware/navtex`, `firmware/dsc`, `firmware/fsk`: keep out.
- `firmware/txpolicy/`'s checks and their order, the hardware bound, the PA and bias code, VOX's code. The config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/` (add the new types to `pmr171/` and `firmware/oproto/vectors.json`; the web tests count the vectors, so update `web/test/oproto.test.js`'s counts and nothing else in `web/`); `~/Work/.venv/bin/python -I tools/panelsim/check.py`; `node --test web/test/`. Each under a timeout of 900 s or more.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings 37, or the report names each new one; the layout, EEPROM and pin checks pass; `git status` of `firmware/third_party/ft8_lib` stays clean.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin ft8-tx` the first time). Running record: write the report at your first commit and keep it current, pushed inside a command you run anyway. Past about 150k tokens with work left: commit, push, list what's left and stop.

## Done when

Branch `ft8-tx` is pushed in both repositories with the checks passing. Hand back at most 10 lines.

## After

The coordinator merges, then an Opus xhigh review of the send path before any image with it is flashed, then `ft8-tx-web`.
