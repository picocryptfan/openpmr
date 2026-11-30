# decoders-glue: NavTex, DSC and Feld Hell receive on the radio

Agent: pmr171-dev, Opus high (code in the radio's audio path and main loop). Call budget 50, hard: about 8 for reading, 24 for code and tests, 8 for builds, the last 10 for the checks and the report. Items are in priority order: if calls run short, the last ones go undone. Written 30 Nov 2026 11:04 UTC by the coordinator. Building lane, both repositories. Receive only: nothing here keys TX.

## Why

`decoders-host` built NavTex, DSC (MF/HF and VHF channel 70) and Feld Hell receive as portable modules, and `decoders-verify` fixed their tables against the ITU texts (`docs/reports/decoders-host.md`, `docs/reports/decoders-verify.md`). They run on no radio yet. The owner's done-line: every ham protocol and need met by the radio and a phone or laptop, with no other software (`docs/coverage.md`).

## Read only

- Both reports above; `docs/reports/ft8-rx.md` and `docs/reports/ft8-fixes.md` (how FT8 taps the audio, drains it in the main loop in slices, and stays off during TX: copy that shape); `docs/protocol.md` 0x94 DECODE (proposed).
- `firmware/navtex`, `firmware/dsc`, `firmware/hell`, `firmware/fsk` headers; `firmware/oproto/`.
- Fork, branch `pmr171`: `drivers/pmr171/pmr171_ft8_glue.[ch]` (the tap and the main-loop drain), `audio_driver.c` near the FT8 tap, UHSDR's text box for its own digital decoders (CW, RTTY, PSK) in `ui_driver.c`, `ui_configuration.[ch]`. Open by function.

## What to change

Worktree `~/Work/pmr171-wt/decoders-glue`, branch `decoders-glue` here (the coordinator makes it from local `master` with `decoders-verify` merged in, and sets the identity), the fork at its `uhsdr/` on branch `decoders-glue` from local `pmr171` (`7a96b70b` or later). The base's merge check may still be running: wait for the build lock as below. Config ids from 540 (`ft8-tx` runs meanwhile and takes ids from 524 to 539); set `EEPROM_FIRST_UNUSED` past yours and expect the coordinator to resolve the clash at the merge.

1. **Setting:** a DECODER entry in the PMR-171 menu (OFF, NAVTEX, DSC HF, DSC VHF, HELL), off by default, one config id; the link reaches it like every menu setting. Say what happens when FT8 is on too (both may run if the CPU allows; say which you chose and why).
2. **Audio:** the decoder's samples from the same kind of tap as FT8 (copy only, never blocking, a whole block dropped and counted when it doesn't fit), at the rate each module wants, fed from the main loop in bounded slices; nothing fed and nothing run while TX is on or a key-up is pending. DSC VHF takes the FM demodulator's audio. Host tests for any pure part (resampling, the ring).
3. **Outputs:** text lines (NavTex, DSC) into UHSDR's own decoder text box on the screen, and to the link as 0x94 DECODE (make it real: `docs/protocol.md` row, `firmware/oproto` codec, `firmware/oproto/vectors.json`, the `pmr171/` codec, and the web tests' vector counts in `web/test/oproto.test.js`, nothing else in `web/`). Feld Hell's columns to the link (screen strip only if it fits the budget; say so).
4. **Report** `docs/reports/decoders-glue.md`, at most 50 lines: each item with its tests and commits, the id, the CPU and RAM cost, the warnings, what a device run would confirm (a NavTex station on 518 kHz, DSC on 2187.5 kHz, channel 70 on FM), Next.

## Leave alone

- No device calls. No sending of any kind (Feld Hell send is a later job). `ft8-tx` runs meanwhile in the FT8 glue, the TX audio path and the link's FT8 types (0x95 up): keep out of the TX path and the FT8 files; take no type but 0x94.
- `firmware/txpolicy/`, the config store code, sectors 0, 14 and 15 and the serial EEPROM. Commit nothing from `vendor/` or `swd/`. The web app beyond the test counts.

## Checks

On the final commits:
- `make -C firmware check test`; `make -C firmware hamlib`; `make -C firmware decoders-table`; `~/Work/.venv/bin/python -m pytest -q` in `pmr171/`; `~/Work/.venv/bin/python -I tools/panelsim/check.py`; `node --test web/test/`. Each under a timeout of 900 s or more.
- `tools/build-uhsdr.sh firmware-pmr171`, then `firmware-pmr171-rx`, then `firmware-pmr171-negtest`, one at a time. Before each, run `p=$(pgrep -o -f '^[^ ]*bash [^ ]*build-uhsdr\.sh') && timeout 1500 tail --pid=$p -f /dev/null`. Warnings 37, or the report names each new one; the layout, EEPROM and pin checks pass.
- Small commits, plain one-line messages, no trailers; push each, in both repositories (`git push -u origin decoders-glue` the first time). Running record: write the report at your first commit and keep it current, pushed inside a command you run anyway. Past about 150k tokens with work left: commit, push, list what's left and stop.

## Done when

Branch `decoders-glue` is pushed in both repositories with the checks passing. Hand back at most 10 lines.
